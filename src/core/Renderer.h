#pragma once

// Runtime — central singleton wiring all v0.1 subsystems together:
// configuration, graphics detection, frame measurement, overlay state.
//
// v0.1 owns no rendering path: everything here either observes (SwapChainSpy)
// or reports (commands, overlay). Rendering modifications start in Phase 2.

#include "diagnostics/GraphicsInfo.h"
#include "diagnostics/FrameProfiler.h"

#include <mutex>
#include <string>

namespace bedrock_renderer {

class BedrockRendererMod;

namespace mod {
struct Config;
}

namespace core {

class Runtime {
public:
    static Runtime& getInstance();

    Runtime(const Runtime&) = delete;
    Runtime& operator=(const Runtime&) = delete;

    // --- lifecycle ----------------------------------------------------------
    void initialize(BedrockRendererMod& mod);   // load config, prepare state
    void shutdown();                            // release everything

    // --- configuration ------------------------------------------------------
    mod::Config& config() { return config_; }
    mod::Config const& config() const { return config_; }
    bool loadConfig();       // reads (or creates) BedrockRenderer.json
    void applyConfig();      // applies config to subsystems (after reload)
    void reloadConfig();     // loadConfig + applyConfig, logs the result

    // --- subsystem control ---------------------------------------------------
    void collectGraphicsInfo();  // DXGI adapters + loaded API modules
    bool enablePresentHook();    // install SwapChainSpy, feed the profiler
    void disablePresentHook();   // restore vtable, stop measuring

    // --- accessors for commands / overlay ------------------------------------
    diagnostics::FrameProfiler& profiler() { return profiler_; }
    diagnostics::GraphicsEnvironment const& graphics() const { return graphics_; }
    bool presentHookActive() const;
    std::uint64_t presentCallCount() const;
    std::string graphicsSummary() const; // cached, thread-safe copy

private:
    Runtime() = default;

    BedrockRendererMod* mod_ = nullptr;
    mod::Config config_;

    diagnostics::FrameProfiler profiler_;
    diagnostics::GraphicsEnvironment graphics_;

    bool hookEnabled_ = false;
    bool configLoaded_ = false;

    mutable std::mutex graphicsMutex_;
    std::string graphicsSummaryCache_;
};

} // namespace core
} // namespace bedrock_renderer
