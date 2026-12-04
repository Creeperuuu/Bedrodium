#include "diagnostics/SwapChainSpy.h"

#ifndef _WIN32

namespace bedrock_renderer::diagnostics {

SwapChainSpy& SwapChainSpy::getInstance() {
    static SwapChainSpy instance;
    return instance;
}

bool SwapChainSpy::install() { return false; }
void SwapChainSpy::remove() {}
bool SwapChainSpy::installed() const { return false; }
bool SwapChainSpy::recording() const { return false; }
void SwapChainSpy::setRecording(bool) {}
std::string SwapChainSpy::activeBackend() const { return {}; }
std::uint64_t SwapChainSpy::presentCalls() const { return 0; }
void SwapChainSpy::setSink(FrameSinkFn) {}
void SwapChainSpy::recordFrame(double) {}

} // namespace bedrock_renderer::diagnostics

#else

#include "core/Logger.h"

#include <d3d11.h>
#include <d3d12.h>

#include <cstddef>

namespace bedrock_renderer::diagnostics {

namespace {

// vtable slot indices for IDXGISwapChain1, derived from the interface
// declaration order in dxgi.h (see docs/RE-NOTES.md for the derivation).
constexpr std::size_t kPresentIndex = 8;
constexpr std::size_t kPresent1Index = 19;

constexpr int kBackendUnknown = 0;
constexpr int kBackendD3D11 = 1;
constexpr int kBackendD3D12 = 2;
constexpr int kBackendOther = 3;

// Interval above this is treated as a stall (alt-tab, loading screen,
// pause menu), not a frame time, and is not recorded.
constexpr double kMaxRecordedIntervalMs = 5000.0;

SwapChainSpy::FrameSinkFn g_sink = nullptr;

// Swaps one vtable slot and returns the original pointer (nullptr on failure).
void* patchVtableSlot(void** vtable, std::size_t index, void* detour) {
    void** slot = &vtable[index];
    DWORD oldProtect = 0;
    if (!VirtualProtect(slot, sizeof(void*), PAGE_EXECUTE_READWRITE, &oldProtect)) {
        return nullptr;
    }
    void* original = *slot;
    *slot = detour;
    DWORD ignored = 0;
    VirtualProtect(slot, sizeof(void*), oldProtect, &ignored);
    return original;
}

void restoreVtableSlot(void** vtable, std::size_t index, void* original) {
    void** slot = &vtable[index];
    DWORD oldProtect = 0;
    if (!VirtualProtect(slot, sizeof(void*), PAGE_EXECUTE_READWRITE, &oldProtect)) {
        return;
    }
    *slot = original;
    DWORD ignored = 0;
    VirtualProtect(slot, sizeof(void*), oldProtect, &ignored);
}

const char* backendName(int id) {
    switch (id) {
    case kBackendD3D11: return "Direct3D 11";
    case kBackendD3D12: return "Direct3D 12";
    case kBackendOther: return "Other (non-D3D device)";
    default: return "";
    }
}

} // namespace

SwapChainSpy& SwapChainSpy::getInstance() {
    static SwapChainSpy instance;
    return instance;
}

void SwapChainSpy::setSink(FrameSinkFn sink) { g_sink = sink; }

void SwapChainSpy::recordFrame(double intervalMs) {
    if (g_sink) g_sink(intervalMs);
}

bool SwapChainSpy::install() {
    if (installed_.load(std::memory_order_acquire)) return true;

    // 1. Hidden 1x1 window for the temporary swap chain.
    static const wchar_t* kWindowClass = L"BedrockRendererSpyWindow";
    HINSTANCE hInstance = GetModuleHandleW(nullptr);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = hInstance;
    wc.lpszClassName = kWindowClass;
    if (!RegisterClassExW(&wc)) return false;

    HWND hwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        kWindowClass,
        L"",
        WS_POPUP,
        0,
        0,
        1,
        1,
        nullptr,
        nullptr,
        hInstance,
        nullptr
    );

