#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <dcomp.h>

#include <chrono>
#include <string>
#include <vector>

#include "ponpon_types.hpp"

namespace ponpon {

// Minimal portable COM smart pointer (works identically on MSYS2 MinGW-w64 and MSVC)
template <typename T>
class ComPtr {
 public:
  ComPtr() = default;
  ~ComPtr() { reset(); }

  ComPtr(const ComPtr&) = delete;
  ComPtr& operator=(const ComPtr&) = delete;

  ComPtr(ComPtr&& other) noexcept : ptr_(other.ptr_) { other.ptr_ = nullptr; }
  ComPtr& operator=(ComPtr&& other) noexcept {
    if (this != &other) {
      reset();
      ptr_ = other.ptr_;
      other.ptr_ = nullptr;
    }
    return *this;
  }

  T* get() const noexcept { return ptr_; }
  T* operator->() const noexcept { return ptr_; }
  explicit operator bool() const noexcept { return ptr_ != nullptr; }

  T** put() noexcept {
    reset();
    return &ptr_;
  }

  void attach(T* ptr) noexcept {
    reset();
    ptr_ = ptr;
  }

  void reset() noexcept {
    if (ptr_) {
      ptr_->Release();
      ptr_ = nullptr;
    }
  }

 private:
  T* ptr_ = nullptr;
};

struct RenderDiagnostics {
  std::wstring adapterName;
  float shaderCompileMs = 0.0f;
  bool shaderCacheHit = false;
  float lastFrameMs = 16.6f;
  float gpuFrameMs = 8.0f;
  float fps = 60.0f;
  int activeQuality = 1;
  int targetFps = 60;
  int width = 0;
  int height = 0;
  bool initialized = false;
  std::wstring lastError;
};

class Dx11Renderer {
 public:
  Dx11Renderer() = default;
  ~Dx11Renderer();

  Dx11Renderer(const Dx11Renderer&) = delete;
  Dx11Renderer& operator=(const Dx11Renderer&) = delete;

  bool initialize(HWND hwnd, int width, int height);
  bool resize(int width, int height);
  bool renderFrame(const SceneSnapshot& snap, float timeSec, bool vsync = true);
  void commitComposition();
  void shutdown();

  struct OverlaySprite {
    bool visible = false;
    float screenX = 0.0f;
    float screenY = 0.0f;
    int width = 0;
    int height = 0;
    float opacity = 1.0f;
    uint64_t version = 0;
    const uint32_t* bgraPixels = nullptr; // premultiplied 0xAARRGGBB (DXGI_FORMAT_B8G8R8A8_UNORM)
  };
  void setSignpostSprite(const OverlaySprite& sprite);

  const RenderDiagnostics& diagnostics() const noexcept { return diag_; }

 private:
  bool createDeviceAndSwapChain();
  bool createCompositionSwapChain(int w, int h, ComPtr<IDXGISwapChain1>& outSc);
  bool createRenderTarget();
  bool compileShaders();
  bool createPipelineStates();
  bool warmupShaderPipeline();
  bool ensureSleepNestCache(float amt, float effScale);
  void releaseSleepNestCache();
  int computeDefaultStripHeight(int workH) const;
  float computeRequiredTopY(const SceneSnapshot& snap) const;
  void updateVisualOffset();
  bool applySwapChainGeometry(int nextW, int nextH, int nextTopY, bool commitNow = true);
  bool beginSwapChainHandoff(int nextW, int nextH, int nextTopY);
  void recordDirtyRect(const RECT& r);
  bool computeEntityRect(float anchorX, float anchorY, float scalePx, float boundRadius, RECT& outRect) const;
  void fillShaderConstants(const SceneSnapshot& snap, float timeSec, PonponShaderConstants& out) const;
  void updateAdaptiveQuality(float gpuMs);
  void setError(const std::wstring& msg);

  HWND hwnd_ = nullptr;
  int width_ = 0;
  int height_ = 0;
  int workWidth_ = 0;
  int workHeight_ = 0;
  int stripTopY_ = 0;
  bool stripExpanded_ = false;
  std::chrono::steady_clock::time_point lastHighContentTime_{};
  static constexpr int kMinStripHeightPx = 360;
  static constexpr float kStripHeightRatio = 0.35f;
  static constexpr int kStripShrinkMarginPx = 48;
  static constexpr float kStripShrinkCooldownSec = 2.5f;

