#include "dx11_renderer.hpp"

#include <d3dcompiler.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <sstream>
#include <vector>

namespace ponpon {
namespace {

// Explicit COM IIDs avoid import-lib symbol inconsistencies across MinGW-w64 & MSVC SDKs
constexpr GUID kIID_IDXGIDevice = {
    0x54ec77fa, 0x1377, 0x44e6, {0x8c, 0x32, 0x88, 0xfd, 0x5f, 0x44, 0xc8, 0x4c}};
constexpr GUID kIID_IDXGIDevice1 = {
    0x77db970f, 0x6276, 0x48ba, {0xba, 0x28, 0x07, 0x01, 0x43, 0xb4, 0x39, 0x2c}};
constexpr GUID kIID_IDXGIFactory2 = {
    0x50c83a1c, 0xe072, 0x4c48, {0x87, 0xb0, 0x36, 0x30, 0xfa, 0x36, 0xa6, 0xd0}};
constexpr GUID kIID_ID3D11Texture2D = {
    0x6f15aaf2, 0xd208, 0x4e89, {0x9a, 0xb4, 0x48, 0x95, 0x35, 0xd3, 0x4f, 0x9c}};
constexpr GUID kIID_IDCompositionDevice = {
    0xc37ea93a, 0xe7aa, 0x450d, {0xb1, 0x6f, 0x97, 0x46, 0xcb, 0x04, 0x07, 0xf3}};

constexpr int kResourceIdShaderPonpon = 101;
constexpr uint32_t kShaderCacheMagic = 0x43535050u; // 'PPSC'
constexpr uint32_t kShaderCacheVersion = 6u;

struct ShaderCacheHeader {
  uint32_t magic = kShaderCacheMagic;
  uint32_t version = kShaderCacheVersion;
  uint64_t sourceHash = 0;
  uint32_t vsSize = 0;
  uint32_t psSize = 0;
  uint32_t psHouseSize = 0;
  uint32_t psSeedSize = 0;
  uint32_t psBallSize = 0;
  uint32_t psDrawerSize = 0;
  uint32_t psParticleSize = 0;
  uint32_t psSpriteSize = 0;
  uint32_t psClearSize = 0;
};

using D3DCompileFn = HRESULT(WINAPI*)(
    LPCVOID pSrcData,
    SIZE_T SrcDataSize,
    LPCSTR pSourceName,
    const D3D_SHADER_MACRO* pDefines,
    ID3DInclude* pInclude,
    LPCSTR pEntrypoint,
    LPCSTR pTarget,
    UINT Flags1,
    UINT Flags2,
    ID3DBlob** ppCode,
    ID3DBlob** ppErrorMsgs);

// Loads d3dcompiler_47.dll strictly on shader cache miss and frees it immediately on scope exit
// so the ~4-6 MB compiler DLL stays out of process RAM on normal launches.
struct DynamicD3DCompiler {
  HMODULE mod = nullptr;
  D3DCompileFn compile = nullptr;

  DynamicD3DCompiler() {
    mod = LoadLibraryW(L"d3dcompiler_47.dll");
    if (mod) {
      compile = reinterpret_cast<D3DCompileFn>(
          reinterpret_cast<std::uintptr_t>(GetProcAddress(mod, "D3DCompile")));
    }
  }
  ~DynamicD3DCompiler() {
    if (mod) {
      FreeLibrary(mod);
      mod = nullptr;
      compile = nullptr;
    }
  }
  DynamicD3DCompiler(const DynamicD3DCompiler&) = delete;
  DynamicD3DCompiler& operator=(const DynamicD3DCompiler&) = delete;
  bool valid() const { return compile != nullptr; }
};

// Minimal premultiplied BGRA sprite shader for layering the wooden signpost and cached sleep nest.
static constexpr const char kSpriteHlsl[] = R"(
cbuffer SpriteCB : register(b2) {
  float4 uRect;
  float4 uParams;
};
Texture2D uTex : register(t0);
SamplerState uSamp : register(s0);
float4 PSSpriteMain(float4 svPos : SV_Position) : SV_Target {
  float2 uv = (svPos.xy - uRect.xy) / max(uRect.zw, float2(1.0, 1.0));
  if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) discard;
  return uTex.Sample(uSamp, uv) * uParams.x;
}
)";

// Minimal clear shader for targeted dirty-rect clears with BlendEnable=FALSE.
static constexpr const char kClearHlsl[] = R"(
float4 PSClearMain(float4 svPos : SV_Position) : SV_Target {
  return float4(0.0, 0.0, 0.0, 0.0);
}
)";

uint64_t fnv1a64(const void* data, size_t len, uint64_t seed = 14695981039346656037ull) {
  const auto* bytes = static_cast<const uint8_t*>(data);
  uint64_t h = seed;
  for (size_t i = 0; i < len; ++i) {
    h ^= bytes[i];
    h *= 1099511628211ull;
  }
  return h;
}

std::wstring formatHr(HRESULT hr, const wchar_t* prefix) {
  wchar_t buf[256] = {};
  _snwprintf_s(
      buf,
      std::size(buf),
      static_cast<size_t>(-1),
      L"%s (HRESULT 0x%08lX)",
      prefix,
      static_cast<unsigned long>(hr));
  return buf;
}

std::wstring utf8ToWide(const char* text, size_t len) {
  if (!text || len == 0) return {};
  const size_t maxLen = static_cast<size_t>(std::numeric_limits<int>::max());
  const int safeLen = static_cast<int>(std::min(len, maxLen));
  int needed = MultiByteToWideChar(CP_UTF8, 0, text, safeLen, nullptr, 0);
  if (needed <= 0) return {};
  std::wstring out(static_cast<size_t>(needed), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, text, safeLen, out.data(), needed);
  while (!out.empty() && out.back() == L'\0') {
    out.pop_back();
  }
  return out;
}

std::wstring getExeDirectory() {
  wchar_t path[MAX_PATH] = {};
  DWORD len = GetModuleFileNameW(nullptr, path, MAX_PATH);
  if (len == 0 || len >= MAX_PATH) return L".";
  std::wstring full(path, len);
  size_t pos = full.find_last_of(L"\\/");
  return (pos == std::wstring::npos) ? L"." : full.substr(0, pos);
}

std::wstring getAppDataDirectory() {
  wchar_t buf[MAX_PATH] = {};
  DWORD len = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, MAX_PATH);
  std::wstring base = (len > 0 && len < MAX_PATH) ? std::wstring(buf, len) : getExeDirectory();
  std::wstring dir = base + L"\\PonponNative";
  CreateDirectoryW(dir.c_str(), nullptr);
  return dir;
}

std::wstring getShaderCachePath() {
  return getAppDataDirectory() + L"\\shader_cache_v6.bin";
}

bool tryLoadShaderCache(
    uint64_t expectedHash,
    std::vector<uint8_t>& outVs,
    std::vector<uint8_t>& outPs,
    std::vector<uint8_t>& outPsHouse,
    std::vector<uint8_t>& outPsSeed,
    std::vector<uint8_t>& outPsBall,
    std::vector<uint8_t>& outPsDrawer,
    std::vector<uint8_t>& outPsParticle,
    std::vector<uint8_t>& outPsSprite,
    std::vector<uint8_t>& outPsClear) {
  const std::filesystem::path path(getShaderCachePath());
  std::ifstream ifs(path, std::ios::binary);
  if (!ifs.is_open()) return false;

  ShaderCacheHeader hdr{};
  ifs.read(reinterpret_cast<char*>(&hdr), sizeof(hdr));
  if (!ifs.good()) return false;
  constexpr uint32_t kMaxBlobBytes = 16u * 1024u * 1024u;
  if (hdr.magic != kShaderCacheMagic ||
      hdr.version != kShaderCacheVersion ||
      hdr.sourceHash != expectedHash ||
      hdr.vsSize == 0 || hdr.vsSize > kMaxBlobBytes ||
      hdr.psSize == 0 || hdr.psSize > kMaxBlobBytes ||
      hdr.psHouseSize == 0 || hdr.psHouseSize > kMaxBlobBytes ||
      hdr.psSeedSize == 0 || hdr.psSeedSize > kMaxBlobBytes ||
      hdr.psBallSize == 0 || hdr.psBallSize > kMaxBlobBytes ||
      hdr.psDrawerSize == 0 || hdr.psDrawerSize > kMaxBlobBytes ||
      hdr.psParticleSize == 0 || hdr.psParticleSize > kMaxBlobBytes ||
      hdr.psSpriteSize == 0 || hdr.psSpriteSize > kMaxBlobBytes ||
      hdr.psClearSize == 0 || hdr.psClearSize > kMaxBlobBytes) {
    return false;
  }

  outVs.resize(hdr.vsSize);
  outPs.resize(hdr.psSize);
  outPsHouse.resize(hdr.psHouseSize);
  outPsSeed.resize(hdr.psSeedSize);
  outPsBall.resize(hdr.psBallSize);
  outPsDrawer.resize(hdr.psDrawerSize);
  outPsParticle.resize(hdr.psParticleSize);
  outPsSprite.resize(hdr.psSpriteSize);
  outPsClear.resize(hdr.psClearSize);
  ifs.read(reinterpret_cast<char*>(outVs.data()), static_cast<std::streamsize>(hdr.vsSize));
  ifs.read(reinterpret_cast<char*>(outPs.data()), static_cast<std::streamsize>(hdr.psSize));
  ifs.read(reinterpret_cast<char*>(outPsHouse.data()), static_cast<std::streamsize>(hdr.psHouseSize));
  ifs.read(reinterpret_cast<char*>(outPsSeed.data()), static_cast<std::streamsize>(hdr.psSeedSize));
  ifs.read(reinterpret_cast<char*>(outPsBall.data()), static_cast<std::streamsize>(hdr.psBallSize));
  ifs.read(reinterpret_cast<char*>(outPsDrawer.data()), static_cast<std::streamsize>(hdr.psDrawerSize));
  ifs.read(reinterpret_cast<char*>(outPsParticle.data()), static_cast<std::streamsize>(hdr.psParticleSize));
  ifs.read(reinterpret_cast<char*>(outPsSprite.data()), static_cast<std::streamsize>(hdr.psSpriteSize));
  ifs.read(reinterpret_cast<char*>(outPsClear.data()), static_cast<std::streamsize>(hdr.psClearSize));
  return ifs.good();
}

void saveShaderCache(
    uint64_t sourceHash,
    const void* vsData,
    size_t vsSize,
    const void* psData,
    size_t psSize,
    const void* psHouseData,
    size_t psHouseSize,
    const void* psSeedData,
    size_t psSeedSize,
    const void* psBallData,
    size_t psBallSize,
    const void* psDrawerData,
    size_t psDrawerSize,
    const void* psParticleData,
    size_t psParticleSize,
    const void* psSpriteData,
    size_t psSpriteSize,
    const void* psClearData,
    size_t psClearSize) {
  constexpr size_t kMaxBlobBytes = 16u * 1024u * 1024u;
  if (!vsData || !psData || !psHouseData || !psSeedData || !psBallData ||
      !psDrawerData || !psParticleData || !psSpriteData || !psClearData ||
      vsSize == 0 || psSize == 0 || psHouseSize == 0 ||
      psSeedSize == 0 || psBallSize == 0 || psDrawerSize == 0 ||
      psParticleSize == 0 || psSpriteSize == 0 || psClearSize == 0 ||
      vsSize > kMaxBlobBytes || psSize > kMaxBlobBytes || psHouseSize > kMaxBlobBytes ||
      psSeedSize > kMaxBlobBytes || psBallSize > kMaxBlobBytes || psDrawerSize > kMaxBlobBytes ||
      psParticleSize > kMaxBlobBytes || psSpriteSize > kMaxBlobBytes || psClearSize > kMaxBlobBytes) {
    return;
  }
  const std::wstring finalPath = getShaderCachePath();
  const std::wstring tempPath = finalPath + L".tmp";

  std::ofstream ofs(std::filesystem::path(tempPath), std::ios::binary | std::ios::trunc);
  if (!ofs.is_open()) return;

  ShaderCacheHeader hdr{};
  hdr.sourceHash = sourceHash;
  hdr.vsSize = static_cast<uint32_t>(vsSize);
  hdr.psSize = static_cast<uint32_t>(psSize);
  hdr.psHouseSize = static_cast<uint32_t>(psHouseSize);
  hdr.psSeedSize = static_cast<uint32_t>(psSeedSize);
  hdr.psBallSize = static_cast<uint32_t>(psBallSize);
  hdr.psDrawerSize = static_cast<uint32_t>(psDrawerSize);
  hdr.psParticleSize = static_cast<uint32_t>(psParticleSize);
  hdr.psSpriteSize = static_cast<uint32_t>(psSpriteSize);
  hdr.psClearSize = static_cast<uint32_t>(psClearSize);

  ofs.write(reinterpret_cast<const char*>(&hdr), sizeof(hdr));
  ofs.write(static_cast<const char*>(vsData), static_cast<std::streamsize>(vsSize));
  ofs.write(static_cast<const char*>(psData), static_cast<std::streamsize>(psSize));
  ofs.write(static_cast<const char*>(psHouseData), static_cast<std::streamsize>(psHouseSize));
  ofs.write(static_cast<const char*>(psSeedData), static_cast<std::streamsize>(psSeedSize));
  ofs.write(static_cast<const char*>(psBallData), static_cast<std::streamsize>(psBallSize));
  ofs.write(static_cast<const char*>(psDrawerData), static_cast<std::streamsize>(psDrawerSize));
  ofs.write(static_cast<const char*>(psParticleData), static_cast<std::streamsize>(psParticleSize));
  ofs.write(static_cast<const char*>(psSpriteData), static_cast<std::streamsize>(psSpriteSize));
  ofs.write(static_cast<const char*>(psClearData), static_cast<std::streamsize>(psClearSize));
  ofs.flush();
  const bool ok = ofs.good();
  ofs.close();

  if (ok) {
    MoveFileExW(tempPath.c_str(), finalPath.c_str(), MOVEFILE_REPLACE_EXISTING);
    DeleteFileW((getAppDataDirectory() + L"\\shader_cache_v5.bin").c_str());
  } else {
    DeleteFileW(tempPath.c_str());
  }
}