    // 2. Temporary D3D11 device (hardware, WARP fallback).
    static const D3D_FEATURE_LEVEL kFeatureLevels[] = {
        D3D_FEATURE_LEVEL_11_1,
        D3D_FEATURE_LEVEL_11_0,
    };
    ID3D11Device* device = nullptr;
    ID3D11DeviceContext* context = nullptr;
    D3D_FEATURE_LEVEL obtainedLevel = D3D_FEATURE_LEVEL_11_0;
    HRESULT hr = D3D11CreateDevice(
        nullptr,
        D3D_DRIVER_TYPE_HARDWARE,
        nullptr,
        0,
        kFeatureLevels,
        ARRAYSIZE(kFeatureLevels),
        D3D11_SDK_VERSION,
        &device,
        &obtainedLevel,
        &context
    );
    if (FAILED(hr)) {
        hr = D3D11CreateDevice(
            nullptr,
            D3D_DRIVER_TYPE_WARP,
            nullptr,
            0,
            kFeatureLevels,
            ARRAYSIZE(kFeatureLevels),
            D3D11_SDK_VERSION,
            &device,
            &obtainedLevel,
            &context
        );
    }
    if (FAILED(hr)) {
        UnregisterClassW(kWindowClass, hInstance);
        Logger::warn("SwapChainSpy: failed to create a temporary D3D11 device (hr=0x{:08X}); frame measurement disabled.", static_cast<std::uint32_t>(hr));
        return false;
    }

    // 3. The DXGI factory that created the device.
    IDXGIDevice* dxgiDevice = nullptr;
    IDXGIAdapter* adapter = nullptr;
    IDXGIFactory2* factory = nullptr;
    IDXGISwapChain* swapChain = nullptr;
    IDXGISwapChain1* swapChain1 = nullptr;
    bool success = false;

    do {
        if (FAILED(device->QueryInterface(__uuidof(IDXGIDevice), reinterpret_cast<void**>(&dxgiDevice)))) break;
        if (FAILED(dxgiDevice->GetAdapter(&adapter))) break;
        if (FAILED(adapter->GetParent(__uuidof(IDXGIFactory2), reinterpret_cast<void**>(&factory)))) break;

        DXGI_SWAP_CHAIN_DESC1 scd{};
        scd.Width = 1;
        scd.Height = 1;
        scd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        scd.SampleDesc.Count = 1;
        scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        scd.BufferCount = 2;
        scd.Scaling = DXGI_SCALING_STRETCH;
        scd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
        scd.AlphaMode = DXGI_ALPHA_MODE_IGNORE;

        if (FAILED(factory->CreateSwapChainForHwnd(device, hwnd, &scd, nullptr, nullptr, &swapChain))) break;
        if (FAILED(swapChain->QueryInterface(__uuidof(IDXGISwapChain1), reinterpret_cast<void**>(&swapChain1)))) break;

        // 4. The shared vtable: identical for every IDXGISwapChain1 in the
        // process, including the game's.
        vtable_ = *reinterpret_cast<void***>(swapChain1);

        void* origPresent = patchVtableSlot(vtable_, kPresentIndex, reinterpret_cast<void*>(&presentDetour));
        if (!origPresent) break;
        void* origPresent1 = patchVtableSlot(vtable_, kPresent1Index, reinterpret_cast<void*>(&present1Detour));
        if (!origPresent1) {
            restoreVtableSlot(vtable_, kPresentIndex, origPresent);
            break;
        }

        originalPresent_ = origPresent;
        originalPresent1_ = origPresent1;
        patched_ = true;
        LARGE_INTEGER freq{};
        QueryPerformanceFrequency(&freq);
        qpcFrequency_ = freq.QuadPart;
        lastPresentQpc_.store(0, std::memory_order_relaxed);
        presentCalls_.store(0, std::memory_order_relaxed);
        success = true;
    } while (false);

    // 5. Release everything we created; the vtable stays valid because it
    // belongs to dxgi.dll, not to our temporary objects.
    if (swapChain1) swapChain1->Release();
    if (swapChain) swapChain->Release();
    if (factory) factory->Release();
    if (adapter) adapter->Release();
    if (dxgiDevice) dxgiDevice->Release();
    if (context) context->Release();
    if (device) device->Release();
    if (hwnd) DestroyWindow(hwnd);
    UnregisterClassW(kWindowClass, hInstance);

