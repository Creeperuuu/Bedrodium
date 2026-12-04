#pragma once

// SwapChainSpy — v0.1 reverse-engineering / diagnostics layer.
//
// Purpose: measure real frame times without touching game code.
//
// Technique (graphics-API-level, no game internals involved):
//  1. Create a temporary 1x1 D3D11 swap chain of our own (hidden window).
//  2. COM interface vtables live in dxgi.dll's read-only data section and are
//     shared by every IDXGISwapChain instance in the process. We locate the
//     Present (index 8) and Present1 (index 19) entries from our dummy
//     object's vtable.
//  3. VirtualProtect the vtable page and swap both entries to our detours.
//     The game's swap chains share the same vtable, so their present calls
//     pass through our measurement code.
//  4. Every detour calls the original function and does nothing else except
//     timing (QueryPerformanceCounter) and backend detection
//     (IDXGISwapChain::GetDevice with ID3D11Device / ID3D12Device IIDs).
//  5. On disable, the original function pointers are restored. Every step
//     has a safe fallback: if any step fails, the spy reports failure and
//     leaves the process completely untouched.
//
// Details and risks are documented in docs/RE-NOTES.md.

#ifndef _WIN32

namespace bedrock_renderer::diagnostics {

// Non-Windows stub: the spy is a no-op off-platform so the portable core can
// still be compiled and unit-tested elsewhere.
class SwapChainSpy {
public:
    static SwapChainSpy& getInstance();
    bool install();
    void remove();
    bool installed() const;
    bool recording() const;
    void setRecording(bool);
    std::string activeBackend() const;
    std::uint64_t presentCalls() const;
    using FrameSinkFn = void (*)(double intervalMs);
    static void setSink(FrameSinkFn);
    static void recordFrame(double);
};

} // namespace bedrock_renderer::diagnostics

#else

#include <dxgi.h>

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>

namespace bedrock_renderer::diagnostics {

class SwapChainSpy {
public:
    static SwapChainSpy& getInstance();

    SwapChainSpy(const SwapChainSpy&) = delete;
    SwapChainSpy& operator=(const SwapChainSpy&) = delete;

    // Installs the vtable detour. Returns false (and does nothing) if any
    // step fails. Idempotent.
    bool install();

    // Restores the original vtable entries. Safe to call any time.
    void remove();

    bool installed() const { return installed_.load(std::memory_order_acquire); }
    bool recording() const { return recording_.load(std::memory_order_relaxed); }

    // Gate measurement without removing the hook (used by `.br` toggles).
    void setRecording(bool on) { recording_.store(on, std::memory_order_relaxed); }

    // Backend reported by the swap chain we last saw ("Direct3D 11", ...).
    std::string activeBackend() const;

    // Statistics / counters for `.br info`.
    std::uint64_t presentCalls() const { return presentCalls_.load(std::memory_order_relaxed); }

    // Callback used by the detours to feed the frame profiler.
    using FrameSinkFn = void (*)(double intervalMs);
    static void setSink(FrameSinkFn sink);
    static void recordFrame(double intervalMs);

private:
    SwapChainSpy() = default;

    static HRESULT STDMETHODCALLTYPE presentDetour(IDXGISwapChain* self, UINT syncInterval, UINT flags);
    static HRESULT STDMETHODCALLTYPE present1Detour(
        IDXGISwapChain1* self,
        UINT syncInterval,
        UINT flags,
        const DXGI_PRESENT_PARAMETERS* params
    );

    void onPresent(IDXGISwapChain* self, UINT flags);

    std::atomic<bool> installed_{false};
    std::atomic<bool> recording_{false};

    void** vtable_ = nullptr;          // shared IDXGISwapChain1 vtable in dxgi.dll
    void* originalPresent_ = nullptr;  // vtable index 8
    void* originalPresent1_ = nullptr; // vtable index 19
    bool patched_ = false;

    std::atomic<std::uint64_t> presentCalls_{0};
    std::atomic<int> backendId_{0}; // 0 unknown, 1 D3D11, 2 D3D12, 3 other
    mutable std::mutex backendMutex_;

    // Present-interval bookkeeping (render thread only; race-tolerant).
    std::atomic<std::int64_t> lastPresentQpc_{0};
    std::int64_t qpcFrequency_ = 0;
    std::uint32_t backendKey_ = 0; // last swap chain pointer seen
};

} // namespace bedrock_renderer::diagnostics

#endif
