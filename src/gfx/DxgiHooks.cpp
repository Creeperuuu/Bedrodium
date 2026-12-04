#include "gfx/DxgiHooks.hpp"

#include <d3d11.h>
#include <ll/api/memory/Hook.h>

#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>

using Microsoft::WRL::ComPtr;

namespace fl::gfx {
namespace {

using ll::memory::HookPriority;

using PresentFn   = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);
using Present1Fn  = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain1*, UINT, UINT, DXGI_PRESENT_PARAMETERS const*);
using ResizeFn    = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT, UINT, DXGI_FORMAT, UINT);
using Resize1Fn   = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain3*, UINT, UINT, UINT, DXGI_FORMAT, UINT, UINT const*, IUnknown* const*);
using CreateDsvFn = void(STDMETHODCALLTYPE*)(ID3D12Device*, ID3D12Resource*, D3D12_DEPTH_STENCIL_VIEW_DESC const*, D3D12_CPU_DESCRIPTOR_HANDLE);
using ExecuteFn   = void(STDMETHODCALLTYPE*)(ID3D12CommandQueue*, UINT, ID3D12CommandList* const*);
using CreateSCFn  = HRESULT(STDMETHODCALLTYPE*)(IDXGIFactory2*, IUnknown*, HWND, DXGI_SWAP_CHAIN_DESC1 const*,
                                                DXGI_SWAP_CHAIN_FULLSCREEN_DESC const*, IDXGIOutput*, IDXGISwapChain1**);

struct Target { void* addr = nullptr; void* detour = nullptr; void* orig = nullptr; bool hooked = false; };

struct State {
    std::mutex                  mutex;
    Callbacks                   cb;
    D3DInfo                     info;
    ComPtr<ID3D12CommandQueue>  presentQueue;     // passed to CreateSwapChainForHwnd (exact queue the game presents on)
    ComPtr<ID3D12CommandQueue>  lastDirectQueue;  // fallback: most recent DIRECT queue seen in ExecuteCommandLists
    std::atomic<ID3D12CommandQueue*> lastQueueRaw{nullptr};
    std::atomic<uint64_t>       presents{0};
    bool                        installed = false;
    Target                      present, present1, resize, resize1, execute, createSC, createDsv;
    std::vector<DepthTarget>    depth;            // bounded; cleared on resize
    std::atomic<bool>           closed{false};    // detours only forward once set (uninstall in progress)
    std::atomic<int>            inFlight{0};      // running detours; uninstall waits for 0 before and after unhooking
};
State S;

struct Guard {
    Guard() { S.inFlight.fetch_add(1, std::memory_order_acq_rel); }
    ~Guard() { S.inFlight.fetch_sub(1, std::memory_order_acq_rel); }
    bool open() const { return !S.closed.load(std::memory_order_acquire); }
};
void waitIdle() { for (int i = 0; i < 500 && S.inFlight.load(std::memory_order_acquire) > 0; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(2)); }
thread_local bool tlInPresent = false;

void observe(IDXGISwapChain* chain) {
    DXGI_SWAP_CHAIN_DESC d{};
    if (FAILED(chain->GetDesc(&d))) return;
    D3DInfo i;
    i.captured = true; i.swapChain = reinterpret_cast<uintptr_t>(chain);
    i.width = d.BufferDesc.Width; i.height = d.BufferDesc.Height; i.format = d.BufferDesc.Format; i.bufferCount = d.BufferCount;
    ComPtr<ID3D12Device> d12;
    if (SUCCEEDED(chain->GetDevice(IID_PPV_ARGS(&d12)))) { i.api = Api::D3D12; i.device = reinterpret_cast<uintptr_t>(d12.Get()); }
    else {
        ComPtr<ID3D11Device> d11;
        if (SUCCEEDED(chain->GetDevice(IID_PPV_ARGS(&d11)))) { i.api = Api::D3D11; i.device = reinterpret_cast<uintptr_t>(d11.Get()); }
    }
    i.presents = ++S.presents;
    std::lock_guard l(S.mutex);
    i.queue = reinterpret_cast<uintptr_t>(S.presentQueue ? S.presentQueue.Get() : S.lastDirectQueue.Get());
    S.info = i;
}

void runPresentCallback(IDXGISwapChain* chain) {
    observe(chain);
    Callbacks cb; { std::lock_guard l(S.mutex); cb = S.cb; }
    if (cb.onPresent) { try { cb.onPresent(chain); } catch (...) {} }
}

HRESULT STDMETHODCALLTYPE hkPresent(IDXGISwapChain* c, UINT sync, UINT flags) {
    Guard g;
    if (g.open() && !tlInPresent && !(flags & DXGI_PRESENT_TEST)) {
        tlInPresent = true;
        runPresentCallback(c);
        HRESULT hr = reinterpret_cast<PresentFn>(S.present.orig)(c, sync, flags);
        tlInPresent = false;
        return hr;
    }
    return reinterpret_cast<PresentFn>(S.present.orig)(c, sync, flags);
}

