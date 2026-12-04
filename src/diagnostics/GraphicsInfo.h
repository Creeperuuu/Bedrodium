#pragma once

// Graphics environment detection: loaded graphics modules and DXGI adapter
// identification. Windows-only; guarded so the rest of the project stays
// buildable on other platforms for testing.

#include <cstdint>
#include <string>
#include <vector>

namespace bedrock_renderer::diagnostics {

struct GpuAdapter {
    std::string name;
    std::size_t dedicatedVideoMemoryBytes = 0;
    std::uint32_t vendorId = 0;
    std::uint32_t deviceId = 0;
    bool isSoftware = false; // DXGI_ADAPTER_FLAG_SOFTWARE (WARP etc.)
};

struct GraphicsEnvironment {
    // Graphics API modules found loaded in the process at collection time.
    std::vector<std::string> loadedGraphicsModules;

    // All DXGI adapters (EnumAdapters1).
    std::vector<GpuAdapter> adapters;

    // Active backend, filled by SwapChainSpy once a present is observed
    // ("Direct3D 11" / "Direct3D 12"); empty until then.
    std::string activeBackend;

    std::string primaryGpuName() const;
    std::string primaryGpuDescription() const; // name + VRAM
    std::string summary() const;               // multi-line human-readable block
};

class GraphicsInfo {
public:
    // Enumerates adapters via CreateDXGIFactory1 + EnumAdapters1 and scans
    // loaded modules for known graphics API DLLs. Never touches game state,
    // so it is safe to call at any point.
    static GraphicsEnvironment collect();

    static const char* vendorName(std::uint32_t vendorId);
};

} // namespace bedrock_renderer::diagnostics
