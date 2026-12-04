#include "diagnostics/GraphicsInfo.h"

#ifdef _WIN32

#include <windows.h>
#include <dxgi.h>

#include <fmt/format.h>

#include <sstream>

namespace bedrock_renderer::diagnostics {

std::string GraphicsEnvironment::primaryGpuName() const {
    for (const auto& a : adapters) {
        if (!a.isSoftware && !a.name.empty()) return a.name;
    }
    return adapters.empty() ? "<unknown>" : adapters.front().name;
}

std::string GraphicsEnvironment::primaryGpuDescription() const {
    for (const auto& a : adapters) {
        if (!a.isSoftware) {
            return fmt::format("{} ({:.1f} MiB VRAM, {:04X}:{:04X})",
                               a.name,
                               static_cast<double>(a.dedicatedVideoMemoryBytes) / (1024.0 * 1024.0),
                               a.vendorId,
                               a.deviceId);
        }
    }
    return adapters.empty() ? "<unknown>" : fmt::format("{} (software adapter)", adapters.front().name);
}

std::string GraphicsEnvironment::summary() const {
    std::ostringstream out;
    out << "Graphics APIs loaded:";
    if (loadedGraphicsModules.empty()) {
        out << " none detected";
    } else {
        for (const auto& m : loadedGraphicsModules) out << ' ' << m;
    }
    out << '\n';
    out << "Primary GPU: " << primaryGpuDescription() << '\n';
    if (!activeBackend.empty()) {
        out << "Active render backend: " << activeBackend << '\n';
    }
    return out.str();
}

const char* GraphicsInfo::vendorName(std::uint32_t vendorId) {
    switch (vendorId) {
    case 0x10DE: return "NVIDIA";
    case 0x1002:
    case 0x1022: return "AMD";
    case 0x8086: return "Intel";
    case 0x1414: return "Microsoft";
    default: return "Unknown vendor";
    }
}

namespace {

std::string wideToUtf8(const wchar_t* w) {
    if (!w) return {};
    int len = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (len <= 0) return {};
    std::string out(static_cast<std::size_t>(len) - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, out.data(), len, nullptr, nullptr);
    return out;
}

bool moduleLoaded(const wchar_t* name) { return GetModuleHandleW(name) != nullptr; }

void scanLoadedModules(GraphicsEnvironment& env) {
    struct ApiModule {
        const wchar_t* file;
        const char* label;
    };
    static constexpr ApiModule kModules[] = {
        {L"d3d12.dll", "Direct3D 12"},
        {L"d3d11.dll", "Direct3D 11"},
        {L"d3d10.dll", "Direct3D 10"},
        {L"dxgi.dll", "DXGI"},
        {L"opengl32.dll", "OpenGL"},
        {L"vulkan-1.dll", "Vulkan"},
        {L"libEGL.dll", "ANGLE/EGL"},
        {L"libGLESv2.dll", "ANGLE/GLES2"},
    };
    for (const auto& m : kModules) {
        if (moduleLoaded(m.file)) env.loadedGraphicsModules.push_back(m.label);
    }
}

} // namespace

GraphicsEnvironment GraphicsInfo::collect() {
    GraphicsEnvironment env;
    scanLoadedModules(env);

    IDXGIFactory1* factory = nullptr;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&factory)))) {
        return env; // No DXGI available; leave adapters empty.
    }

    IDXGIAdapter1* adapter = nullptr;
    for (UINT i = 0; factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; ++i) {
        DXGI_ADAPTER_DESC1 desc{};
        if (SUCCEEDED(adapter->GetDesc1(&desc))) {
            GpuAdapter gpu;
            gpu.name = fmt::format("{} {}", vendorName(desc.VendorId), wideToUtf8(desc.Description));
            gpu.dedicatedVideoMemoryBytes = desc.DedicatedVideoMemory;
            gpu.vendorId = desc.VendorId;
            gpu.deviceId = desc.DeviceId;
            gpu.isSoftware = (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0;
            env.adapters.push_back(std::move(gpu));
        }
        adapter->Release();
        adapter = nullptr;
    }

    if (adapter) adapter->Release();
    factory->Release();
    return env;
}

} // namespace bedrock_renderer::diagnostics

#else // !_WIN32

namespace bedrock_renderer::diagnostics {

std::string GraphicsEnvironment::primaryGpuName() const { return {}; }
std::string GraphicsEnvironment::primaryGpuDescription() const { return {}; }
std::string GraphicsEnvironment::summary() const { return {}; }

const char* GraphicsInfo::vendorName(std::uint32_t) { return "Unknown vendor"; }

GraphicsEnvironment GraphicsInfo::collect() { return {}; }

} // namespace bedrock_renderer::diagnostics

#endif
