#pragma once
// Windows-only. Hooks the game's DXGI/D3D12 entry points so a backend can run work once per presented frame and learn
// which API / device / queue the game really uses. Targets are resolved from a throw-away swapchain + queue (their vtables
// share code with the game's objects), then hooked with ll::memory::hook.
//   IDXGISwapChain::Present (8), ResizeBuffers (13), IDXGISwapChain1::Present1 (18), IDXGISwapChain3::ResizeBuffers1 (39),
//   ID3D12CommandQueue::ExecuteCommandLists (10), IDXGIFactory2::CreateSwapChainForHwnd (15), ID3D12Device::CreateDepthStencilView (21).
// Vtable slots are fixed by the public DXGI/D3D12 ABI; they are NOT game-version specific.
#include <dxgi1_4.h>
#include <d3d12.h>
#include <wrl/client.h>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace fl::gfx {

enum class Api { None, D3D11, D3D12 };

struct D3DInfo {
    bool        captured = false;
    Api         api = Api::None;
    uintptr_t   swapChain = 0, device = 0, queue = 0;   // identity only (no reference held in this struct)
    UINT        width = 0, height = 0, bufferCount = 0;
    DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
    uint64_t    presents = 0;
};

// A depth-stencil resource the game bound to a DSV after the hooks were installed (ID3D12Device::CreateDepthStencilView).
// The one matching the backbuffer size is the scene depth. Recreate it by resizing the window if the list is empty.
struct DepthTarget { UINT width = 0, height = 0, samples = 1; DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN; uint64_t views = 0; };

struct Callbacks {
    std::function<void(IDXGISwapChain*)> onPresent;       // render thread, before the real Present
    std::function<void()>                onResizeBegin;   // release every reference to swapchain buffers here
    std::function<void()>                onResizeEnd;
};

class DxgiHooks {
public:
    static bool  install(Callbacks cb, std::string* error = nullptr);
    static void  uninstall();
    static D3DInfo info();
    static std::vector<DepthTarget> depthTargets();
    // The direct queue the game presents on (D3D12 only). nullptr until seen.
    static Microsoft::WRL::ComPtr<ID3D12CommandQueue> directQueue();
};

}  // namespace fl::gfx