HRESULT STDMETHODCALLTYPE hkPresent1(IDXGISwapChain1* c, UINT sync, UINT flags, DXGI_PRESENT_PARAMETERS const* p) {
    Guard g;
    if (g.open() && !tlInPresent && !(flags & DXGI_PRESENT_TEST)) {
        tlInPresent = true;
        runPresentCallback(c);
        HRESULT hr = reinterpret_cast<Present1Fn>(S.present1.orig)(c, sync, flags, p);
        tlInPresent = false;
        return hr;
    }
    return reinterpret_cast<Present1Fn>(S.present1.orig)(c, sync, flags, p);
}

void resizeBegin() { { std::lock_guard l(S.mutex); S.depth.clear(); } Callbacks cb; { std::lock_guard l(S.mutex); cb = S.cb; } if (cb.onResizeBegin) cb.onResizeBegin(); }
void resizeEnd()   { Callbacks cb; { std::lock_guard l(S.mutex); cb = S.cb; } if (cb.onResizeEnd) cb.onResizeEnd(); }

HRESULT STDMETHODCALLTYPE hkResize(IDXGISwapChain* c, UINT n, UINT w, UINT h, DXGI_FORMAT f, UINT fl) {
    Guard g;
    if (g.open()) resizeBegin();
    HRESULT hr = reinterpret_cast<ResizeFn>(S.resize.orig)(c, n, w, h, f, fl);
    if (g.open()) resizeEnd();
    return hr;
}

HRESULT STDMETHODCALLTYPE hkResize1(IDXGISwapChain3* c, UINT n, UINT w, UINT h, DXGI_FORMAT f, UINT fl, UINT const* m, IUnknown* const* q) {
    Guard g;
    if (g.open()) resizeBegin();
    HRESULT hr = reinterpret_cast<Resize1Fn>(S.resize1.orig)(c, n, w, h, f, fl, m, q);
    if (g.open()) resizeEnd();
    return hr;
}

void STDMETHODCALLTYPE hkExecute(ID3D12CommandQueue* q, UINT n, ID3D12CommandList* const* lists) {
    Guard g;
    if (g.open() && q && q != S.lastQueueRaw.load(std::memory_order_relaxed)) {   // hot path: only the pointer compare per call
        D3D12_COMMAND_QUEUE_DESC d = q->GetDesc();
        if (d.Type == D3D12_COMMAND_LIST_TYPE_DIRECT) {
            std::lock_guard l(S.mutex);
            S.lastDirectQueue = q; S.lastQueueRaw.store(q, std::memory_order_relaxed);
        }
    }
    reinterpret_cast<ExecuteFn>(S.execute.orig)(q, n, lists);
}

HRESULT STDMETHODCALLTYPE hkCreateSC(IDXGIFactory2* f, IUnknown* dev, HWND hwnd, DXGI_SWAP_CHAIN_DESC1 const* d,
                                     DXGI_SWAP_CHAIN_FULLSCREEN_DESC const* fs, IDXGIOutput* out, IDXGISwapChain1** sc) {
    Guard g;
    ComPtr<ID3D12CommandQueue> q;
    if (g.open() && dev && SUCCEEDED(dev->QueryInterface(IID_PPV_ARGS(&q))) && q) { std::lock_guard l(S.mutex); S.presentQueue = q; }
    return reinterpret_cast<CreateSCFn>(S.createSC.orig)(f, dev, hwnd, d, fs, out, sc);
}

void STDMETHODCALLTYPE hkCreateDsv(ID3D12Device* dev, ID3D12Resource* res, D3D12_DEPTH_STENCIL_VIEW_DESC const* desc, D3D12_CPU_DESCRIPTOR_HANDLE h) {
    Guard g;
    reinterpret_cast<CreateDsvFn>(S.createDsv.orig)(dev, res, desc, h);
    if (!g.open() || !res) return;
    D3D12_RESOURCE_DESC rd = res->GetDesc();                  // read-only query; no reference kept
    if (rd.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D) return;
    std::lock_guard l(S.mutex);
    for (auto& t : S.depth)
        if (t.width == rd.Width && t.height == rd.Height && t.format == rd.Format && t.samples == rd.SampleDesc.Count) { ++t.views; return; }
    if (S.depth.size() < 32) S.depth.push_back({UINT(rd.Width), rd.Height, rd.SampleDesc.Count, rd.Format, 1});
}

bool hookOne(Target& t, void* addr, void* detour) {
    t.addr = addr; t.detour = detour;
    t.hooked = ll::memory::hook(addr, detour, &t.orig, HookPriority::Normal) == 0;
    return t.hooked;
}
void unhookOne(Target& t) { if (t.hooked) { ll::memory::unhook(t.addr, t.detour); t.hooked = false; } }

}  // namespace