bool loadShaderSource(std::string& outSource, std::wstring& outOrigin) {
  // 1. Prefer adjacent shaders/ponpon.hlsl on disk so developers can iterate live without relinking
  const std::wstring exeDir = getExeDirectory();
  const std::wstring candidates[] = {
      exeDir + L"\\shaders\\ponpon.hlsl",
      exeDir + L"\\..\\shaders\\ponpon.hlsl",
  };
  for (const auto& candidate : candidates) {
    std::ifstream ifs(std::filesystem::path(candidate), std::ios::binary);
    if (ifs.is_open()) {
      std::ostringstream ss;
      ss << ifs.rdbuf();
      outSource = ss.str();
      if (!outSource.empty()) {
        outOrigin = candidate;
        return true;
      }
    }
  }

  // 2. Fallback to embedded RCDATA resource compiled into the binary (standalone PonponNative.exe)
  HMODULE mod = GetModuleHandleW(nullptr);
  HRSRC res = FindResourceW(mod, MAKEINTRESOURCEW(kResourceIdShaderPonpon), RT_RCDATA);
  if (res) {
    HGLOBAL mem = LoadResource(mod, res);
    if (mem) {
      DWORD sz = SizeofResource(mod, res);
      const void* data = LockResource(mem);
      if (data && sz > 0) {
        outSource.assign(static_cast<const char*>(data), sz);
        outOrigin = L"embedded://ponpon.hlsl";
        return true;
      }
    }
  }

  return false;
}

} // namespace

Dx11Renderer::~Dx11Renderer() {
  shutdown();
}

void Dx11Renderer::setError(const std::wstring& msg) {
  diag_.lastError = msg;
}

bool Dx11Renderer::initialize(HWND hwnd, int width, int height) {
  shutdown();
  hwnd_ = hwnd;
  workWidth_ = std::clamp(width, 2, static_cast<int>(D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION));
  workHeight_ = std::clamp(height, 2, static_cast<int>(D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION));
  width_ = workWidth_;
  height_ = computeDefaultStripHeight(workHeight_);
  stripTopY_ = workHeight_ - height_;
  stripExpanded_ = (height_ >= workHeight_);
  lastHighContentTime_ = std::chrono::steady_clock::now();
  diag_.width = width_;
  diag_.height = height_;
  diag_.initialized = false;
  diag_.shaderCacheHit = false;
  diag_.lastError.clear();

  activeQuality_ = 0; // Start at eco (48 steps) and ramp smoothly only if GPU timestamps confirm headroom
  maxAllowedQuality_ = hadDeviceLost_ ? 0 : 2;
  targetFps_ = 60;
  emaGpuMs_ = 4.0f;
  qualitySamples_ = 0;
  warmupFramesRemaining_ = 12;
  currDirtyRects_.clear();
  prevDirtyRects_[0].clear();
  prevDirtyRects_[1].clear();
  presentDirtyRects_.clear();
  currDirtyRects_.reserve(kMaxDirtyRects);
  prevDirtyRects_[0].reserve(kMaxDirtyRects);
  prevDirtyRects_[1].reserve(kMaxDirtyRects);
  presentDirtyRects_.reserve(kMaxDirtyRects);
  retiringSwapChain_.reset();
  retiringFrames_ = 0;
  handoffCommitPending_ = false;
  dirtyBufferSlot_ = 0;
  fullClearFramesRemaining_ = 2;
  usePresent1_ = true;
  diag_.activeQuality = activeQuality_;
  diag_.targetFps = targetFps_;

  const auto startTime = std::chrono::steady_clock::now();

  if (!createDeviceAndSwapChain()) return false;
  if (!createRenderTarget()) return false;
  if (!compileShaders()) return false;
  if (!createPipelineStates()) return false;
  if (!warmupShaderPipeline()) return false;

  // Release cold one-time shader compile/warmup pages from active RAM immediately.
  SetProcessWorkingSetSize(
      GetCurrentProcess(),
      static_cast<SIZE_T>(-1),
      static_cast<SIZE_T>(-1));

  const auto endTime = std::chrono::steady_clock::now();
  diag_.shaderCompileMs =
      std::chrono::duration<float, std::milli>(endTime - startTime).count();
  diag_.initialized = true;
  return true;
}

bool Dx11Renderer::createDeviceAndSwapChain() {
  UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
#ifndef NDEBUG
  flags |= D3D11_CREATE_DEVICE_DEBUG;
#endif

  const D3D_FEATURE_LEVEL levels[] = {
      D3D_FEATURE_LEVEL_11_1,
      D3D_FEATURE_LEVEL_11_0,
  };

  HRESULT hr = D3D11CreateDevice(
      nullptr,
      D3D_DRIVER_TYPE_HARDWARE,
      nullptr,
      flags,
      levels,
      2,
      D3D11_SDK_VERSION,
      device_.put(),
      nullptr,
      context_.put());

#ifndef NDEBUG
  // Retry without debug layer if Graphics Tools optional feature is not installed
  if (hr == DXGI_ERROR_SDK_COMPONENT_MISSING || FAILED(hr)) {
    flags &= ~D3D11_CREATE_DEVICE_DEBUG;
    hr = D3D11CreateDevice(
        nullptr,
        D3D_DRIVER_TYPE_HARDWARE,
        nullptr,
        flags,
        levels,
        2,
        D3D11_SDK_VERSION,
        device_.put(),
        nullptr,
        context_.put());
  }
#endif

  if (FAILED(hr)) {
    hr = D3D11CreateDevice(
        nullptr,
        D3D_DRIVER_TYPE_WARP,
        nullptr,
        flags,
        levels,
        2,
        D3D11_SDK_VERSION,
        device_.put(),
        nullptr,
        context_.put());
  }

  if (FAILED(hr)) {
    setError(formatHr(hr, L"D3D11CreateDevice failed"));
    return false;
  }

  ComPtr<IDXGIDevice1> dxgiDevice1;
  {
    void* rawDevice1 = nullptr;
    if (SUCCEEDED(device_->QueryInterface(kIID_IDXGIDevice1, &rawDevice1)) && rawDevice1) {
      dxgiDevice1.attach(static_cast<IDXGIDevice1*>(rawDevice1));
      // Cap queued GPU frames to 1 so DWM desktop composition and Windows input never starve
      dxgiDevice1->SetMaximumFrameLatency(1);
    }
  }

  ComPtr<IDXGIDevice> dxgiDevice;
  {
    void* rawDxgiDevice = nullptr;
    hr = device_->QueryInterface(kIID_IDXGIDevice, &rawDxgiDevice);
    if (FAILED(hr) || !rawDxgiDevice) {
      setError(formatHr(hr, L"QueryInterface(IDXGIDevice) failed"));
      return false;
    }
    dxgiDevice.attach(static_cast<IDXGIDevice*>(rawDxgiDevice));
  }

  ComPtr<IDXGIAdapter> adapter;
  hr = dxgiDevice->GetAdapter(adapter.put());
  if (SUCCEEDED(hr) && adapter) {
    DXGI_ADAPTER_DESC desc{};
    if (SUCCEEDED(adapter->GetDesc(&desc))) {
      desc.Description[std::size(desc.Description) - 1] = L'\0';
      diag_.adapterName = desc.Description;
    }
  } else {
    setError(formatHr(hr, L"IDXGIDevice::GetAdapter failed"));
    return false;
  }

  {
    void* rawFactory = nullptr;
    hr = adapter->GetParent(kIID_IDXGIFactory2, &rawFactory);
    if (FAILED(hr) || !rawFactory) {
      setError(formatHr(hr, L"IDXGIAdapter::GetParent(IDXGIFactory2) failed"));
      return false;
    }
    dxgiFactory_.attach(static_cast<IDXGIFactory2*>(rawFactory));
  }

  if (!createCompositionSwapChain(width_, height_, swapChain_)) {
    return false;
  }

  {
    void* rawDcomp = nullptr;
    hr = DCompositionCreateDevice(
        dxgiDevice.get(),
        kIID_IDCompositionDevice,
        &rawDcomp);
    if (FAILED(hr) || !rawDcomp) {
      setError(formatHr(hr, L"DCompositionCreateDevice failed"));
      return false;
    }
    dcompDevice_.attach(static_cast<IDCompositionDevice*>(rawDcomp));
  }

  hr = dcompDevice_->CreateTargetForHwnd(hwnd_, TRUE, dcompTarget_.put());
  if (FAILED(hr)) {
    setError(formatHr(hr, L"IDCompositionDevice::CreateTargetForHwnd failed"));
    return false;
  }

  hr = dcompDevice_->CreateVisual(dcompVisual_.put());
  if (FAILED(hr)) {
    setError(formatHr(hr, L"IDCompositionDevice::CreateVisual failed"));
    return false;
  }

  hr = dcompVisual_->SetContent(swapChain_.get());
  if (FAILED(hr)) {
    setError(formatHr(hr, L"IDCompositionVisual::SetContent failed"));
    return false;
  }

  updateVisualOffset();

  hr = dcompTarget_->SetRoot(dcompVisual_.get());
  if (FAILED(hr)) {
    setError(formatHr(hr, L"IDCompositionTarget::SetRoot failed"));
    return false;
  }

  hr = dcompDevice_->Commit();
  if (FAILED(hr)) {
    setError(formatHr(hr, L"IDCompositionDevice::Commit failed"));
    return false;
  }

  return true;
}

bool Dx11Renderer::createRenderTarget() {
  rtv_.reset();
  ComPtr<ID3D11Texture2D> backBuffer;
  {
    void* rawTex = nullptr;
    HRESULT hr = swapChain_->GetBuffer(
        0,
        kIID_ID3D11Texture2D,
        &rawTex);
    if (FAILED(hr) || !rawTex) {
      setError(formatHr(hr, L"IDXGISwapChain1::GetBuffer failed"));
      return false;
    }
    backBuffer.attach(static_cast<ID3D11Texture2D*>(rawTex));
  }

  HRESULT hr = device_->CreateRenderTargetView(backBuffer.get(), nullptr, rtv_.put());
  if (FAILED(hr)) {
    setError(formatHr(hr, L"CreateRenderTargetView failed"));
    return false;
  }
  return true;
}