    if (!success) {
        Logger::warn("SwapChainSpy: could not locate or patch the DXGI swap chain vtable; frame measurement disabled.");
        return false;
    }

    installed_.store(true, std::memory_order_release);
    recording_.store(true, std::memory_order_relaxed);
    Logger::info("SwapChainSpy installed: measuring Present/Present1 (observation only, rendering untouched).");
    return true;
}

void SwapChainSpy::remove() {
    if (patched_ && vtable_) {
        restoreVtableSlot(vtable_, kPresentIndex, originalPresent_);
        restoreVtableSlot(vtable_, kPresent1Index, originalPresent1_);
        patched_ = false;
    }
    recording_.store(false, std::memory_order_relaxed);
    installed_.store(false, std::memory_order_release);
}

std::string SwapChainSpy::activeBackend() const {
    int id = backendId_.load(std::memory_order_relaxed);
    return backendName(id);
}

void SwapChainSpy::onPresent(IDXGISwapChain* self, UINT flags) {
    if (!installed_.load(std::memory_order_acquire)) return;
    if (!recording_.load(std::memory_order_relaxed)) return;
    if (flags & DXGI_PRESENT_TEST) return; // probe present, not a real frame

    presentCalls_.fetch_add(1, std::memory_order_relaxed);

    // Backend detection: once per distinct swap chain pointer, cheap COM query.
    std::uint32_t key = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(self));
    int currentBackend = backendId_.load(std::memory_order_relaxed);
    if (key != backendKey_ || currentBackend == kBackendUnknown) {
        backendKey_ = key;
        IUnknown* device = nullptr;
        if (SUCCEEDED(self->GetDevice(__uuidof(ID3D12Device), reinterpret_cast<void**>(&device)))) {
            backendId_.store(kBackendD3D12, std::memory_order_relaxed);
        } else if (SUCCEEDED(self->GetDevice(__uuidof(ID3D11Device), reinterpret_cast<void**>(&device)))) {
            backendId_.store(kBackendD3D11, std::memory_order_relaxed);
        } else {
            backendId_.store(kBackendOther, std::memory_order_relaxed);
        }
        if (device) device->Release();
    }

    // Frame interval = time between consecutive presentations.
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    std::int64_t last = lastPresentQpc_.exchange(now.QuadPart, std::memory_order_relaxed);
    if (last == 0 || qpcFrequency_ <= 0) return;

    double intervalMs =
        static_cast<double>(now.QuadPart - last) * 1000.0 / static_cast<double>(qpcFrequency_);
    if (!(intervalMs > 0.0) || intervalMs > kMaxRecordedIntervalMs) return;

    recordFrame(intervalMs);
}

HRESULT STDMETHODCALLTYPE SwapChainSpy::presentDetour(IDXGISwapChain* self, UINT syncInterval, UINT flags) {
    SwapChainSpy& spy = getInstance();
    auto original = reinterpret_cast<HRESULT (STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT)>(
        spy.originalPresent_);
    HRESULT hr = original(self, syncInterval, flags);

    if (spy.installed_.load(std::memory_order_acquire)) {
        spy.onPresent(self, flags);
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE SwapChainSpy::present1Detour(
    IDXGISwapChain1* self,
    UINT syncInterval,
    UINT flags,
    const DXGI_PRESENT_PARAMETERS* params
) {
    SwapChainSpy& spy = getInstance();
    auto original = reinterpret_cast<HRESULT (STDMETHODCALLTYPE*)(
        IDXGISwapChain1*, UINT, UINT, const DXGI_PRESENT_PARAMETERS*)>(spy.originalPresent1_);
    HRESULT hr = original(self, syncInterval, flags, params);

    if (spy.installed_.load(std::memory_order_acquire)) {
        spy.onPresent(self, flags);
    }
    return hr;
}

} // namespace bedrock_renderer::diagnostics

#endif