  ComPtr<ID3D11Device> device_;
  ComPtr<ID3D11DeviceContext> context_;
  ComPtr<IDXGIFactory2> dxgiFactory_;
  ComPtr<IDXGISwapChain1> swapChain_;
  ComPtr<IDXGISwapChain1> retiringSwapChain_;
  int retiringFrames_ = 0;
  bool handoffCommitPending_ = false;
  ComPtr<ID3D11RenderTargetView> rtv_;
  ComPtr<ID3D11Query> gpuFenceQuery_;
  ComPtr<ID3D11Query> tsDisjointQuery_;
  ComPtr<ID3D11Query> tsStartQuery_;
  ComPtr<ID3D11Query> tsEndQuery_;
  bool gpuFencePending_ = false;
  bool gpuTimestampsPending_ = false;
  std::chrono::steady_clock::time_point gpuSubmitTime_{};

  ComPtr<IDCompositionDevice> dcompDevice_;
  ComPtr<IDCompositionTarget> dcompTarget_;
  ComPtr<IDCompositionVisual> dcompVisual_;

  ComPtr<ID3D11VertexShader> vertexShader_;
  ComPtr<ID3D11PixelShader> pixelShader_;
  ComPtr<ID3D11PixelShader> housePixelShader_;
  ComPtr<ID3D11PixelShader> seedPixelShader_;
  ComPtr<ID3D11PixelShader> ballPixelShader_;
  ComPtr<ID3D11PixelShader> drawerPixelShader_;
  ComPtr<ID3D11PixelShader> particlePixelShader_;
  ComPtr<ID3D11Buffer> constantBuffer_;
  ComPtr<ID3D11Buffer> particleConstantBuffer_;
  ComPtr<ID3D11PixelShader> spritePixelShader_;
  ComPtr<ID3D11PixelShader> clearPixelShader_;
  ComPtr<ID3D11SamplerState> spriteSampler_;
  ComPtr<ID3D11Buffer> spriteConstantBuffer_;
  ComPtr<ID3D11Texture2D> signpostTex_;
  ComPtr<ID3D11ShaderResourceView> signpostSrv_;
  int signpostTexW_ = 0;
  int signpostTexH_ = 0;
  uint64_t signpostUploadedVer_ = 0;
  bool signpostVisible_ = false;
  float signpostX_ = 0.0f;
  float signpostY_ = 0.0f;
  float signpostW_ = 0.0f;
  float signpostH_ = 0.0f;
  float signpostOpacity_ = 0.0f;

  // Offscreen cached sleep-nest layers (turns 115 draw calls/frame into 2 textured quads)
  ComPtr<ID3D11Texture2D> nestBackTex_;
  ComPtr<ID3D11RenderTargetView> nestBackRtv_;
  ComPtr<ID3D11ShaderResourceView> nestBackSrv_;
  ComPtr<ID3D11Texture2D> nestFrontTex_;
  ComPtr<ID3D11RenderTargetView> nestFrontRtv_;
  ComPtr<ID3D11ShaderResourceView> nestFrontSrv_;
  int nestBackW_ = 0;
  int nestBackH_ = 0;
  int nestFrontW_ = 0;
  int nestFrontH_ = 0;
  float nestBackOriginX_ = 0.0f;
  float nestBackOriginY_ = 0.0f;
  float nestFrontOriginX_ = 0.0f;
  float nestFrontOriginY_ = 0.0f;
  float nestCachedScale_ = -1.0f;
  float nestCachedAmt_ = -1.0f;

  // Double-buffered dirty-rect history for FLIP_SEQUENTIAL targeted clears + Present1
  static constexpr size_t kMaxDirtyRects = 16;
  std::vector<RECT> currDirtyRects_;
  std::vector<RECT> prevDirtyRects_[2];
  std::vector<RECT> presentDirtyRects_;
  int dirtyBufferSlot_ = 0;
  int fullClearFramesRemaining_ = 2;
  bool usePresent1_ = true;

  ComPtr<ID3D11RasterizerState> rasterizerState_;
  ComPtr<ID3D11BlendState> blendState_;
  ComPtr<ID3D11BlendState> replaceBlendState_;

  int activeQuality_ = 0; // Start at eco (48 steps) and ramp smoothly only when GPU timestamp confirms headroom
  int maxAllowedQuality_ = 2;
  bool hadDeviceLost_ = false;
  int targetFps_ = 60;
  float emaGpuMs_ = 4.0f;
  int qualitySamples_ = 0;
  int warmupFramesRemaining_ = 12;

  RenderDiagnostics diag_;
};

} // namespace ponpon