bool Dx11Renderer::compileShaders() {
  std::string hlslSource;
  std::wstring origin;
  if (!loadShaderSource(hlslSource, origin)) {
    setError(L"Could not find shaders/ponpon.hlsl on disk or embedded resource.");
    return false;
  }

  // Dedicated PSHamsterMain compiles cleanly with LEVEL1 (~1.5s cold), while small PSHouseMain uses LEVEL3
  const UINT vsFlags = D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_OPTIMIZATION_LEVEL2;
  const UINT hamsterFlags = D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_OPTIMIZATION_LEVEL1;
  const UINT houseFlags = D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_OPTIMIZATION_LEVEL3;

  uint64_t sourceHash = fnv1a64(hlslSource.data(), hlslSource.size());
  sourceHash = fnv1a64(kSpriteHlsl, std::strlen(kSpriteHlsl), sourceHash);
  sourceHash = fnv1a64(kClearHlsl, std::strlen(kClearHlsl), sourceHash);
  sourceHash = fnv1a64(&vsFlags, sizeof(vsFlags), sourceHash);
  sourceHash = fnv1a64(&hamsterFlags, sizeof(hamsterFlags), sourceHash);
  sourceHash = fnv1a64(&houseFlags, sizeof(houseFlags), sourceHash);
  sourceHash = fnv1a64(&kShaderCacheVersion, sizeof(kShaderCacheVersion), sourceHash);

  std::vector<uint8_t> cachedVs;
  std::vector<uint8_t> cachedPs;
  std::vector<uint8_t> cachedPsHouse;
  std::vector<uint8_t> cachedPsSeed;
  std::vector<uint8_t> cachedPsBall;
  std::vector<uint8_t> cachedPsDrawer;
  std::vector<uint8_t> cachedPsParticle;
  std::vector<uint8_t> cachedPsSprite;
  std::vector<uint8_t> cachedPsClear;
  if (tryLoadShaderCache(
          sourceHash, cachedVs, cachedPs, cachedPsHouse, cachedPsSeed,
          cachedPsBall, cachedPsDrawer, cachedPsParticle, cachedPsSprite, cachedPsClear)) {
    HRESULT hrVs = device_->CreateVertexShader(
        cachedVs.data(), cachedVs.size(), nullptr, vertexShader_.put());
    HRESULT hrPs = device_->CreatePixelShader(
        cachedPs.data(), cachedPs.size(), nullptr, pixelShader_.put());
    HRESULT hrPsHouse = device_->CreatePixelShader(
        cachedPsHouse.data(), cachedPsHouse.size(), nullptr, housePixelShader_.put());
    HRESULT hrPsSeed = device_->CreatePixelShader(
        cachedPsSeed.data(), cachedPsSeed.size(), nullptr, seedPixelShader_.put());
    HRESULT hrPsBall = device_->CreatePixelShader(
        cachedPsBall.data(), cachedPsBall.size(), nullptr, ballPixelShader_.put());
    HRESULT hrPsDrawer = device_->CreatePixelShader(
        cachedPsDrawer.data(), cachedPsDrawer.size(), nullptr, drawerPixelShader_.put());
    HRESULT hrPsParticle = device_->CreatePixelShader(
        cachedPsParticle.data(), cachedPsParticle.size(), nullptr, particlePixelShader_.put());
    HRESULT hrPsSprite = device_->CreatePixelShader(
        cachedPsSprite.data(), cachedPsSprite.size(), nullptr, spritePixelShader_.put());
    HRESULT hrPsClear = device_->CreatePixelShader(
        cachedPsClear.data(), cachedPsClear.size(), nullptr, clearPixelShader_.put());
    if (SUCCEEDED(hrVs) && SUCCEEDED(hrPs) && SUCCEEDED(hrPsHouse) &&
        SUCCEEDED(hrPsSeed) && SUCCEEDED(hrPsBall) && SUCCEEDED(hrPsDrawer) &&
        SUCCEEDED(hrPsParticle) && SUCCEEDED(hrPsSprite) && SUCCEEDED(hrPsClear)) {
      diag_.shaderCacheHit = true;
      return true;
    }
    vertexShader_.reset();
    pixelShader_.reset();
    housePixelShader_.reset();
    seedPixelShader_.reset();
    ballPixelShader_.reset();
    drawerPixelShader_.reset();
    particlePixelShader_.reset();
    spritePixelShader_.reset();
    clearPixelShader_.reset();
  }

  DynamicD3DCompiler compiler;
  if (!compiler.valid()) {
    setError(L"Failed to load d3dcompiler_47.dll for initial shader compilation.");
    return false;
  }

  ComPtr<ID3DBlob> vsBlob;
  ComPtr<ID3DBlob> errBlob;
  HRESULT hr = compiler.compile(
      hlslSource.data(),
      hlslSource.size(),
      "ponpon.hlsl",
      nullptr,
      nullptr,
      "VSMain",
      "vs_5_0",
      vsFlags,
      0,
      vsBlob.put(),
      errBlob.put());
  if (FAILED(hr)) {
    std::wstring errMsg = errBlob
        ? utf8ToWide(static_cast<const char*>(errBlob->GetBufferPointer()), errBlob->GetBufferSize())
        : L"Unknown VS compile error";
    setError(L"VSMain compile failed (" + origin + L"):\n" + errMsg);
    return false;
  }

  ComPtr<ID3DBlob> psBlob;
  errBlob.reset();
  hr = compiler.compile(
      hlslSource.data(),
      hlslSource.size(),
      "ponpon.hlsl",
      nullptr,
      nullptr,
      "PSHamsterMain",
      "ps_5_0",
      hamsterFlags,
      0,
      psBlob.put(),
      errBlob.put());
  if (FAILED(hr)) {
    std::wstring errMsg = errBlob
        ? utf8ToWide(static_cast<const char*>(errBlob->GetBufferPointer()), errBlob->GetBufferSize())
        : L"Unknown Hamster PS compile error";
    setError(L"PSHamsterMain compile failed (" + origin + L"):\n" + errMsg);
    return false;
  }

  auto compileSmallPs = [&](const char* src, size_t srcLen, const char* srcName, const char* entry, ComPtr<ID3DBlob>& outBlob) -> bool {
    errBlob.reset();
    HRESULT cHr = compiler.compile(
        src,
        srcLen,
        srcName,
        nullptr,
        nullptr,
        entry,
        "ps_5_0",
        houseFlags,
        0,
        outBlob.put(),
        errBlob.put());
    if (FAILED(cHr)) {
      std::wstring errMsg = errBlob
          ? utf8ToWide(static_cast<const char*>(errBlob->GetBufferPointer()), errBlob->GetBufferSize())
          : L"Unknown PS compile error";
      setError(utf8ToWide(entry, std::strlen(entry)) + L" compile failed (" + origin + L"):\n" + errMsg);
      return false;
    }
    return true;
  };

  ComPtr<ID3DBlob> psHouseBlob;
  ComPtr<ID3DBlob> psSeedBlob;
  ComPtr<ID3DBlob> psBallBlob;
  ComPtr<ID3DBlob> psDrawerBlob;
  ComPtr<ID3DBlob> psParticleBlob;
  ComPtr<ID3DBlob> psSpriteBlob;
  ComPtr<ID3DBlob> psClearBlob;
  if (!compileSmallPs(hlslSource.data(), hlslSource.size(), "ponpon.hlsl", "PSHouseMain", psHouseBlob)) return false;
  if (!compileSmallPs(hlslSource.data(), hlslSource.size(), "ponpon.hlsl", "PSSeedMain", psSeedBlob)) return false;
  if (!compileSmallPs(hlslSource.data(), hlslSource.size(), "ponpon.hlsl", "PSBallMain", psBallBlob)) return false;
  if (!compileSmallPs(hlslSource.data(), hlslSource.size(), "ponpon.hlsl", "PSDrawerMain", psDrawerBlob)) return false;
  if (!compileSmallPs(hlslSource.data(), hlslSource.size(), "ponpon.hlsl", "PSParticleMain", psParticleBlob)) return false;
  if (!compileSmallPs(kSpriteHlsl, std::strlen(kSpriteHlsl), "ponpon_sprite.hlsl", "PSSpriteMain", psSpriteBlob)) return false;
  if (!compileSmallPs(kClearHlsl, std::strlen(kClearHlsl), "ponpon_clear.hlsl", "PSClearMain", psClearBlob)) return false;

  hr = device_->CreateVertexShader(
      vsBlob->GetBufferPointer(),
      vsBlob->GetBufferSize(),
      nullptr,
      vertexShader_.put());
  if (FAILED(hr)) {
    setError(formatHr(hr, L"CreateVertexShader failed"));
    return false;
  }

  hr = device_->CreatePixelShader(
      psBlob->GetBufferPointer(),
      psBlob->GetBufferSize(),
      nullptr,
      pixelShader_.put());
  if (FAILED(hr)) {
    setError(formatHr(hr, L"CreatePixelShader(Hamster) failed"));
    return false;
  }

  hr = device_->CreatePixelShader(
      psHouseBlob->GetBufferPointer(),
      psHouseBlob->GetBufferSize(),
      nullptr,
      housePixelShader_.put());
  if (FAILED(hr)) {
    setError(formatHr(hr, L"CreatePixelShader(House) failed"));
    return false;
  }

  hr = device_->CreatePixelShader(
      psSeedBlob->GetBufferPointer(),
      psSeedBlob->GetBufferSize(),
      nullptr,
      seedPixelShader_.put());
  if (FAILED(hr)) {
    setError(formatHr(hr, L"CreatePixelShader(Seed) failed"));
    return false;
  }

  hr = device_->CreatePixelShader(
      psBallBlob->GetBufferPointer(),
      psBallBlob->GetBufferSize(),
      nullptr,
      ballPixelShader_.put());
  if (FAILED(hr)) {
    setError(formatHr(hr, L"CreatePixelShader(Ball) failed"));
    return false;
  }

  hr = device_->CreatePixelShader(
      psDrawerBlob->GetBufferPointer(),
      psDrawerBlob->GetBufferSize(),
      nullptr,
      drawerPixelShader_.put());
  if (FAILED(hr)) {
    setError(formatHr(hr, L"CreatePixelShader(Drawer) failed"));
    return false;
  }

  hr = device_->CreatePixelShader(
      psParticleBlob->GetBufferPointer(),
      psParticleBlob->GetBufferSize(),
      nullptr,
      particlePixelShader_.put());
  if (FAILED(hr)) {
    setError(formatHr(hr, L"CreatePixelShader(Particle) failed"));
    return false;
  }

  hr = device_->CreatePixelShader(
      psSpriteBlob->GetBufferPointer(),
      psSpriteBlob->GetBufferSize(),
      nullptr,
      spritePixelShader_.put());
  if (FAILED(hr)) {
    setError(formatHr(hr, L"CreatePixelShader(Sprite) failed"));
    return false;
  }

  hr = device_->CreatePixelShader(
      psClearBlob->GetBufferPointer(),
      psClearBlob->GetBufferSize(),
      nullptr,
      clearPixelShader_.put());
  if (FAILED(hr)) {
    setError(formatHr(hr, L"CreatePixelShader(Clear) failed"));
    return false;
  }

  saveShaderCache(
      sourceHash,
      vsBlob->GetBufferPointer(),
      vsBlob->GetBufferSize(),
      psBlob->GetBufferPointer(),
      psBlob->GetBufferSize(),
      psHouseBlob->GetBufferPointer(),
      psHouseBlob->GetBufferSize(),
      psSeedBlob->GetBufferPointer(),
      psSeedBlob->GetBufferSize(),
      psBallBlob->GetBufferPointer(),
      psBallBlob->GetBufferSize(),
      psDrawerBlob->GetBufferPointer(),
      psDrawerBlob->GetBufferSize(),
      psParticleBlob->GetBufferPointer(),
      psParticleBlob->GetBufferSize(),
      psSpriteBlob->GetBufferPointer(),
      psSpriteBlob->GetBufferSize(),
      psClearBlob->GetBufferPointer(),
      psClearBlob->GetBufferSize());

  return true;
}

bool Dx11Renderer::createPipelineStates() {
  D3D11_BUFFER_DESC cbDesc{};
  cbDesc.ByteWidth = sizeof(PonponShaderConstants);
  cbDesc.Usage = D3D11_USAGE_DYNAMIC;
  cbDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
  cbDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

  HRESULT hr = device_->CreateBuffer(&cbDesc, nullptr, constantBuffer_.put());
  if (FAILED(hr)) {
    setError(formatHr(hr, L"CreateBuffer(constantBuffer) failed"));
    return false;
  }

  D3D11_BUFFER_DESC pcbDesc{};
  pcbDesc.ByteWidth = sizeof(ParticleShaderConstants);
  pcbDesc.Usage = D3D11_USAGE_DYNAMIC;
  pcbDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
  pcbDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

  hr = device_->CreateBuffer(&pcbDesc, nullptr, particleConstantBuffer_.put());
  if (FAILED(hr)) {
    setError(formatHr(hr, L"CreateBuffer(particleConstantBuffer) failed"));
    return false;
  }

  D3D11_RASTERIZER_DESC rsDesc{};
  rsDesc.FillMode = D3D11_FILL_SOLID;
  rsDesc.CullMode = D3D11_CULL_NONE;
  rsDesc.ScissorEnable = TRUE;
  rsDesc.DepthClipEnable = FALSE;

  hr = device_->CreateRasterizerState(&rsDesc, rasterizerState_.put());
  if (FAILED(hr)) {
    setError(formatHr(hr, L"CreateRasterizerState failed"));
    return false;
  }

  // Hardware premultiplied alpha blending lets House & Hamster render in separate tight scissor passes
  D3D11_BLEND_DESC bsDesc{};
  bsDesc.RenderTarget[0].BlendEnable = TRUE;
  bsDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
  bsDesc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
  bsDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
  bsDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
  bsDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
  bsDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
  bsDesc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;

  hr = device_->CreateBlendState(&bsDesc, blendState_.put());
  if (FAILED(hr)) {
    setError(formatHr(hr, L"CreateBlendState failed"));
    return false;
  }

  D3D11_BLEND_DESC clearBsDesc{};
  clearBsDesc.RenderTarget[0].BlendEnable = FALSE;
  clearBsDesc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
  device_->CreateBlendState(&clearBsDesc, replaceBlendState_.put());

  D3D11_QUERY_DESC qd{};
  qd.Query = D3D11_QUERY_EVENT;
  device_->CreateQuery(&qd, gpuFenceQuery_.put());

  D3D11_QUERY_DESC disjointDesc{};
  disjointDesc.Query = D3D11_QUERY_TIMESTAMP_DISJOINT;
  device_->CreateQuery(&disjointDesc, tsDisjointQuery_.put());

  D3D11_QUERY_DESC tsDesc{};
  tsDesc.Query = D3D11_QUERY_TIMESTAMP;
  device_->CreateQuery(&tsDesc, tsStartQuery_.put());
  device_->CreateQuery(&tsDesc, tsEndQuery_.put());

  gpuFencePending_ = false;
  gpuTimestampsPending_ = false;

  D3D11_SAMPLER_DESC sampDesc{};
  sampDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
  sampDesc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
  sampDesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
  sampDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
  sampDesc.MaxLOD = D3D11_FLOAT32_MAX;
  device_->CreateSamplerState(&sampDesc, spriteSampler_.put());

  D3D11_BUFFER_DESC scbDesc{};
  scbDesc.ByteWidth = 32; // two float4s
  scbDesc.Usage = D3D11_USAGE_DYNAMIC;
  scbDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
  scbDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
  device_->CreateBuffer(&scbDesc, nullptr, spriteConstantBuffer_.put());

  return true;
}

void Dx11Renderer::setSignpostSprite(const OverlaySprite& sprite) {
  if (!sprite.visible || !sprite.bgraPixels || sprite.width <= 0 || sprite.height <= 0 ||
      sprite.opacity <= 0.005f || !device_ || !context_) {
    signpostVisible_ = false;
    signpostOpacity_ = 0.0f;
    return;
  }

  signpostVisible_ = true;
  signpostX_ = sprite.screenX;
  signpostY_ = sprite.screenY;
  signpostW_ = static_cast<float>(sprite.width);
  signpostH_ = static_cast<float>(sprite.height);
  signpostOpacity_ = clampf(sprite.opacity, 0.0f, 1.0f);

  const bool needRecreate =
      !signpostTex_ || !signpostSrv_ ||
      signpostTexW_ != sprite.width || signpostTexH_ != sprite.height;

  if (needRecreate) {
    signpostSrv_.reset();
    signpostTex_.reset();
    D3D11_TEXTURE2D_DESC td{};
    td.Width = static_cast<UINT>(sprite.width);
    td.Height = static_cast<UINT>(sprite.height);
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DEFAULT;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA init{};
    init.pSysMem = sprite.bgraPixels;
    init.SysMemPitch = static_cast<UINT>(sprite.width * 4);
    if (SUCCEEDED(device_->CreateTexture2D(&td, &init, signpostTex_.put())) && signpostTex_) {
      if (SUCCEEDED(device_->CreateShaderResourceView(signpostTex_.get(), nullptr, signpostSrv_.put()))) {
        signpostTexW_ = sprite.width;
        signpostTexH_ = sprite.height;
        signpostUploadedVer_ = sprite.version;
      }
    }
  } else if (sprite.version != signpostUploadedVer_) {
    context_->UpdateSubresource(
        signpostTex_.get(),
        0,
        nullptr,
        sprite.bgraPixels,
        static_cast<UINT>(sprite.width * 4),
        0);
    signpostUploadedVer_ = sprite.version;
  }
}

