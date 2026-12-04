#include "core/Renderer.h"

#include "diagnostics/SwapChainSpy.h"
#include "mod/BedrockRenderer.h"
#include "mod/Config.h"
#include "core/Logger.h"

#include "ll/api/Config.h"

#include <fmt/format.h>

namespace bedrock_renderer::core {

Runtime& Runtime::getInstance() {
    static Runtime instance;
    return instance;
}

void Runtime::initialize(BedrockRendererMod& mod) {
    mod_ = &mod;
    loadConfig();

    // Frame data produced by SwapChainSpy flows into the profiler.
    diagnostics::SwapChainSpy::setSink([](double intervalMs) {
        Runtime::getInstance().profiler_.submitFrame(intervalMs);
    });
}

void Runtime::shutdown() {
    disablePresentHook();
    diagnostics::SwapChainSpy::setSink(nullptr);
    profiler_.reset();
    mod_ = nullptr;
}

bool Runtime::loadConfig() {
    if (!mod_) return false;

    auto path = mod_->self().getConfigDir() / "BedrockRenderer.json";
    if (!ll::config::loadConfig(config_, path)) {
        // First run: write the defaults out so the user can edit them.
        if (!ll::config::saveConfig(config_, path)) {
            Logger::warn("Could not write default config to {}", path.string());
            return false;
        }
        Logger::info("Created default configuration at {}", path.string());
    }
    configLoaded_ = true;
    applyConfig();
    return true;
}

void Runtime::applyConfig() {
    auto const& diag = config_.diagnostics;
    profiler_.setWindowSize(diag.frame_window_size);
    profiler_.setSpikeThreshold(diag.spike_threshold_ms);

    // Present hook follows the config at runtime; `.br reload` re-applies it.
    if (hookEnabled_ && !diag.enable_present_hook) {
        disablePresentHook();
    } else if (!hookEnabled_ && diag.enable_present_hook && mod_) {
        enablePresentHook();
    }

    Logger::debug("Configuration applied (window={}, spike={} ms).",
                  diag.frame_window_size,
                  diag.spike_threshold_ms);
}

void Runtime::reloadConfig() {
    if (loadConfig()) {
        Logger::info("Configuration reloaded.");
    }
}

void Runtime::collectGraphicsInfo() {
    auto env = diagnostics::GraphicsInfo::collect();
    std::lock_guard lock(graphicsMutex_);
    graphics_ = std::move(env);
    graphicsSummaryCache_ = graphics_.summary();
    Logger::info("Graphics environment:\n{}", graphicsSummaryCache_);
}

bool Runtime::enablePresentHook() {
    if (hookEnabled_) return true;
    auto& spy = diagnostics::SwapChainSpy::getInstance();
    if (!spy.install()) return false;
    hookEnabled_ = true;
    profiler_.reset(); // start a clean session at hook time
    return true;
}

void Runtime::disablePresentHook() {
    if (!hookEnabled_) return;
    diagnostics::SwapChainSpy::getInstance().remove();
    hookEnabled_ = false;
}

bool Runtime::presentHookActive() const {
    return hookEnabled_ && diagnostics::SwapChainSpy::getInstance().installed();
}

std::uint64_t Runtime::presentCallCount() const {
    return diagnostics::SwapChainSpy::getInstance().presentCalls();
}

std::string Runtime::graphicsSummary() const {
    std::lock_guard lock(graphicsMutex_);
    return graphicsSummaryCache_;
}

} // namespace bedrock_renderer::core