bool DxgiHooks::install(Callbacks cb, std::string* error) {
    auto fail = [&](char const* m) { if (error) *error = m; return false; };
    if (S.installed) return true;
    S.closed = false;
    { std::lock_guard l(S.mutex); S.cb = std::move(cb); }

    // Throw-away window + D3D11 device/swapchain: gives DXGI vtables.
    WNDCLASSEXW wc{sizeof(wc)}; wc.lpfnWndProc = DefWindowProcW; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"FluidiumDummy";
    RegisterClassExW(&wc);
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"fl", WS_OVERLAPPED, 0, 0, 64, 64, nullptr, nullptr, wc.hInstance, nullptr);
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2; sd.BufferDesc.Width = 64; sd.BufferDesc.Height = 64; sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD; sd.OutputWindow = hwnd;
    sd.SampleDesc.Count = 1; sd.Windowed = TRUE;
    D3D_FEATURE_LEVEL lvl[] = {D3D_FEATURE_LEVEL_11_0};
    ComPtr<ID3D11Device> dev; ComPtr<ID3D11DeviceContext> ctx; ComPtr<IDXGISwapChain> sc;
    HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, lvl, 1, D3D11_SDK_VERSION, &sd, &sc, &dev, nullptr, &ctx);

    void** scVt = nullptr; void** qVt = nullptr; void** factVt = nullptr; void** dVt = nullptr;
    if (SUCCEEDED(hr) && sc) scVt = *reinterpret_cast<void***>(sc.Get());
    ComPtr<IDXGIFactory2> fact2; { ComPtr<IDXGIFactory1> f1; if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&f1)))) f1.As(&fact2); }
    if (fact2) factVt = *reinterpret_cast<void***>(fact2.Get());
    ComPtr<ID3D12Device> d12; ComPtr<ID3D12CommandQueue> q12;
    if (SUCCEEDED(D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&d12)))) {
        dVt = *reinterpret_cast<void***>(d12.Get());
        D3D12_COMMAND_QUEUE_DESC qd{}; qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        if (SUCCEEDED(d12->CreateCommandQueue(&qd, IID_PPV_ARGS(&q12)))) qVt = *reinterpret_cast<void***>(q12.Get());
    }
    // Slots are read while the dummy objects are alive; the code they point to lives in dxgi.dll / d3d12.dll.
    void* aPresent = scVt ? scVt[8] : nullptr, *aResize = scVt ? scVt[13] : nullptr, *aPresent1 = scVt ? scVt[22] : nullptr;
    void* aResize1 = scVt ? scVt[39] : nullptr, *aExec = qVt ? qVt[10] : nullptr, *aCreate = factVt ? factVt[15] : nullptr;
    void* aDsv = dVt ? dVt[21] : nullptr;                   // ID3D12Device::CreateDepthStencilView
    sc.Reset(); ctx.Reset(); dev.Reset(); q12.Reset(); d12.Reset(); fact2.Reset();
    DestroyWindow(hwnd); UnregisterClassW(wc.lpszClassName, wc.hInstance);
    if (!aPresent || !aResize) return fail("could not resolve IDXGISwapChain vtable");

    bool ok = hookOne(S.present, aPresent, reinterpret_cast<void*>(&hkPresent)) && hookOne(S.resize, aResize, reinterpret_cast<void*>(&hkResize));
    // Optional hooks: failure is tolerated (e.g. no D3D12 on this machine).
    if (ok && aPresent1) hookOne(S.present1, aPresent1, reinterpret_cast<void*>(&hkPresent1));
    if (ok && aResize1)  hookOne(S.resize1, aResize1, reinterpret_cast<void*>(&hkResize1));
    if (ok && aExec)     hookOne(S.execute, aExec, reinterpret_cast<void*>(&hkExecute));
    if (ok && aCreate)   hookOne(S.createSC, aCreate, reinterpret_cast<void*>(&hkCreateSC));
    if (ok && aDsv)      hookOne(S.createDsv, aDsv, reinterpret_cast<void*>(&hkCreateDsv));
    if (!ok) { uninstall(); return fail("hooking IDXGISwapChain::Present/ResizeBuffers failed"); }
    S.installed = true; return true;
}

void DxgiHooks::uninstall() {
    S.closed = true;                 // detours stop doing work and only forward to the originals
    waitIdle();                      // let calls that are already running finish before their trampolines go away
    for (Target* t : {&S.createDsv, &S.createSC, &S.execute, &S.resize1, &S.present1, &S.resize, &S.present}) unhookOne(*t);
    waitIdle();                      // a call that entered just before the unhook
    std::lock_guard l(S.mutex);
    S.installed = false; S.cb = {}; S.presentQueue.Reset(); S.lastDirectQueue.Reset(); S.lastQueueRaw = nullptr; S.info = {}; S.depth.clear();
}

std::vector<DepthTarget> DxgiHooks::depthTargets() { std::lock_guard l(S.mutex); return S.depth; }

D3DInfo DxgiHooks::info() { std::lock_guard l(S.mutex); return S.info; }

ComPtr<ID3D12CommandQueue> DxgiHooks::directQueue() {
    std::lock_guard l(S.mutex);
    return S.presentQueue ? S.presentQueue : S.lastDirectQueue;
}

}  // namespace fl::gfx
