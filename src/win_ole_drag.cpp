#include "win_ole_drag.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <ole2.h>
#include <shlobj.h>

#include <atomic>
#include <cstring>
#include <limits>
#include <new>

namespace ponpon {
namespace {

// Explicit GUIDs avoid MinGW-w64 / MSVC import-lib differences
constexpr GUID kIID_IUnknown = {
    0x00000000, 0x0000, 0x0000, {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
constexpr GUID kIID_IDataObject = {
    0x0000010E, 0x0000, 0x0000, {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
constexpr GUID kIID_IEnumFORMATETC = {
    0x00000103, 0x0000, 0x0000, {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
constexpr GUID kIID_IDropSource = {
    0x00000121, 0x0000, 0x0000, {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};

bool guidEqual(REFIID a, const GUID& b) {
  return std::memcmp(&a, &b, sizeof(GUID)) == 0;
}

FORMATETC makeHdropFormatEtc() {
  FORMATETC fmt{};
  fmt.cfFormat = CF_HDROP;
  fmt.ptd = nullptr;
  fmt.dwAspect = DVASPECT_CONTENT;
  fmt.lindex = -1;
  fmt.tymed = TYMED_HGLOBAL;
  return fmt;
}

HGLOBAL buildHdropGlobal(const std::wstring& filePath) {
  if (filePath.empty() || filePath.size() > 32760u) return nullptr;
  // Double NUL terminator required by DROPFILES
  const size_t charsWithNuls = filePath.size() + 2u;
  if (charsWithNuls > (std::numeric_limits<size_t>::max() - sizeof(DROPFILES)) / sizeof(wchar_t)) {
    return nullptr;
  }
  const size_t totalBytes = sizeof(DROPFILES) + charsWithNuls * sizeof(wchar_t);
  HGLOBAL hMem = GlobalAlloc(GHND, totalBytes);
  if (!hMem) return nullptr;

  void* raw = GlobalLock(hMem);
  if (!raw) {
    GlobalFree(hMem);
    return nullptr;
  }
  auto* df = static_cast<DROPFILES*>(raw);
  df->pFiles = sizeof(DROPFILES);
  df->fWide = TRUE;
  auto* dest = reinterpret_cast<wchar_t*>(static_cast<unsigned char*>(raw) + sizeof(DROPFILES));
  std::memcpy(dest, filePath.c_str(), filePath.size() * sizeof(wchar_t));
  dest[filePath.size()] = L'\0';
  dest[filePath.size() + 1u] = L'\0';
  GlobalUnlock(hMem);
  return hMem;
}

class SingleFormatEnum final : public IEnumFORMATETC {
 public:
  explicit SingleFormatEnum(const FORMATETC& fmt, ULONG index = 0)
      : fmt_(fmt), index_(index) {}

  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppvObject) override {
    if (!ppvObject) return E_POINTER;
    if (guidEqual(riid, kIID_IUnknown) || guidEqual(riid, kIID_IEnumFORMATETC)) {
      *ppvObject = static_cast<IEnumFORMATETC*>(this);
      AddRef();
      return S_OK;
    }
    *ppvObject = nullptr;
    return E_NOINTERFACE;
  }

  ULONG STDMETHODCALLTYPE AddRef() override {
    return refCount_.fetch_add(1, std::memory_order_relaxed) + 1;
  }

  ULONG STDMETHODCALLTYPE Release() override {
    const ULONG next = refCount_.fetch_sub(1, std::memory_order_acq_rel) - 1;
    if (next == 0) {
      delete this;
    }
    return next;
  }

  HRESULT STDMETHODCALLTYPE Next(ULONG celt, FORMATETC* rgelt, ULONG* pceltFetched) override {
    if (pceltFetched) *pceltFetched = 0;
    if (!rgelt) return E_POINTER;
    if (celt == 0) return S_OK;
    if (index_ == 0) {
      rgelt[0] = fmt_;
      index_ = 1;
      if (pceltFetched) *pceltFetched = 1;
      return (celt == 1) ? S_OK : S_FALSE;
    }
    return S_FALSE;
  }

  HRESULT STDMETHODCALLTYPE Skip(ULONG celt) override {
    if (celt == 0) return S_OK;
    if (index_ == 0) {
      index_ = 1;
      return (celt == 1) ? S_OK : S_FALSE;
    }
    return S_FALSE;
  }

  HRESULT STDMETHODCALLTYPE Reset() override {
    index_ = 0;
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE Clone(IEnumFORMATETC** ppenum) override {
    if (!ppenum) return E_POINTER;
    auto* cloned = new (std::nothrow) SingleFormatEnum(fmt_, index_);
    if (!cloned) {
      *ppenum = nullptr;
      return E_OUTOFMEMORY;
    }
    *ppenum = cloned;
    return S_OK;
  }

 private:
  ~SingleFormatEnum() = default;
  std::atomic<ULONG> refCount_{1};
  FORMATETC fmt_{};
  ULONG index_ = 0;
};

class FileDropDataObject final : public IDataObject {
 public:
  explicit FileDropDataObject(std::wstring path) : filePath_(std::move(path)) {}

  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppvObject) override {
    if (!ppvObject) return E_POINTER;
    if (guidEqual(riid, kIID_IUnknown) || guidEqual(riid, kIID_IDataObject)) {
      *ppvObject = static_cast<IDataObject*>(this);
      AddRef();
      return S_OK;
    }
    *ppvObject = nullptr;
    return E_NOINTERFACE;
  }

  ULONG STDMETHODCALLTYPE AddRef() override {
    return refCount_.fetch_add(1, std::memory_order_relaxed) + 1;
  }

  ULONG STDMETHODCALLTYPE Release() override {
    const ULONG next = refCount_.fetch_sub(1, std::memory_order_acq_rel) - 1;
    if (next == 0) {
      delete this;
    }
    return next;
  }

  HRESULT STDMETHODCALLTYPE GetData(FORMATETC* pFormatEtcIn, STGMEDIUM* pMedium) override {
    if (!pFormatEtcIn || !pMedium) return E_INVALIDARG;
    *pMedium = STGMEDIUM{};
    HRESULT hr = QueryGetData(pFormatEtcIn);
    if (FAILED(hr)) return hr;

    HGLOBAL hMem = buildHdropGlobal(filePath_);
    if (!hMem) return E_OUTOFMEMORY;
    pMedium->tymed = TYMED_HGLOBAL;
    pMedium->hGlobal = hMem;
    pMedium->pUnkForRelease = nullptr;
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE GetDataHere(FORMATETC*, STGMEDIUM*) override {
    return E_NOTIMPL;
  }

  HRESULT STDMETHODCALLTYPE QueryGetData(FORMATETC* pFormatEtc) override {
    if (!pFormatEtc) return E_INVALIDARG;
    if (pFormatEtc->cfFormat != CF_HDROP) return DV_E_FORMATETC;
    if (pFormatEtc->dwAspect != DVASPECT_CONTENT) return DV_E_DVASPECT;
    if ((pFormatEtc->tymed & TYMED_HGLOBAL) == 0) return DV_E_TYMED;
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE GetCanonicalFormatEtc(FORMATETC*, FORMATETC* pOut) override {
    if (pOut) pOut->ptd = nullptr;
    return DATA_S_SAMEFORMATETC;
  }

  HRESULT STDMETHODCALLTYPE SetData(FORMATETC*, STGMEDIUM*, BOOL) override {
    return E_NOTIMPL;
  }

  HRESULT STDMETHODCALLTYPE EnumFormatEtc(DWORD dwDirection, IEnumFORMATETC** ppEnum) override {
    if (!ppEnum) return E_POINTER;
    *ppEnum = nullptr;
    if (dwDirection != DATADIR_GET) return E_NOTIMPL;
    auto* en = new (std::nothrow) SingleFormatEnum(makeHdropFormatEtc(), 0);
    if (!en) return E_OUTOFMEMORY;
    *ppEnum = en;
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE DAdvise(FORMATETC*, DWORD, IAdviseSink*, DWORD*) override {
    return OLE_E_ADVISENOTSUPPORTED;
  }

  HRESULT STDMETHODCALLTYPE DUnadvise(DWORD) override {
    return OLE_E_ADVISENOTSUPPORTED;
  }

  HRESULT STDMETHODCALLTYPE EnumDAdvise(IEnumSTATDATA**) override {
    return OLE_E_ADVISENOTSUPPORTED;
  }

 private:
  ~FileDropDataObject() = default;
  std::atomic<ULONG> refCount_{1};
  std::wstring filePath_;
};

class FileDropSource final : public IDropSource {
 public:
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppvObject) override {
    if (!ppvObject) return E_POINTER;
    if (guidEqual(riid, kIID_IUnknown) || guidEqual(riid, kIID_IDropSource)) {
      *ppvObject = static_cast<IDropSource*>(this);
      AddRef();
      return S_OK;
    }
    *ppvObject = nullptr;
    return E_NOINTERFACE;
  }

  ULONG STDMETHODCALLTYPE AddRef() override {
    return refCount_.fetch_add(1, std::memory_order_relaxed) + 1;
  }

  ULONG STDMETHODCALLTYPE Release() override {
    const ULONG next = refCount_.fetch_sub(1, std::memory_order_acq_rel) - 1;
    if (next == 0) {
      delete this;
    }
    return next;
  }

  HRESULT STDMETHODCALLTYPE QueryContinueDrag(BOOL fEscapePressed, DWORD grfKeyState) override {
    if (fEscapePressed) return DRAGDROP_S_CANCEL;
    if ((grfKeyState & MK_LBUTTON) == 0) return DRAGDROP_S_DROP;
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE GiveFeedback(DWORD) override {
    return DRAGDROP_S_USEDEFAULTCURSORS;
  }

 private:
  ~FileDropSource() = default;
  std::atomic<ULONG> refCount_{1};
};

} // namespace

bool startNativeFileDrag(const std::wstring& filePath) {
  if (filePath.empty()) return false;
  if (GetFileAttributesW(filePath.c_str()) == INVALID_FILE_ATTRIBUTES) {
    return false;
  }

  auto* dataObj = new (std::nothrow) FileDropDataObject(filePath);
  auto* dropSrc = new (std::nothrow) FileDropSource();
  if (!dataObj || !dropSrc) {
    if (dataObj) dataObj->Release();
    if (dropSrc) dropSrc->Release();
    return false;
  }

  DWORD effect = DROPEFFECT_NONE;
  const HRESULT hr = DoDragDrop(dataObj, dropSrc, DROPEFFECT_COPY, &effect);

  dataObj->Release();
  dropSrc->Release();

  return (hr == DRAGDROP_S_DROP) && (effect != DROPEFFECT_NONE);
}

} // namespace ponpon