bool Dx11Renderer::warmupShaderPipeline() {
  if (!context_ || !rtv_ || !constantBuffer_ || !particleConstantBuffer_ ||
      !vertexShader_ || !pixelShader_ || !housePixelShader_ ||
      !seedPixelShader_ || !ballPixelShader_ || !drawerPixelShader_ || !particlePixelShader_) {
    return false;
  }

  // Trigger GPU driver PSO compilation over tiny 8x8 patches at eco quality (q = 0)
  // while hidden, keeping well inside WDDM's 2s timeout.
  SceneSnapshot warmupSnap{};
  warmupSnap.x = 4.0f;
  warmupSnap.y = 7.0f;
  warmupSnap.floorY = 7.0f;
  warmupSnap.scale = 0.25f;
  warmupSnap.dpiScale = 1.0f;
  warmupSnap.quality = 0;
  warmupSnap.visible = true;
  warmupSnap.house.x = 4.0f;
  warmupSnap.house.y = 7.0f;
  warmupSnap.house.visible = true;
  warmupSnap.hasLooseSeed = true;
  warmupSnap.looseSeed.x = 4.0f;
  warmupSnap.looseSeed.y = 7.0f;
  warmupSnap.ball.active = true;
  warmupSnap.ball.x = 4.0f;
  warmupSnap.ball.y = 7.0f;
  warmupSnap.drawer.visible = true;
  warmupSnap.drawer.x = 4.0f;
  warmupSnap.drawer.y = 7.0f;
  warmupSnap.drawer.opacity = 1.0f;

  ID3D11RenderTargetView* rtvs[] = {rtv_.get()};
  context_->OMSetRenderTargets(1, rtvs, nullptr);

  const FLOAT clearColor[4] = {0.0f, 0.0f, 0.0f, 0.0f};
  context_->ClearRenderTargetView(rtv_.get(), clearColor);

  D3D11_VIEWPORT vp{};
  vp.TopLeftX = 0.0f;
  vp.TopLeftY = 0.0f;
  vp.Width = static_cast<float>(width_);
  vp.Height = static_cast<float>(height_);
  vp.MinDepth = 0.0f;
  vp.MaxDepth = 1.0f;
  context_->RSSetViewports(1, &vp);
  context_->RSSetState(rasterizerState_.get());

  const FLOAT blendFactor[4] = {0.0f, 0.0f, 0.0f, 0.0f};
  context_->OMSetBlendState(blendState_.get(), blendFactor, 0xFFFFFFFFu);

  context_->IASetInputLayout(nullptr);
  context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  context_->VSSetShader(vertexShader_.get(), nullptr, 0);
  ID3D11Buffer* cbs[] = {constantBuffer_.get(), particleConstantBuffer_.get()};
  context_->PSSetConstantBuffers(0, 2, cbs);

  const RECT warmRect{0, 0, std::min<LONG>(8, width_), std::min<LONG>(8, height_)};
  context_->RSSetScissorRects(1, &warmRect);

  D3D11_MAPPED_SUBRESOURCE mapped{};
  HRESULT mapHr = context_->Map(constantBuffer_.get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
  if (SUCCEEDED(mapHr)) {
    if (mapped.pData) {
      PonponShaderConstants constants{};
      fillShaderConstants(warmupSnap, 0.0f, constants);
      constants.uQuality = 0;
      std::memcpy(mapped.pData, &constants, sizeof(constants));
    }
    context_->Unmap(constantBuffer_.get(), 0);
  }
  mapHr = context_->Map(particleConstantBuffer_.get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
  if (SUCCEEDED(mapHr)) {
    if (mapped.pData) {
      ParticleShaderConstants pConst{};
      pConst.uPartPos = {4.0f, 4.0f};
      pConst.uPartSize = 4.0f;
      std::memcpy(mapped.pData, &pConst, sizeof(pConst));
    }
    context_->Unmap(particleConstantBuffer_.get(), 0);
  }

  context_->PSSetShader(housePixelShader_.get(), nullptr, 0);
  context_->Draw(3, 0);
  context_->PSSetShader(drawerPixelShader_.get(), nullptr, 0);
  context_->Draw(3, 0);
  context_->PSSetShader(seedPixelShader_.get(), nullptr, 0);
  context_->Draw(3, 0);
  context_->PSSetShader(ballPixelShader_.get(), nullptr, 0);
  context_->Draw(3, 0);
  context_->PSSetShader(pixelShader_.get(), nullptr, 0);
  context_->Draw(3, 0);
  context_->PSSetShader(particlePixelShader_.get(), nullptr, 0);
  context_->Draw(3, 0);

  if (gpuFenceQuery_) {
    context_->End(gpuFenceQuery_.get());
    context_->Flush();
    const auto waitStart = std::chrono::steady_clock::now();
    BOOL done = FALSE;
    while (context_->GetData(gpuFenceQuery_.get(), &done, sizeof(done), 0) == S_FALSE) {
      const auto elapsedMs = std::chrono::duration<float, std::milli>(
          std::chrono::steady_clock::now() - waitStart).count();
      if (elapsedMs > 1500.0f) break;
      Sleep(1);
    }
  } else {
    context_->Flush();
  }

  context_->ClearRenderTargetView(rtv_.get(), clearColor);

  const HRESULT removedHr = device_->GetDeviceRemovedReason();
  if (FAILED(removedHr)) {
    hadDeviceLost_ = true;
    maxAllowedQuality_ = 0;
    setError(formatHr(removedHr, L"DX11 device lost during shader warmup"));
    return false;
  }
  return true;
}

void Dx11Renderer::commitComposition() {
  if (dcompDevice_) {
    dcompDevice_->Commit();
  }
}

int Dx11Renderer::computeDefaultStripHeight(int workH) const {
  const int safeH = std::clamp(workH, 2, static_cast<int>(D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION));
  const int target = static_cast<int>(std::lround(static_cast<float>(safeH) * kStripHeightRatio));
  return std::clamp(target, std::min(safeH, kMinStripHeightPx), safeH);
}

void Dx11Renderer::updateVisualOffset() {
  if (dcompVisual_) {
    dcompVisual_->SetOffsetY(static_cast<float>(stripTopY_));
  }
}

bool Dx11Renderer::createCompositionSwapChain(int w, int h, ComPtr<IDXGISwapChain1>& outSc) {
  if (!device_ || !dxgiFactory_) return false;
  DXGI_SWAP_CHAIN_DESC1 scDesc{};
  scDesc.Width = static_cast<UINT>(w);
  scDesc.Height = static_cast<UINT>(h);
  scDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  scDesc.SampleDesc.Count = 1;
  scDesc.SampleDesc.Quality = 0;
  scDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
  scDesc.BufferCount = 2;
  scDesc.Scaling = DXGI_SCALING_STRETCH;
  scDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
  scDesc.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;

  HRESULT hr = dxgiFactory_->CreateSwapChainForComposition(
      device_.get(),
      &scDesc,
      nullptr,
      outSc.put());
  if (FAILED(hr)) {
    setError(formatHr(hr, L"CreateSwapChainForComposition failed"));
    return false;
  }
  return true;
}

bool Dx11Renderer::beginSwapChainHandoff(int nextW, int nextH, int nextTopY) {
  const int clampedW = std::clamp(nextW, 2, static_cast<int>(D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION));
  const int clampedH = std::clamp(nextH, 2, static_cast<int>(D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION));
  if (clampedW == width_ && clampedH == height_ && nextTopY == stripTopY_ && rtv_) {
    return true;
  }
  if (!device_ || !context_ || !dxgiFactory_) {
    return applySwapChainGeometry(clampedW, clampedH, nextTopY, true);
  }

  // Build the replacement swapchain & RTV while keeping the live visual untouched on screen.
  // DirectComposition swaps content + Y-offset atomically after the new front buffer is presented.
  ComPtr<IDXGISwapChain1> newSc;
  if (!createCompositionSwapChain(clampedW, clampedH, newSc)) {
    return applySwapChainGeometry(clampedW, clampedH, nextTopY, true);
  }

  ComPtr<ID3D11Texture2D> backBuffer;
  void* rawBackBuffer = nullptr;
  HRESULT hr = newSc->GetBuffer(0, kIID_ID3D11Texture2D, &rawBackBuffer);
  if (FAILED(hr) || !rawBackBuffer) {
    return applySwapChainGeometry(clampedW, clampedH, nextTopY, true);
  }
  backBuffer.attach(static_cast<ID3D11Texture2D*>(rawBackBuffer));

  ComPtr<ID3D11RenderTargetView> newRtv;
  hr = device_->CreateRenderTargetView(backBuffer.get(), nullptr, newRtv.put());
  if (FAILED(hr) || !newRtv) {
    return applySwapChainGeometry(clampedW, clampedH, nextTopY, true);
  }

  if (retiringSwapChain_) {
    context_->Flush();
    retiringSwapChain_.reset();
    retiringFrames_ = 0;
  }

  context_->OMSetRenderTargets(0, nullptr, nullptr);
  retiringSwapChain_ = std::move(swapChain_);
  retiringFrames_ = 2;
  swapChain_ = std::move(newSc);
  rtv_ = std::move(newRtv);

  width_ = clampedW;
  height_ = clampedH;
  stripTopY_ = nextTopY;
  diag_.width = width_;
  diag_.height = height_;
  gpuFencePending_ = false;
  gpuTimestampsPending_ = false;
  currDirtyRects_.clear();
  prevDirtyRects_[0].clear();
  prevDirtyRects_[1].clear();
  dirtyBufferSlot_ = 0;
  fullClearFramesRemaining_ = 2;
  handoffCommitPending_ = true;
  return true;
}

bool Dx11Renderer::applySwapChainGeometry(int nextW, int nextH, int nextTopY, bool commitNow) {
  const int clampedW = std::clamp(nextW, 2, static_cast<int>(D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION));
  const int clampedH = std::clamp(nextH, 2, static_cast<int>(D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION));
  if (clampedW == width_ && clampedH == height_ && rtv_) {
    if (nextTopY != stripTopY_) {
      stripTopY_ = nextTopY;
      updateVisualOffset();
      currDirtyRects_.clear();
      prevDirtyRects_[0].clear();
      prevDirtyRects_[1].clear();
      dirtyBufferSlot_ = 0;
      fullClearFramesRemaining_ = 2;
      if (commitNow) commitComposition();
    }
    return true;
  }
  if (!swapChain_ || !context_) return false;

  width_ = clampedW;
  height_ = clampedH;
  stripTopY_ = nextTopY;
  diag_.width = width_;
  diag_.height = height_;
  gpuFencePending_ = false;
  gpuTimestampsPending_ = false;

  context_->OMSetRenderTargets(0, nullptr, nullptr);
  rtv_.reset();

  HRESULT hr = swapChain_->ResizeBuffers(
      2,
      static_cast<UINT>(width_),
      static_cast<UINT>(height_),
      DXGI_FORMAT_B8G8R8A8_UNORM,
      0);
  if (FAILED(hr)) {
    setError(formatHr(hr, L"ResizeBuffers failed"));
    return false;
  }
  if (!createRenderTarget()) return false;
  updateVisualOffset();
  currDirtyRects_.clear();
  prevDirtyRects_[0].clear();
  prevDirtyRects_[1].clear();
  dirtyBufferSlot_ = 0;
  fullClearFramesRemaining_ = 2;
  if (commitNow) commitComposition();
  return true;
}

float Dx11Renderer::computeRequiredTopY(const SceneSnapshot& snap) const {
  const float dpi = std::max(1.0f, snap.dpiScale);
  const float effScale = snap.scale * dpi;
  float minY = static_cast<float>(workHeight_);

  auto includeEntityTop = [&](float anchorY, float scalePx, float boundRadius) {
    if (!std::isfinite(anchorY) || !std::isfinite(scalePx) || scalePx <= 0.0f || boundRadius <= 0.0f) {
      return;
    }
    const float pad = std::ceil(std::max(14.0f, scalePx * 0.08f));
    const float cyTop = anchorY - 0.34f * scalePx;
    const float r = scalePx * boundRadius * 1.18f + pad;
    minY = std::min(minY, cyTop - r);
  };

  if (snap.visible) {
    includeEntityTop(snap.y, kBasePetHeightPx * effScale, 0.64f);
    if (clampf(snap.sleepNestAmount, 0.0f, 1.0f) > 0.01f && std::isfinite(snap.floorY)) {
      minY = std::min(minY, snap.floorY - 68.0f * effScale);
      if (nestBackSrv_) {
        minY = std::min(minY, snap.floorY + nestBackOriginY_);
      }
    }
  }
  if (snap.house.visible) {
    includeEntityTop(
        snap.house.y - kHouseDepthOffsetY * effScale - snap.house.bounce * 10.0f * dpi,
        kHouseHeightPx * kHouseDepthScale * effScale,
        1.05f);
  }
  if (signpostVisible_ && signpostOpacity_ > 0.005f && std::isfinite(signpostY_)) {
    minY = std::min(minY, signpostY_);
  }
  if (snap.drawer.visible && snap.drawer.opacity > 0.005f) {
    includeEntityTop(snap.drawer.y, kDrawerScalePx * effScale, 0.72f);
  }
  if (snap.hasLooseSeed) {
    includeEntityTop(snap.looseSeed.y, kSeedScalePx * effScale, 0.56f);
  }
  if (snap.ball.active) {
    const float ballScalePx = kBallScalePx * effScale * std::max(0.25f, snap.ball.renderScale);
    includeEntityTop(snap.ball.y, ballScalePx, 0.62f);
    const float sy = snap.ball.hasShadow ? snap.ball.shadowY : (snap.floorY + 2.0f * dpi);
    const float ry = (snap.ball.hasShadow ? std::max(3.0f, snap.ball.shadowRy) : 8.0f * effScale) * 2.1f + 6.0f;
    if (std::isfinite(sy)) {
      minY = std::min(minY, sy - ry);
    }
  }
  const size_t pCount = std::min(snap.particleCount, SceneSnapshot::kMaxParticles);
  for (size_t i = 0; i < pCount; ++i) {
    const Particle2D& p = snap.particles[i];
    if (!std::isfinite(p.y) || p.alpha <= 0.004f) continue;
    const float drawSize = (p.kind == ParticleKind::Zzz) ? (p.size + p.age * 4.0f) : p.size;
    const float halfExt = std::ceil(drawSize * effScale * 1.45f + 14.0f);
    minY = std::min(minY, p.y - halfExt);
  }
  if (snap.ballGlassImpact.active && std::isfinite(snap.ballGlassImpact.y)) {
    const BallGlassImpactPulse& imp = snap.ballGlassImpact;
    const float baseR = std::max(24.0f * effScale, imp.radiusPx);
    const float u = clampf(imp.age / std::max(0.05f, imp.maxAge), 0.0f, 1.0f);
    const float halfExt = std::ceil(baseR * (0.62f + u * 1.55f) + 12.0f);
    minY = std::min(minY, imp.y - halfExt);
  }
  return minY;
}

bool Dx11Renderer::resize(int width, int height) {
  workWidth_ = std::clamp(width, 2, static_cast<int>(D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION));
  workHeight_ = std::clamp(height, 2, static_cast<int>(D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION));
  const int targetH = stripExpanded_ ? workHeight_ : computeDefaultStripHeight(workHeight_);
  const int targetTopY = workHeight_ - targetH;
  stripExpanded_ = (targetH >= workHeight_);
  return applySwapChainGeometry(workWidth_, targetH, targetTopY);
}

void Dx11Renderer::updateAdaptiveQuality(float gpuMs) {
  emaGpuMs_ = emaGpuMs_ * 0.80f + gpuMs * 0.20f;
  diag_.gpuFrameMs = emaGpuMs_;

  if (hadDeviceLost_) {
    activeQuality_ = 0;
    diag_.activeQuality = 0;
    if (emaGpuMs_ > 16.0f) {
      targetFps_ = 30;
    } else if (emaGpuMs_ < 11.0f) {
      targetFps_ = 60;
    }
    diag_.targetFps = targetFps_;
    return;
  }

  if (warmupFramesRemaining_ > 0) {
    warmupFramesRemaining_ -= 1;
    return;
  }

  qualitySamples_ += 1;
  if (emaGpuMs_ > 12.0f && activeQuality_ > 0 && qualitySamples_ >= 3) {
    activeQuality_ -= 1;
    qualitySamples_ = 0;
  } else if (emaGpuMs_ < 6.5f && activeQuality_ < maxAllowedQuality_ && qualitySamples_ >= 10) {
    activeQuality_ += 1;
    qualitySamples_ = 0;
  } else if (qualitySamples_ >= 16) {
    qualitySamples_ = 0;
  }

  if (activeQuality_ == 0 && emaGpuMs_ > 16.0f) {
    targetFps_ = 30;
  } else if (emaGpuMs_ < 11.0f) {
    targetFps_ = 60;
  }

  diag_.activeQuality = activeQuality_;
  diag_.targetFps = targetFps_;
}

bool Dx11Renderer::computeEntityRect(
    float anchorX,
    float anchorY,
    float scalePx,
    float boundRadius,
    RECT& outRect) const {
  if (!std::isfinite(anchorX) || !std::isfinite(anchorY) ||
      !std::isfinite(scalePx) || !std::isfinite(boundRadius) ||
      scalePx <= 0.0f || boundRadius <= 0.0f || width_ <= 0 || height_ <= 0) {
    return false;
  }
  const float pad = std::ceil(std::max(14.0f, scalePx * 0.08f));
  const float cx = anchorX;
  const float cyTop = anchorY - 0.34f * scalePx;
  const float r = scalePx * boundRadius * 1.18f + pad;
  const LONG x0 = std::max<LONG>(0, static_cast<LONG>(std::floor(cx - r)));
  const LONG x1 = std::min<LONG>(width_, static_cast<LONG>(std::ceil(cx + r)));
  const LONG yTop = std::max<LONG>(0, static_cast<LONG>(std::floor(cyTop - r)));
  const LONG yBot = std::min<LONG>(height_, static_cast<LONG>(std::ceil(cyTop + r)));
  if (x1 <= x0 || yBot <= yTop) {
    return false;
  }
  outRect = RECT{x0, yTop, x1, yBot};
  return true;
}

void Dx11Renderer::fillShaderConstants(
    const SceneSnapshot& snap,
    float timeSec,
    PonponShaderConstants& c) const {
  const float effScale = snap.scale * std::max(1.0f, snap.dpiScale);

  c = PonponShaderConstants{};
  c.uResolution = {static_cast<float>(width_), static_cast<float>(height_)};
  c.uTime = timeSec;
  c.uQuality = std::min(snap.quality, activeQuality_);

  c.uOrbitMode = 0.0f;
  c.uCamYaw = 0.0f;
  c.uCamPitch = 0.14f;
  c.uCamDist = 2.6f;

  c.uPetScreenPos = {snap.x, snap.y};
  c.uPetScalePx = kBasePetHeightPx * effScale;
  c.uPetYaw = snap.yaw;
  c.uPetTilt = snap.tilt;
  c.uPetPitch = snap.pitch;
  c.uVisible = snap.visible ? 1.0f : 0.0f;

  const HamsterPose& p = snap.pose;
  c.uUpright = p.upright;
  c.uSleepCurl = p.sleepCurl;
  c.uDangle = p.dangle;
  c.uSquash = p.squash;
  c.uCheekPuff = p.cheekPuff;

  c.uRumpPos = p.rumpPos;
  c.uEarTwitchL = p.earTwitchL;
  c.uRumpRad = p.rumpRadius;
  c.uEarTwitchR = p.earTwitchR;

  c.uMidPos = p.midPos;
  c.uEyeClose = p.eyeClose;
  c.uMidRad = p.midRadius;
  c.uEyeOpen = p.eyeOpen;

  c.uChestPos = p.chestPos;
  c.uHappyEyes = p.happyEyes;
  c.uChestRad = p.chestRadius;
  c.uSniffBob = p.sniffBob;

  c.uBellyPos = p.bellyPos;
  c.uChewPhase = p.chewPhase;
  c.uBellyRad = p.bellyRadius;
  c.uBreathPhase = p.breathPhase;

  c.uHeadPos = p.headPos;
  c.uPawInward = p.frontPawInward;
  c.uHeadRot = {p.headPitch, p.headYaw, p.headRoll};
  c.uHeldSeedAmount = p.heldSeedAmount;
  c.uTorsoRot = {p.torsoPitch, p.torsoYaw, p.torsoRoll};
  c.uHeldSeedSpin = p.heldSeedSpin;

  c.uNeckRot = {p.neckPitch, p.neckYaw};
  c.uEyeGaze = {p.eyeGazeX, p.eyeGazeY};

  c.uShoulderL = p.frontShoulderL;
  c.uHeldSeedTilt = p.heldSeedTilt;
  c.uShoulderR = p.frontShoulderR;
  c.uSeedBite = p.seedBite;
  c.uElbowL = p.frontElbowL;
  c.uMouthOpen = p.mouthOpen;
  c.uElbowR = p.frontElbowR;
  c.uHouseScalePx = kHouseHeightPx * kHouseDepthScale * effScale;

  c.uPawFL = p.frontPawL;
  c.uHouseBounce = snap.house.bounce;
  c.uPawFR = p.frontPawR;
  c.uHouseVisible = snap.house.visible ? 1.0f : 0.0f;

  const float dpi = std::max(1.0f, snap.dpiScale);
  c.uHipL = p.hindHipL;
  c.uSeedScalePx = kSeedScalePx * effScale;
  c.uHipR = p.hindHipR;
  c.uSeedRot = snap.looseSeed.rotation;
  c.uPawBL = p.hindPawL;
  c.uSeedVisible = snap.hasLooseSeed ? 1.0f : 0.0f;
  c.uPawBR = p.hindPawR;
  c.uSeedInFront = snap.seedInFront ? 1.0f : 0.0f;

  c.uTailPos = p.tailPos;
  c.uBallScalePx = kBallScalePx * effScale * std::max(0.25f, snap.ball.renderScale);
  c.uTailDir = p.tailDir;
  c.uBallRotY = snap.ball.rotY;
  c.uHeldSeedPos = p.heldSeedPos;

  if (snap.ball.hasShadow) {
    c.uBallShadowAlpha = snap.ball.shadowAlpha;
    c.uBallShadowPos = {snap.ball.shadowX, snap.ball.shadowY};
    c.uBallShadowRad = {std::max(1.0f, snap.ball.shadowRx), std::max(1.0f, snap.ball.shadowRy)};
  } else if (snap.ball.active) {
    const float heightPx = std::max(0.0f, snap.floorY - snap.ball.y);
    const float heightFade = clampf(1.0f - heightPx / (220.0f * effScale), 0.12f, 1.0f);
    c.uBallShadowAlpha = 0.25f * heightFade;
    c.uBallShadowPos = {snap.ball.x, snap.floorY + 2.0f * dpi};
    c.uBallShadowRad = {
        std::max(6.0f, 20.0f * effScale * (1.0f + (1.0f - heightFade) * 0.35f)),
        std::max(2.0f, 6.0f * effScale * (1.0f + (1.0f - heightFade) * 0.25f))};
  } else {
    c.uBallShadowAlpha = 0.0f;
    c.uBallShadowPos = {snap.ball.x, snap.floorY};
    c.uBallShadowRad = {10.0f, 4.0f};
  }

  c.uHouseScreenPos = {snap.house.x, snap.house.y - kHouseDepthOffsetY * effScale};
  c.uSeedScreenPos = {snap.looseSeed.x, snap.looseSeed.y};
  c.uBallScreenPos = {snap.ball.x, snap.ball.y};
  c.uBallRot = {snap.ball.rotX, snap.ball.rotZ};
  c.uBallSquash = {snap.ball.squashX, snap.ball.squashY, snap.ball.squashZ};
  c.uBallVisible = snap.ball.active ? 1.0f : 0.0f;
  c.uBallInFront = snap.ballInFront ? 1.0f : 0.0f;
  c.uDrawerScalePx = kDrawerScalePx * effScale;
  c.uDrawerScreenPos = {snap.drawer.x, snap.drawer.y};
  c.uDrawerVisible = snap.drawer.visible ? 1.0f : 0.0f;
  c.uDrawerOpacity = clampf(snap.drawer.opacity, 0.0f, 1.0f);
  c.uDrawerOpen = clampf(snap.drawer.open, 0.0f, 1.2f);
  c.uDrawerHover = clampf(snap.drawer.hover, 0.0f, 1.0f);
  c.uDrawerBounce = clampf(snap.drawer.bounce, -0.5f, 1.2f);
  c.uDrawerTilt = clampf(snap.drawer.tilt, -0.35f, 0.35f);
  c.uDrawerFacing = (snap.drawer.facing >= 0.0f) ? 1.0f : -1.0f;
  c.uDrawerFiles = std::max(0.0f, snap.drawer.fileCount);
  c.uDrawerPaperPop = clampf(snap.drawer.paperPop, 0.0f, 1.2f);
}

bool Dx11Renderer::renderFrame(const SceneSnapshot& rawSnap, float timeSec, bool vsync) {
  if (!diag_.initialized || !context_ || !rtv_ || !swapChain_ || !device_) return false;

  const HRESULT removedHr = device_->GetDeviceRemovedReason();
  if (FAILED(removedHr)) {
    hadDeviceLost_ = true;
    maxAllowedQuality_ = 0;
    setError(formatHr(removedHr, L"DX11 device removed"));
    return false;
  }

  // Wait cleanly on previous frame's GPU fence so we never saturate DXGI/DWM or trigger TDR
  if (gpuFencePending_ && gpuFenceQuery_) {
    BOOL done = FALSE;
    HRESULT qhr = context_->GetData(gpuFenceQuery_.get(), &done, sizeof(done), D3D11_ASYNC_GETDATA_DONOTFLUSH);
    const float elapsedMs = std::chrono::duration<float, std::milli>(
        std::chrono::steady_clock::now() - gpuSubmitTime_).count();
    if (qhr == S_FALSE && elapsedMs < 1500.0f) {
      // GPU is still finishing prior raymarch; keep displayed frame on screen and let DWM breathe
      return true;
    }
    gpuFencePending_ = false;

    if (gpuTimestampsPending_ && tsDisjointQuery_ && tsStartQuery_ && tsEndQuery_) {
      gpuTimestampsPending_ = false;
      if (qhr == S_OK) {
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT disjoint{};
        UINT64 tsStart = 0;
        UINT64 tsEnd = 0;
        if (context_->GetData(tsDisjointQuery_.get(), &disjoint, sizeof(disjoint), D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK &&
            context_->GetData(tsStartQuery_.get(), &tsStart, sizeof(tsStart), D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK &&
            context_->GetData(tsEndQuery_.get(), &tsEnd, sizeof(tsEnd), D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK &&
            !disjoint.Disjoint && disjoint.Frequency > 0 && tsEnd >= tsStart) {
          const float actualGpuMs =
              static_cast<float>((static_cast<double>(tsEnd - tsStart) * 1000.0) /
                                 static_cast<double>(disjoint.Frequency));
          updateAdaptiveQuality(actualGpuMs);
        }
      } else if (elapsedMs >= 1500.0f) {
        updateAdaptiveQuality(elapsedMs);
      }
    }
  }

  const auto frameStart = std::chrono::steady_clock::now();

  // Auto-expand from bottom strip to full work-area height if any rendered item rises above stripTopY_,
  // and shrink back down only after content stays comfortably inside the strip past the cooldown window.
  // Uses atomic swapchain handoff so DirectComposition never displays a resized/empty/offset frame.
  const int defaultStripH = computeDefaultStripHeight(workHeight_);
  const int defaultStripTopY = workHeight_ - defaultStripH;
  if (defaultStripH >= workHeight_) {
    if (!stripExpanded_ || stripTopY_ != 0) {
      if (!beginSwapChainHandoff(workWidth_, workHeight_, 0)) return false;
      stripExpanded_ = true;
    }
  } else {
    const float requiredTopY = computeRequiredTopY(rawSnap);
    if (requiredTopY < static_cast<float>(defaultStripTopY)) {
      lastHighContentTime_ = frameStart;
      if (!stripExpanded_) {
        if (!beginSwapChainHandoff(workWidth_, workHeight_, 0)) return false;
        stripExpanded_ = true;
      }
    } else if (stripExpanded_) {
      if (requiredTopY < static_cast<float>(defaultStripTopY + kStripShrinkMarginPx)) {
        lastHighContentTime_ = frameStart;
      } else {
        const float quietSec =
            std::chrono::duration<float>(frameStart - lastHighContentTime_).count();
        if (quietSec >= kStripShrinkCooldownSec) {
          if (!beginSwapChainHandoff(workWidth_, defaultStripH, defaultStripTopY)) return false;
          stripExpanded_ = false;
        }
      }
    }
  }

  SceneSnapshot snap = rawSnap;
  const float shiftY = static_cast<float>(stripTopY_);
  if (stripTopY_ != 0) {
    snap.y -= shiftY;
    snap.floorY -= shiftY;
    snap.house.y -= shiftY;
    snap.looseSeed.y -= shiftY;
    snap.ball.y -= shiftY;
    if (snap.ball.hasShadow) {
      snap.ball.shadowY -= shiftY;
    }
    if (snap.ballGlassImpact.active) {
      snap.ballGlassImpact.y -= shiftY;
    }
    const size_t shiftCount = std::min(snap.particleCount, SceneSnapshot::kMaxParticles);
    for (size_t i = 0; i < shiftCount; ++i) {
      snap.particles[i].y -= shiftY;
    }
    snap.drawer.y -= shiftY;
  }

  const float dpi = std::max(1.0f, snap.dpiScale);
  const float effScale = snap.scale * dpi;

  const float sleepNestAmt = clampf(snap.sleepNestAmount, 0.0f, 1.0f);
  bool useNestCache = false;
  if (snap.visible && sleepNestAmt > 0.01f) {
    useNestCache = ensureSleepNestCache(sleepNestAmt, effScale);
  } else if (nestBackTex_ || nestFrontTex_) {
    releaseSleepNestCache();
  }

  D3D11_MAPPED_SUBRESOURCE mapped{};
  HRESULT hr = context_->Map(constantBuffer_.get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
  if (SUCCEEDED(hr) && mapped.pData) {
    PonponShaderConstants constants{};
    fillShaderConstants(snap, timeSec, constants);
    std::memcpy(mapped.pData, &constants, sizeof(constants));
    context_->Unmap(constantBuffer_.get(), 0);
  } else if (SUCCEEDED(hr)) {
    context_->Unmap(constantBuffer_.get(), 0);
  }

  const bool measureTimestamps = (tsDisjointQuery_ && tsStartQuery_ && tsEndQuery_);
  if (measureTimestamps) {
    context_->Begin(tsDisjointQuery_.get());
    context_->End(tsStartQuery_.get());
  }

  ID3D11RenderTargetView* rtvs[] = {rtv_.get()};
  context_->OMSetRenderTargets(1, rtvs, nullptr);

  D3D11_VIEWPORT vp{};
  vp.TopLeftX = 0.0f;
  vp.TopLeftY = 0.0f;
  vp.Width = static_cast<float>(width_);
  vp.Height = static_cast<float>(height_);
  vp.MinDepth = 0.0f;
  vp.MaxDepth = 1.0f;
  context_->RSSetViewports(1, &vp);
  context_->RSSetState(rasterizerState_.get());

  context_->IASetInputLayout(nullptr);
  context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  context_->VSSetShader(vertexShader_.get(), nullptr, 0);
  ID3D11Buffer* cbs[] = {constantBuffer_.get(), particleConstantBuffer_.get()};
  context_->PSSetConstantBuffers(0, 2, cbs);

  const FLOAT blendFactor[4] = {0.0f, 0.0f, 0.0f, 0.0f};
  const FLOAT clearColor[4] = {0.0f, 0.0f, 0.0f, 0.0f};
  const std::vector<RECT>& bufferPrevDirty = prevDirtyRects_[dirtyBufferSlot_];
  const bool didFullClear =
      (fullClearFramesRemaining_ > 0 || !clearPixelShader_ || !replaceBlendState_);
  if (didFullClear) {
    context_->ClearRenderTargetView(rtv_.get(), clearColor);
  } else if (!bufferPrevDirty.empty()) {
    // Targeted clear writes pure (0,0,0,0) only over pixels touched 2 frames ago on this flip buffer
    context_->OMSetBlendState(replaceBlendState_.get(), blendFactor, 0xFFFFFFFFu);
    context_->PSSetShader(clearPixelShader_.get(), nullptr, 0);
    for (const RECT& dr : bufferPrevDirty) {
      context_->RSSetScissorRects(1, &dr);
      context_->Draw(3, 0);
    }
  }

  context_->OMSetBlendState(blendState_.get(), blendFactor, 0xFFFFFFFFu);
  currDirtyRects_.clear();

  auto computeBallRect = [&](RECT& outRect) -> bool {
    const float ballScalePx = kBallScalePx * effScale * std::max(0.25f, snap.ball.renderScale);
    RECT ent{};
    bool hasRect = computeEntityRect(snap.ball.x, snap.ball.y, ballScalePx, 0.62f, ent);
    RECT shRect{};
    bool hasSh = false;
    const float sx = snap.ball.hasShadow ? snap.ball.shadowX : snap.ball.x;
    const float sy = snap.ball.hasShadow ? snap.ball.shadowY : (snap.floorY + 2.0f * dpi);
    const float rx = (snap.ball.hasShadow ? std::max(6.0f, snap.ball.shadowRx) : 24.0f * effScale) * 2.1f + 6.0f;
    const float ry = (snap.ball.hasShadow ? std::max(3.0f, snap.ball.shadowRy) : 8.0f * effScale) * 2.1f + 6.0f;
    if (std::isfinite(sx) && std::isfinite(sy)) {
      const LONG x0 = std::max<LONG>(0, static_cast<LONG>(std::floor(sx - rx)));
      const LONG x1 = std::min<LONG>(width_, static_cast<LONG>(std::ceil(sx + rx)));
      const LONG y0 = std::max<LONG>(0, static_cast<LONG>(std::floor(sy - ry)));
      const LONG y1 = std::min<LONG>(height_, static_cast<LONG>(std::ceil(sy + ry)));
      if (x1 > x0 && y1 > y0) {
        shRect = RECT{x0, y0, x1, y1};
        hasSh = true;
      }
    }
    if (!hasRect && !hasSh) return false;
    if (hasRect && hasSh) {
      outRect = RECT{
          std::min(ent.left, shRect.left),
          std::min(ent.top, shRect.top),
          std::max(ent.right, shRect.right),
          std::max(ent.bottom, shRect.bottom)};
    } else {
      outRect = hasRect ? ent : shRect;
    }
    return true;
  };

  auto drawSeedPass = [&]() {
    if (!snap.hasLooseSeed || !seedPixelShader_) return;
    RECT seedRect{};
    if (computeEntityRect(snap.looseSeed.x, snap.looseSeed.y, kSeedScalePx * effScale, 0.56f, seedRect)) {
      recordDirtyRect(seedRect);
      context_->PSSetShader(seedPixelShader_.get(), nullptr, 0);
      context_->RSSetScissorRects(1, &seedRect);
      context_->Draw(3, 0);
    }
  };

  auto drawBallPass = [&]() {
    if (!snap.ball.active || !ballPixelShader_) return;
    RECT ballRect{};
    if (computeBallRect(ballRect)) {
      recordDirtyRect(ballRect);
      context_->PSSetShader(ballPixelShader_.get(), nullptr, 0);
      context_->RSSetScissorRects(1, &ballRect);
      context_->Draw(3, 0);
    }
  };

  auto emitPartQuad = [&](float px,
                          float py,
                          float size,
                          float rot,
                          const Vec3& color,
                          float alpha,
                          float kind,
                          float progress,
                          float variant,
                          float halfExtX,
                          float halfExtY) {
    if (!particlePixelShader_ || !particleConstantBuffer_ || !std::isfinite(px) || !std::isfinite(py) ||
        alpha <= 0.004f) {
      return;
    }
    const LONG x0 = std::max<LONG>(0, static_cast<LONG>(std::floor(px - halfExtX)));
    const LONG x1 = std::min<LONG>(width_, static_cast<LONG>(std::ceil(px + halfExtX)));
    const LONG y0 = std::max<LONG>(0, static_cast<LONG>(std::floor(py - halfExtY)));
    const LONG y1 = std::min<LONG>(height_, static_cast<LONG>(std::ceil(py + halfExtY)));
    if (x1 <= x0 || y1 <= y0) return;

    D3D11_MAPPED_SUBRESOURCE pMap{};
    if (SUCCEEDED(context_->Map(particleConstantBuffer_.get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &pMap)) &&
        pMap.pData) {
      ParticleShaderConstants pc{};
      pc.uPartPos = {px, py};
      pc.uPartSize = size;
      pc.uPartRot = rot;
      pc.uPartColor = color;
      pc.uPartAlpha = alpha;
      pc.uPartKind = kind;
      pc.uPartProgress = progress;
      pc.uPartVariant = variant;
      pc.uPartDpi = effScale;
      std::memcpy(pMap.pData, &pc, sizeof(pc));
      context_->Unmap(particleConstantBuffer_.get(), 0);
    } else {
      return;
    }

    const RECT pRect{x0, y0, x1, y1};
    recordDirtyRect(pRect);
    context_->RSSetScissorRects(1, &pRect);
    context_->Draw(3, 0);
  };

  auto nestHash01 = [](int n) -> float {
    const double v = std::sin(static_cast<double>(n) * 127.1 + 311.7) * 43758.5453123;
    return static_cast<float>(v - std::floor(v));
  };

  static constexpr Vec3 kNestShavingPalette[5] = {
      {248.0f / 255.0f, 237.0f / 255.0f, 212.0f / 255.0f}, // pale creamy aspen
      {242.0f / 255.0f, 224.0f / 255.0f, 186.0f / 255.0f}, // soft cream-wheat
      {230.0f / 255.0f, 200.0f / 255.0f, 143.0f / 255.0f}, // warm golden curl
      {214.0f / 255.0f, 176.0f / 255.0f, 112.0f / 255.0f}, // honey-ochre chip
      {196.0f / 255.0f, 149.0f / 255.0f, 87.0f / 255.0f},  // toasted tan underside flake
  };

  auto drawNestFlake = [&](float fx, float fy, float wUnscaled, float rot, int variant, const Vec3& col, float alpha) {
    const float szUnscaled = wUnscaled / 1.15f;
    const float halfExt = std::ceil(szUnscaled * effScale * 0.85f + 4.0f * effScale + 3.0f);
    emitPartQuad(
        fx,
        fy,
        szUnscaled,
        rot,
        col,
        alpha,
        4.0f,
        0.0f,
        static_cast<float>(variant & 0xFF),
        halfExt,
        halfExt);
  };

  auto drawCachedSprite = [&](ID3D11ShaderResourceView* srv, float sx, float sy, float sw, float sh) {
    if (!srv || !spritePixelShader_ || !spriteSampler_ || !spriteConstantBuffer_) return;
    const LONG x0 = std::max<LONG>(0, static_cast<LONG>(std::floor(sx)));
    const LONG y0 = std::max<LONG>(0, static_cast<LONG>(std::floor(sy)));
    const LONG x1 = std::min<LONG>(width_, static_cast<LONG>(std::ceil(sx + sw)));
    const LONG y1 = std::min<LONG>(height_, static_cast<LONG>(std::ceil(sy + sh)));
    if (x1 <= x0 || y1 <= y0) return;

    D3D11_MAPPED_SUBRESOURCE spMap{};
    if (SUCCEEDED(context_->Map(spriteConstantBuffer_.get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &spMap)) && spMap.pData) {
      const float vals[8] = {sx, sy, sw, sh, 1.0f, 0.0f, 0.0f, 0.0f};
      std::memcpy(spMap.pData, vals, sizeof(vals));
      context_->Unmap(spriteConstantBuffer_.get(), 0);
    } else {
      return;
    }
    ID3D11Buffer* spCb = spriteConstantBuffer_.get();
    ID3D11SamplerState* spSamp = spriteSampler_.get();
    const RECT sr{x0, y0, x1, y1};
    recordDirtyRect(sr);
    context_->PSSetShader(spritePixelShader_.get(), nullptr, 0);
    context_->PSSetConstantBuffers(2, 1, &spCb);
    context_->PSSetShaderResources(0, 1, &srv);
    context_->PSSetSamplers(0, 1, &spSamp);
    context_->RSSetScissorRects(1, &sr);
    context_->Draw(3, 0);
    ID3D11ShaderResourceView* nullSrv = nullptr;
    context_->PSSetShaderResources(0, 1, &nullSrv);
  };

  auto drawSleepNestBack = [&]() {
    if (!snap.visible || sleepNestAmt <= 0.01f) return;
    const float cx = snap.x - 4.0f * effScale;
    const float baseY = snap.floorY;
    if (useNestCache && nestBackSrv_) {
      drawCachedSprite(
          nestBackSrv_.get(),
          std::round(cx + nestBackOriginX_),
          std::round(baseY + nestBackOriginY_),
          static_cast<float>(nestBackW_),
          static_cast<float>(nestBackH_));
      return;
    }
    if (!particlePixelShader_ || !particleConstantBuffer_) return;
    context_->PSSetShader(particlePixelShader_.get(), nullptr, 0);

    const float amt = sleepNestAmt;
    const float expand = 0.78f + 0.22f * amt;

    // Soft warm ambient shadow strictly underneath the nest bed (behind Ponpon)
    const float shadowRx = 92.0f * expand;
    const float shadowRy = 13.0f;
    emitPartQuad(
        cx,
        baseY + 7.0f * effScale,
        shadowRx,
        0.0f,
        {108.0f / 255.0f, 77.0f / 255.0f, 38.0f / 255.0f},
        amt * 0.18f,
        7.0f,
        0.0f,
        shadowRy,
        std::ceil(shadowRx * effScale + 4.0f),
        std::ceil(shadowRy * effScale + 4.0f));

    // Dense oval cushion of curled wood shavings beneath & behind Ponpon
    for (int i = 0; i < 64; ++i) {
      const int id = 100 + i;
      const float t = (static_cast<float>(i) / 63.0f) * 2.0f - 1.0f;
      const float r1 = nestHash01(id + 1);
      const float r2 = nestHash01(id + 2);
      const float r3 = nestHash01(id + 3);
      const float r4 = nestHash01(id + 4);

      const float spreadX = t * 84.0f * effScale * expand + (r1 - 0.5f) * 14.0f * effScale;
      const float edgeFactor = std::min(1.0f, std::abs(t));
      const float leftBias = (t < 0.0f) ? 7.0f : 0.0f;
      const float lift = (4.0f + (1.0f - edgeFactor * 0.45f) * 24.0f + leftBias) * effScale * r2 * amt;
      const float fy = baseY + 8.0f * effScale - lift;

      const float w = 8.5f + r3 * 8.2f;
      const float rot = (r1 - 0.5f) * 2.8f;
      const int palIdx = std::clamp(
          static_cast<int>(std::floor((1.0f - r2 * 0.72f) * 4.95f)),
          0,
          4);
      drawNestFlake(cx + spreadX, fy, w, rot, id, kNestShavingPalette[palIdx], amt * (0.86f + r4 * 0.14f));
    }

    // Fluffy upper rim curls visible around left rump & right shoulder edges
    for (int side = -1; side <= 1; side += 2) {
      for (int i = 0; i < 12; ++i) {
        const int id = (side < 0 ? 220 : 260) + i;
        const float r1 = nestHash01(id + 1);
        const float r2 = nestHash01(id + 2);
        const float r3 = nestHash01(id + 3);
        const float r4 = nestHash01(id + 4);

        const float fx = cx + static_cast<float>(side) * (46.0f + r1 * 42.0f) * effScale * expand;
        const float fy = baseY + 3.0f * effScale - (8.0f + r2 * (side < 0 ? 24.0f : 18.0f)) * effScale * amt;
        const float w = 7.5f + r3 * 7.0f;
        const float rot = (r2 - 0.5f) * 2.5f;
        drawNestFlake(fx, fy, w, rot, id, kNestShavingPalette[i % 4], amt * (0.88f + r4 * 0.12f));
      }
    }
  };

  auto drawSleepNestFront = [&]() {
    if (!snap.visible || sleepNestAmt <= 0.01f) return;
    const float cx = snap.x - 4.0f * effScale;
    const float baseY = snap.floorY;
    if (useNestCache && nestFrontSrv_) {
      drawCachedSprite(
          nestFrontSrv_.get(),
          std::round(cx + nestFrontOriginX_),
          std::round(baseY + nestFrontOriginY_),
          static_cast<float>(nestFrontW_),
          static_cast<float>(nestFrontH_));
      return;
    }
    if (!particlePixelShader_ || !particleConstantBuffer_) return;
    context_->PSSetShader(particlePixelShader_.get(), nullptr, 0);

    const float amt = sleepNestAmt;
    const float expand = 0.78f + 0.22f * amt;

    // Very low foreground lip strictly along floorY + 7..15*s (below chin/cheeks)
    for (int i = 0; i < 18; ++i) {
      const int id = 350 + i;
      const float t = (static_cast<float>(i) / 17.0f) * 2.0f - 1.0f;
      const float r1 = nestHash01(id + 1);
      const float r2 = nestHash01(id + 2);
      const float r3 = nestHash01(id + 3);
      const float r4 = nestHash01(id + 4);

      const float spreadX = t * 72.0f * effScale * expand + (r1 - 0.5f) * 8.0f * effScale;
      const float outerSideLift = std::max(0.0f, (std::abs(t) - 0.72f) / 0.28f) * 10.0f * effScale;
      const float rimY =
          baseY + (11.5f + (1.0f - std::abs(t)) * 3.0f - r2 * 4.0f) * effScale - outerSideLift * amt;
      const float w = 7.0f + r3 * 5.8f;
      const int palIdx = std::clamp(static_cast<int>(std::floor(r2 * 4.0f)), 0, 3);
      drawNestFlake(
          cx + spreadX,
          rimY,
          w,
          (r1 - 0.5f) * 2.2f,
          id,
          kNestShavingPalette[palIdx],
          amt * (0.84f + r4 * 0.14f));
    }

    // Stray outer wood-shaving flakes scattered around the floor perimeter
    for (int i = 0; i < 8; ++i) {
      const int id = 420 + i;
      const float r1 = nestHash01(id + 1);
      const float r2 = nestHash01(id + 2);
      const float r3 = nestHash01(id + 3);
      const float side = (i % 2 == 0) ? -1.0f : 1.0f;
      const float ox = side * (78.0f + r1 * 28.0f) * effScale * expand;
      const float oy = baseY + (4.0f + r2 * 8.0f) * effScale;
      const float w = 6.2f + r3 * 5.2f;
      drawNestFlake(
          cx + ox,
          oy,
          w,
          (r2 - 0.5f) * kPi,
          id,
          kNestShavingPalette[i % 3],
          amt * 0.78f);
    }
  };

  if (snap.house.visible && housePixelShader_) {
    RECT houseRect{};
    if (computeEntityRect(
            snap.house.x,
            snap.house.y - kHouseDepthOffsetY * effScale - snap.house.bounce * 10.0f * dpi,
            kHouseHeightPx * kHouseDepthScale * effScale,
            1.05f,
            houseRect)) {
      recordDirtyRect(houseRect);
      context_->PSSetShader(housePixelShader_.get(), nullptr, 0);
      context_->RSSetScissorRects(1, &houseRect);
      context_->Draw(3, 0);
    }
  }

  // Wooden signpost sits IN FRONT of the wooden house, and strictly BEHIND the file drawer & Ponpon.
  if (signpostVisible_ && signpostOpacity_ > 0.005f && signpostSrv_ &&
      spritePixelShader_ && spriteSampler_ && spriteConstantBuffer_) {
    const float drawSignpostY = signpostY_ - shiftY;
    const LONG sx0 = std::max<LONG>(0, static_cast<LONG>(std::floor(signpostX_)));
    const LONG sy0 = std::max<LONG>(0, static_cast<LONG>(std::floor(drawSignpostY)));
    const LONG sx1 = std::min<LONG>(width_, static_cast<LONG>(std::ceil(signpostX_ + signpostW_)));
    const LONG sy1 = std::min<LONG>(height_, static_cast<LONG>(std::ceil(drawSignpostY + signpostH_)));
    if (sx1 > sx0 && sy1 > sy0) {
      D3D11_MAPPED_SUBRESOURCE spMap{};
      if (SUCCEEDED(context_->Map(spriteConstantBuffer_.get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &spMap)) && spMap.pData) {
        const float vals[8] = {signpostX_, drawSignpostY, signpostW_, signpostH_, signpostOpacity_, 0.0f, 0.0f, 0.0f};
        std::memcpy(spMap.pData, vals, sizeof(vals));
        context_->Unmap(spriteConstantBuffer_.get(), 0);
      }
      ID3D11Buffer* spCb = spriteConstantBuffer_.get();
      ID3D11ShaderResourceView* spSrv = signpostSrv_.get();
      ID3D11SamplerState* spSamp = spriteSampler_.get();
      const RECT spRect{sx0, sy0, sx1, sy1};
      recordDirtyRect(spRect);
      context_->PSSetShader(spritePixelShader_.get(), nullptr, 0);
      context_->PSSetConstantBuffers(2, 1, &spCb);
      context_->PSSetShaderResources(0, 1, &spSrv);
      context_->PSSetSamplers(0, 1, &spSamp);
      context_->RSSetScissorRects(1, &spRect);
      context_->Draw(3, 0);
      ID3D11ShaderResourceView* nullSrv = nullptr;
      context_->PSSetShaderResources(0, 1, &nullSrv);
    }
  }

  if (snap.drawer.visible && snap.drawer.opacity > 0.005f && drawerPixelShader_) {
    RECT drawerRect{};
    if (computeEntityRect(
            snap.drawer.x,
            snap.drawer.y,
            kDrawerScalePx * effScale,
            0.72f,
            drawerRect)) {
      recordDirtyRect(drawerRect);
      context_->PSSetShader(drawerPixelShader_.get(), nullptr, 0);
      context_->RSSetScissorRects(1, &drawerRect);
      context_->Draw(3, 0);
    }
  }

  if (!snap.ballInFront) {
    drawBallPass();
  }
  if (!snap.seedInFront) {
    drawSeedPass();
  }

  // Persistent wood-shaving sleep nest bed BEHIND Ponpon
  drawSleepNestBack();

  if (snap.visible && pixelShader_) {
    RECT petRect{};
    if (computeEntityRect(
            snap.x,
            snap.y,
            kBasePetHeightPx * effScale,
            0.64f,
            petRect)) {
      recordDirtyRect(petRect);
      context_->PSSetShader(pixelShader_.get(), nullptr, 0);
      context_->RSSetScissorRects(1, &petRect);
      context_->Draw(3, 0);
    }
  }

  // Very low foreground wood-shaving rim strictly below Ponpon's cheeks & chin
  drawSleepNestFront();

  if (snap.seedInFront) {
    drawSeedPass();
  }
  if (snap.ballInFront) {
    drawBallPass();
  }

  if (particlePixelShader_ && particleConstantBuffer_ &&
      (snap.particleCount > 0 || snap.ballGlassImpact.active)) {
    context_->PSSetShader(particlePixelShader_.get(), nullptr, 0);

    const size_t pCount = std::min(snap.particleCount, SceneSnapshot::kMaxParticles);
    for (size_t i = 0; i < pCount; ++i) {
      const Particle2D& p = snap.particles[i];
      if (!std::isfinite(p.x) || !std::isfinite(p.y) || p.alpha <= 0.004f) continue;
      const float drawSize = (p.kind == ParticleKind::Zzz)
          ? (p.size + p.age * 4.0f)
          : p.size;
      const float halfExt = std::ceil(drawSize * effScale * 1.45f + 14.0f);
      const LONG x0 = std::max<LONG>(0, static_cast<LONG>(std::floor(p.x - halfExt)));
      const LONG x1 = std::min<LONG>(width_, static_cast<LONG>(std::ceil(p.x + halfExt)));
      const LONG y0 = std::max<LONG>(0, static_cast<LONG>(std::floor(p.y - halfExt)));
      const LONG y1 = std::min<LONG>(height_, static_cast<LONG>(std::ceil(p.y + halfExt)));
      if (x1 <= x0 || y1 <= y0) continue;

      D3D11_MAPPED_SUBRESOURCE pMap{};
      if (SUCCEEDED(context_->Map(particleConstantBuffer_.get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &pMap)) &&
          pMap.pData) {
        ParticleShaderConstants pc{};
        pc.uPartPos = {p.x, p.y};
        pc.uPartSize = drawSize;
        pc.uPartRot = p.rotation;
        pc.uPartColor = p.color;
        pc.uPartAlpha = p.alpha;
        pc.uPartKind = static_cast<float>(static_cast<uint8_t>(p.kind));
        pc.uPartProgress = clampf(p.age / std::max(0.01f, p.maxAge), 0.0f, 1.0f);
        pc.uPartVariant = static_cast<float>(p.id & 0xFFu);
        pc.uPartDpi = effScale;
        std::memcpy(pMap.pData, &pc, sizeof(pc));
        context_->Unmap(particleConstantBuffer_.get(), 0);
      } else {
        continue;
      }

      const RECT pRect{x0, y0, x1, y1};
      recordDirtyRect(pRect);
      context_->RSSetScissorRects(1, &pRect);
      context_->Draw(3, 0);
    }

    if (snap.ballGlassImpact.active) {
      const BallGlassImpactPulse& imp = snap.ballGlassImpact;
      const float baseR = std::max(24.0f * effScale, imp.radiusPx);
      const float u = clampf(imp.age / std::max(0.05f, imp.maxAge), 0.0f, 1.0f);
      const float halfExt = std::ceil(baseR * (0.62f + u * 1.55f) + 12.0f);
      const LONG x0 = std::max<LONG>(0, static_cast<LONG>(std::floor(imp.x - halfExt)));
      const LONG x1 = std::min<LONG>(width_, static_cast<LONG>(std::ceil(imp.x + halfExt)));
      const LONG y0 = std::max<LONG>(0, static_cast<LONG>(std::floor(imp.y - halfExt)));
      const LONG y1 = std::min<LONG>(height_, static_cast<LONG>(std::ceil(imp.y + halfExt)));
      if (x1 > x0 && y1 > y0) {
        D3D11_MAPPED_SUBRESOURCE gMap{};
        if (SUCCEEDED(context_->Map(particleConstantBuffer_.get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &gMap)) &&
            gMap.pData) {
          ParticleShaderConstants gc{};
          gc.uPartPos = {imp.x, imp.y};
          gc.uPartSize = imp.radiusPx;
          gc.uPartRot = 0.0f;
          gc.uPartColor = {1.0f, 1.0f, 1.0f};
          gc.uPartAlpha = 1.0f;
          gc.uPartKind = 6.0f;
          gc.uPartProgress = u;
          gc.uPartVariant = 0.0f;
          gc.uPartDpi = effScale;
          std::memcpy(gMap.pData, &gc, sizeof(gc));
          context_->Unmap(particleConstantBuffer_.get(), 0);

          const RECT gRect{x0, y0, x1, y1};
          recordDirtyRect(gRect);
          context_->RSSetScissorRects(1, &gRect);
          context_->Draw(3, 0);
        }
      }
    }
  }

  if (measureTimestamps) {
    context_->End(tsEndQuery_.get());
    context_->End(tsDisjointQuery_.get());
    gpuTimestampsPending_ = true;
  }

  if (gpuFenceQuery_) {
    context_->End(gpuFenceQuery_.get());
    gpuFencePending_ = true;
    gpuSubmitTime_ = std::chrono::steady_clock::now();
  }

  const std::vector<RECT>& prevPresented = prevDirtyRects_[1 - dirtyBufferSlot_];
  const bool nothingToPresent =
      !didFullClear && currDirtyRects_.empty() && prevPresented.empty();
  if (nothingToPresent) {
    const auto frameEnd = std::chrono::steady_clock::now();
    diag_.lastFrameMs = std::chrono::duration<float, std::milli>(frameEnd - frameStart).count();
    return true;
  }

  if (!didFullClear && usePresent1_ && !handoffCommitPending_) {
    presentDirtyRects_.clear();
    auto pushMerged = [&](const RECT& r) {
      if (r.right <= r.left || r.bottom <= r.top) return;
      for (RECT& ex : presentDirtyRects_) {
        if (r.left <= ex.right && r.right >= ex.left && r.top <= ex.bottom && r.bottom >= ex.top) {
          ex.left = std::min(ex.left, r.left);
          ex.top = std::min(ex.top, r.top);
          ex.right = std::max(ex.right, r.right);
          ex.bottom = std::max(ex.bottom, r.bottom);
          return;
        }
      }
      if (presentDirtyRects_.size() >= kMaxDirtyRects) {
        RECT& ex = presentDirtyRects_.back();
        ex.left = std::min(ex.left, r.left);
        ex.top = std::min(ex.top, r.top);
        ex.right = std::max(ex.right, r.right);
        ex.bottom = std::max(ex.bottom, r.bottom);
      } else {
        presentDirtyRects_.push_back(r);
      }
    };
    for (const RECT& r : currDirtyRects_) pushMerged(r);
    for (const RECT& r : prevPresented) pushMerged(r);

    DXGI_PRESENT_PARAMETERS params{};
    params.DirtyRectsCount = static_cast<UINT>(presentDirtyRects_.size());
    params.pDirtyRects = presentDirtyRects_.empty() ? nullptr : presentDirtyRects_.data();
    hr = swapChain_->Present1(vsync ? 1u : 0u, 0, &params);
    if (hr == DXGI_ERROR_INVALID_CALL) {
      usePresent1_ = false;
      hr = swapChain_->Present(vsync ? 1u : 0u, 0);
    }
  } else {
    // On handoff frame, present with syncInterval=0 so the fresh front buffer is ready immediately
    // before DirectComposition atomically flips SetContent + SetOffsetY in a single DWM frame.
    const UINT syncInterval = (handoffCommitPending_ || !vsync) ? 0u : 1u;
    hr = swapChain_->Present(syncInterval, 0);
  }

  if (hr == DXGI_STATUS_OCCLUDED) {
    Sleep(33);
  } else if (hr == DXGI_ERROR_WAS_STILL_DRAWING) {
    fullClearFramesRemaining_ = 2;
  } else if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {
    hadDeviceLost_ = true;
    maxAllowedQuality_ = 0;
    setError(formatHr(device_->GetDeviceRemovedReason(), L"SwapChain Present lost GPU device"));
    return false;
  } else if (FAILED(hr)) {
    setError(formatHr(hr, L"SwapChain Present failed"));
    return false;
  } else {
    prevDirtyRects_[dirtyBufferSlot_] = currDirtyRects_;
    dirtyBufferSlot_ = 1 - dirtyBufferSlot_;
    if (fullClearFramesRemaining_ > 0) {
      --fullClearFramesRemaining_;
    }
    if (handoffCommitPending_) {
      handoffCommitPending_ = false;
      if (dcompVisual_) {
        dcompVisual_->SetContent(swapChain_.get());
        updateVisualOffset();
      }
      commitComposition();
    } else if (retiringSwapChain_ && --retiringFrames_ <= 0) {
      retiringSwapChain_.reset();
    }
  }

  const auto frameEnd = std::chrono::steady_clock::now();
  const float ms = std::chrono::duration<float, std::milli>(frameEnd - frameStart).count();
  diag_.lastFrameMs = ms;
  return true;
}

void Dx11Renderer::recordDirtyRect(const RECT& r) {
  const LONG x0 = std::max<LONG>(0, r.left);
  const LONG y0 = std::max<LONG>(0, r.top);
  const LONG x1 = std::min<LONG>(width_, r.right);
  const LONG y1 = std::min<LONG>(height_, r.bottom);
  if (x1 <= x0 || y1 <= y0) return;

  for (RECT& ex : currDirtyRects_) {
    if (x0 <= ex.right && x1 >= ex.left && y0 <= ex.bottom && y1 >= ex.top) {
      ex.left = std::min(ex.left, x0);
      ex.top = std::min(ex.top, y0);
      ex.right = std::max(ex.right, x1);
      ex.bottom = std::max(ex.bottom, y1);
      return;
    }
  }
  if (currDirtyRects_.size() >= kMaxDirtyRects) {
    RECT& ex = currDirtyRects_.back();
    ex.left = std::min(ex.left, x0);
    ex.top = std::min(ex.top, y0);
    ex.right = std::max(ex.right, x1);
    ex.bottom = std::max(ex.bottom, y1);
    return;
  }
  currDirtyRects_.push_back(RECT{x0, y0, x1, y1});
}

void Dx11Renderer::releaseSleepNestCache() {
  nestBackSrv_.reset();
  nestBackRtv_.reset();
  nestBackTex_.reset();
  nestFrontSrv_.reset();
  nestFrontRtv_.reset();
  nestFrontTex_.reset();
  nestBackW_ = 0;
  nestBackH_ = 0;
  nestFrontW_ = 0;
  nestFrontH_ = 0;
  nestCachedScale_ = -1.0f;
  nestCachedAmt_ = -1.0f;
}

bool Dx11Renderer::ensureSleepNestCache(float amt, float effScale) {
  if (!device_ || !context_ || !particlePixelShader_ || !particleConstantBuffer_ ||
      !spritePixelShader_ || !spriteSampler_ || !spriteConstantBuffer_ ||
      !vertexShader_ || !rasterizerState_ || !blendState_) {
    return false;
  }

  const float backOriginX = std::floor(-124.0f * effScale - 8.0f);
  const float backOriginY = std::floor(-56.0f * effScale - 8.0f);
  const int needBackW = std::clamp(static_cast<int>(std::ceil(248.0f * effScale + 16.0f)), 2, 1024);
  const int needBackH = std::clamp(static_cast<int>(std::ceil(88.0f * effScale + 16.0f)), 2, 512);

  const float frontOriginX = std::floor(-132.0f * effScale - 8.0f);
  const float frontOriginY = std::floor(-28.0f * effScale - 8.0f);
  const int needFrontW = std::clamp(static_cast<int>(std::ceil(264.0f * effScale + 16.0f)), 2, 1024);
  const int needFrontH = std::clamp(static_cast<int>(std::ceil(64.0f * effScale + 16.0f)), 2, 512);

  const bool sameDims =
      nestBackTex_ && nestBackRtv_ && nestBackSrv_ &&
      nestFrontTex_ && nestFrontRtv_ && nestFrontSrv_ &&
      nestBackW_ == needBackW && nestBackH_ == needBackH &&
      nestFrontW_ == needFrontW && nestFrontH_ == needFrontH;

  if (sameDims &&
      std::fabs(effScale - nestCachedScale_) <= 0.005f &&
      std::fabs(amt - nestCachedAmt_) <= 0.004f) {
    return true;
  }

  auto makeLayer = [&](int w,
                       int h,
                       ComPtr<ID3D11Texture2D>& tex,
                       ComPtr<ID3D11RenderTargetView>& rtv,
                       ComPtr<ID3D11ShaderResourceView>& srv) -> bool {
    srv.reset();
    rtv.reset();
    tex.reset();
    D3D11_TEXTURE2D_DESC td{};
    td.Width = static_cast<UINT>(w);
    td.Height = static_cast<UINT>(h);
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DEFAULT;
    td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    if (FAILED(device_->CreateTexture2D(&td, nullptr, tex.put()))) return false;
    if (FAILED(device_->CreateRenderTargetView(tex.get(), nullptr, rtv.put()))) return false;
    if (FAILED(device_->CreateShaderResourceView(tex.get(), nullptr, srv.put()))) return false;
    return true;
  };

  if (!sameDims) {
    if (!makeLayer(needBackW, needBackH, nestBackTex_, nestBackRtv_, nestBackSrv_) ||
        !makeLayer(needFrontW, needFrontH, nestFrontTex_, nestFrontRtv_, nestFrontSrv_)) {
      releaseSleepNestCache();
      return false;
    }
    nestBackW_ = needBackW;
    nestBackH_ = needBackH;
    nestFrontW_ = needFrontW;
    nestFrontH_ = needFrontH;
  }

  nestBackOriginX_ = backOriginX;
  nestBackOriginY_ = backOriginY;
  nestFrontOriginX_ = frontOriginX;
  nestFrontOriginY_ = frontOriginY;

  auto nestHash01 = [](int n) -> float {
    const double v = std::sin(static_cast<double>(n) * 127.1 + 311.7) * 43758.5453123;
    return static_cast<float>(v - std::floor(v));
  };

  static constexpr Vec3 kNestShavingPalette[5] = {
      {248.0f / 255.0f, 237.0f / 255.0f, 212.0f / 255.0f},
      {242.0f / 255.0f, 224.0f / 255.0f, 186.0f / 255.0f},
      {230.0f / 255.0f, 200.0f / 255.0f, 143.0f / 255.0f},
      {214.0f / 255.0f, 176.0f / 255.0f, 112.0f / 255.0f},
      {196.0f / 255.0f, 149.0f / 255.0f, 87.0f / 255.0f},
  };

  const FLOAT clearColor[4] = {0.0f, 0.0f, 0.0f, 0.0f};
  const FLOAT blendFactor[4] = {0.0f, 0.0f, 0.0f, 0.0f};
  const float expand = 0.78f + 0.22f * amt;

  context_->RSSetState(rasterizerState_.get());
  context_->OMSetBlendState(blendState_.get(), blendFactor, 0xFFFFFFFFu);
  context_->IASetInputLayout(nullptr);
  context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  context_->VSSetShader(vertexShader_.get(), nullptr, 0);
  ID3D11Buffer* cbs[] = {constantBuffer_.get(), particleConstantBuffer_.get()};
  context_->PSSetConstantBuffers(0, 2, cbs);
  context_->PSSetShader(particlePixelShader_.get(), nullptr, 0);

  ID3D11ShaderResourceView* nullSrv = nullptr;
  context_->PSSetShaderResources(0, 1, &nullSrv);

  auto emitToLayer = [&](int texW,
                         int texH,
                         float px,
                         float py,
                         float size,
                         float rot,
                         const Vec3& color,
                         float alpha,
                         float kind,
                         float variant,
                         float halfExtX,
                         float halfExtY) {
    if (alpha <= 0.004f) return;
    const LONG x0 = std::max<LONG>(0, static_cast<LONG>(std::floor(px - halfExtX)));
    const LONG x1 = std::min<LONG>(texW, static_cast<LONG>(std::ceil(px + halfExtX)));
    const LONG y0 = std::max<LONG>(0, static_cast<LONG>(std::floor(py - halfExtY)));
    const LONG y1 = std::min<LONG>(texH, static_cast<LONG>(std::ceil(py + halfExtY)));
    if (x1 <= x0 || y1 <= y0) return;

    D3D11_MAPPED_SUBRESOURCE pMap{};
    if (SUCCEEDED(context_->Map(particleConstantBuffer_.get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &pMap)) &&
        pMap.pData) {
      ParticleShaderConstants pc{};
      pc.uPartPos = {px, py};
      pc.uPartSize = size;
      pc.uPartRot = rot;
      pc.uPartColor = color;
      pc.uPartAlpha = alpha;
      pc.uPartKind = kind;
      pc.uPartProgress = 0.0f;
      pc.uPartVariant = variant;
      pc.uPartDpi = effScale;
      std::memcpy(pMap.pData, &pc, sizeof(pc));
      context_->Unmap(particleConstantBuffer_.get(), 0);
    } else {
      return;
    }
    const RECT pr{x0, y0, x1, y1};
    context_->RSSetScissorRects(1, &pr);
    context_->Draw(3, 0);
  };

  auto emitFlake = [&](int texW, int texH, float ox, float oy, float rx, float ry, float wUnscaled, float rot, int variant, const Vec3& col, float alpha) {
    const float szUnscaled = wUnscaled / 1.15f;
    const float halfExt = std::ceil(szUnscaled * effScale * 0.85f + 4.0f * effScale + 3.0f);
    emitToLayer(texW, texH, rx - ox, ry - oy, szUnscaled, rot, col, alpha, 4.0f, static_cast<float>(variant & 0xFF), halfExt, halfExt);
  };

  // Bake back nest layer
  {
    ID3D11RenderTargetView* backRtv[] = {nestBackRtv_.get()};
    context_->OMSetRenderTargets(1, backRtv, nullptr);
    context_->ClearRenderTargetView(nestBackRtv_.get(), clearColor);
    D3D11_VIEWPORT bvp{0.0f, 0.0f, static_cast<float>(nestBackW_), static_cast<float>(nestBackH_), 0.0f, 1.0f};
    context_->RSSetViewports(1, &bvp);

    const float shadowRx = 92.0f * expand;
    const float shadowRy = 13.0f;
    emitToLayer(
        nestBackW_,
        nestBackH_,
        -backOriginX,
        7.0f * effScale - backOriginY,
        shadowRx,
        0.0f,
        {108.0f / 255.0f, 77.0f / 255.0f, 38.0f / 255.0f},
        amt * 0.18f,
        7.0f,
        0.0f,
        std::ceil(shadowRx * effScale + 4.0f),
        std::ceil(shadowRy * effScale + 4.0f));

    for (int i = 0; i < 64; ++i) {
      const int id = 100 + i;
      const float t = (static_cast<float>(i) / 63.0f) * 2.0f - 1.0f;
      const float r1 = nestHash01(id + 1);
      const float r2 = nestHash01(id + 2);
      const float r3 = nestHash01(id + 3);
      const float r4 = nestHash01(id + 4);
      const float spreadX = t * 84.0f * effScale * expand + (r1 - 0.5f) * 14.0f * effScale;
      const float edgeFactor = std::min(1.0f, std::abs(t));
      const float leftBias = (t < 0.0f) ? 7.0f : 0.0f;
      const float lift = (4.0f + (1.0f - edgeFactor * 0.45f) * 24.0f + leftBias) * effScale * r2 * amt;
      const float fy = 8.0f * effScale - lift;
      const float w = 8.5f + r3 * 8.2f;
      const float rot = (r1 - 0.5f) * 2.8f;
      const int palIdx = std::clamp(static_cast<int>(std::floor((1.0f - r2 * 0.72f) * 4.95f)), 0, 4);
      emitFlake(nestBackW_, nestBackH_, backOriginX, backOriginY, spreadX, fy, w, rot, id, kNestShavingPalette[palIdx], amt * (0.86f + r4 * 0.14f));
    }

    for (int side = -1; side <= 1; side += 2) {
      for (int i = 0; i < 12; ++i) {
        const int id = (side < 0 ? 220 : 260) + i;
        const float r1 = nestHash01(id + 1);
        const float r2 = nestHash01(id + 2);
        const float r3 = nestHash01(id + 3);
        const float r4 = nestHash01(id + 4);
        const float fx = static_cast<float>(side) * (46.0f + r1 * 42.0f) * effScale * expand;
        const float fy = 3.0f * effScale - (8.0f + r2 * (side < 0 ? 24.0f : 18.0f)) * effScale * amt;
        const float w = 7.5f + r3 * 7.0f;
        const float rot = (r2 - 0.5f) * 2.5f;
        emitFlake(nestBackW_, nestBackH_, backOriginX, backOriginY, fx, fy, w, rot, id, kNestShavingPalette[i % 4], amt * (0.88f + r4 * 0.12f));
      }
    }
  }

  // Bake front nest layer
  {
    ID3D11RenderTargetView* frontRtv[] = {nestFrontRtv_.get()};
    context_->OMSetRenderTargets(1, frontRtv, nullptr);
    context_->ClearRenderTargetView(nestFrontRtv_.get(), clearColor);
    D3D11_VIEWPORT fvp{0.0f, 0.0f, static_cast<float>(nestFrontW_), static_cast<float>(nestFrontH_), 0.0f, 1.0f};
    context_->RSSetViewports(1, &fvp);

    for (int i = 0; i < 18; ++i) {
      const int id = 350 + i;
      const float t = (static_cast<float>(i) / 17.0f) * 2.0f - 1.0f;
      const float r1 = nestHash01(id + 1);
      const float r2 = nestHash01(id + 2);
      const float r3 = nestHash01(id + 3);
      const float r4 = nestHash01(id + 4);
      const float spreadX = t * 72.0f * effScale * expand + (r1 - 0.5f) * 8.0f * effScale;
      const float outerSideLift = std::max(0.0f, (std::abs(t) - 0.72f) / 0.28f) * 10.0f * effScale;
      const float rimY = (11.5f + (1.0f - std::abs(t)) * 3.0f - r2 * 4.0f) * effScale - outerSideLift * amt;
      const float w = 7.0f + r3 * 5.8f;
      const int palIdx = std::clamp(static_cast<int>(std::floor(r2 * 4.0f)), 0, 3);
      emitFlake(nestFrontW_, nestFrontH_, frontOriginX, frontOriginY, spreadX, rimY, w, (r1 - 0.5f) * 2.2f, id, kNestShavingPalette[palIdx], amt * (0.84f + r4 * 0.14f));
    }

    for (int i = 0; i < 8; ++i) {
      const int id = 420 + i;
      const float r1 = nestHash01(id + 1);
      const float r2 = nestHash01(id + 2);
      const float r3 = nestHash01(id + 3);
      const float side = (i % 2 == 0) ? -1.0f : 1.0f;
      const float ox = side * (78.0f + r1 * 28.0f) * effScale * expand;
      const float oy = (4.0f + r2 * 8.0f) * effScale;
      const float w = 6.2f + r3 * 5.2f;
      emitFlake(nestFrontW_, nestFrontH_, frontOriginX, frontOriginY, ox, oy, w, (r2 - 0.5f) * kPi, id, kNestShavingPalette[i % 3], amt * 0.78f);
    }
  }

  context_->OMSetRenderTargets(0, nullptr, nullptr);
  nestCachedScale_ = effScale;
  nestCachedAmt_ = amt;
  return true;
}

void Dx11Renderer::shutdown() {
  if (context_) {
    context_->ClearState();
    context_->Flush();
  }
  releaseSleepNestCache();
  currDirtyRects_.clear();
  prevDirtyRects_[0].clear();
  prevDirtyRects_[1].clear();
  presentDirtyRects_.clear();
  dirtyBufferSlot_ = 0;
  fullClearFramesRemaining_ = 2;
  tsEndQuery_.reset();
  tsStartQuery_.reset();
  tsDisjointQuery_.reset();
  gpuFenceQuery_.reset();
  gpuFencePending_ = false;
  gpuTimestampsPending_ = false;
  signpostSrv_.reset();
  signpostTex_.reset();
  signpostTexW_ = 0;
  signpostTexH_ = 0;
  signpostUploadedVer_ = 0;
  signpostVisible_ = false;
  spriteConstantBuffer_.reset();
  spriteSampler_.reset();
  clearPixelShader_.reset();
  spritePixelShader_.reset();
  replaceBlendState_.reset();
  blendState_.reset();
  rasterizerState_.reset();
  particleConstantBuffer_.reset();
  constantBuffer_.reset();
  particlePixelShader_.reset();
  drawerPixelShader_.reset();
  ballPixelShader_.reset();
  seedPixelShader_.reset();
  housePixelShader_.reset();
  pixelShader_.reset();
  vertexShader_.reset();
  rtv_.reset();
  dcompVisual_.reset();
  dcompTarget_.reset();
  dcompDevice_.reset();
  retiringSwapChain_.reset();
  retiringFrames_ = 0;
  handoffCommitPending_ = false;
  swapChain_.reset();
  dxgiFactory_.reset();
  context_.reset();
  device_.reset();
  hwnd_ = nullptr;
  diag_.initialized = false;
}

} // namespace ponpon
