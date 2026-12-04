#include "mod/Commands.h"

#include "core/Logger.h"
#include "core/Renderer.h"
#include "diagnostics/SwapChainSpy.h"
#include "ui/DebugOverlay.h"
#include "mod/BedrockRenderer.h"
#include "mod/Config.h"

#include "ll/api/command/CommandHandle.h"
#include "ll/api/command/CommandRegistrar.h"

#include <fmt/format.h>

#include <string>

namespace bedrock_renderer::mod {

namespace {

// Client-side commands: CommandRegistrar::getInstance(true).
// (false would register a server-side command.)
ll::command::CommandHandle& brCommand() {
    return ll::command::CommandRegistrar::getInstance(true).getOrCreateCommand(
        "br",
        "BedrockRenderer diagnostics (v0.1: measurement only, no rendering changes)"
    );
}

void outputLines(ll::command::CommandOutput& output, std::string const& text) {
    // Client chat has no multi-line output primitive; emit one line per call.
    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        if (end > start) output.success(std::string_view(text).substr(start, end - start));
        start = end + 1;
    }
}

void reportNoData(ll::command::CommandOutput& output) {
    output.error("No frame data yet — start moving in a world, or check that "
                 "diagnostics.enable_present_hook is true and the hook installed "
                 "successfully (see `.br info`).");
}

void registerInfo() {
    brCommand().text("info").execute([](ll::command::CommandOrigin const&,
                                        ll::command::CommandOutput& output) {
        auto& runtime = core::Runtime::getInstance();

        outputLines(output, fmt::format(
            "BedrockRenderer {} — LeviLamina client mod, target MC {}",
            kModVersion,
            kTargetMinecraft
        ));
        outputLines(output, fmt::format(
            "Present hook: {} ({} present calls observed)",
            runtime.presentHookActive() ? "active" : "inactive",
            runtime.presentCallCount()
        ));
        if (!runtime.graphicsSummary().empty()) {
            outputLines(output, runtime.graphicsSummary());
        }
        std::string backend = runtime.graphics().activeBackend;
        if (!backend.empty()) {
            outputLines(output, fmt::format("Render backend in use: {}", backend));
        }
    });
}

void registerFps() {
    brCommand().text("fps").execute([](ll::command::CommandOrigin const&,
                                       ll::command::CommandOutput& output) {
        auto& profiler = core::Runtime::getInstance().profiler();

        auto session = profiler.sessionSummary();
        if (session.frames == 0) {
            reportNoData(output);
            return;
        }
        output.success(fmt::format(
            "FPS: now {:.1f} | smoothed {:.1f} | peak {:.1f}",
            profiler.currentFps(),
            profiler.smoothedFps(),
            profiler.peakFps()
        ));
        output.success(fmt::format(
            "Frame time (rolling): {:.2f} ms | session mean {:.2f} ms over {} frames",
            profiler.snapshotWindow().meanFrameMs(),
            session.meanFrameMs,
            session.frames
        ));
    });
}

void registerProfiler() {
    brCommand().text("profiler").execute([](ll::command::CommandOrigin const&,
                                            ll::command::CommandOutput& output) {
        auto& runtime = core::Runtime::getInstance();
        auto& profiler = runtime.profiler();

        auto session = profiler.sessionSummary();
        if (session.frames == 0) {
            reportNoData(output);
            return;
        }
        auto window = profiler.snapshotWindow();
        double spikeThreshold = runtime.config().diagnostics.spike_threshold_ms;

        output.success(fmt::format(
            "Profiler (rolling window of {} frames):",
            window.windowCapacity()
        ));
        output.success(fmt::format(
            "mean {:.2f} ms ({:.1f} fps) | p50 {:.2f} | p95 {:.2f} | p99 {:.2f} ms",
            window.meanFrameMs(),
            window.meanFps(),
            window.percentileFrameMs(0.50),
            window.percentileFrameMs(0.95),
            window.percentileFrameMs(0.99)
        ));
        output.success(fmt::format(
            "1% low: {:.1f} fps | worst {:.2f} ms | spikes >{:.0f} ms: {}",
            window.onePercentLowFps(),
            window.maxFrameMs(),
            spikeThreshold,
            window.spikeCount(spikeThreshold)
        ));
        output.success(fmt::format(
            "Session: {} frames, {:.2f} s, mean {:.1f} fps",
            session.frames,
            session.totalMs / 1000.0,
            session.meanFps
        ));
    });
}

void registerReload() {
    brCommand().text("reload").execute([](ll::command::CommandOrigin const&,
                                          ll::command::CommandOutput& output) {
        core::Runtime::getInstance().reloadConfig();
        output.success("BedrockRenderer configuration reloaded.");
    });
}

void registerDebug() {
    brCommand().text("debug").execute([](ll::command::CommandOrigin const&,
                                         ll::command::CommandOutput& output) {
        auto& runtime = core::Runtime::getInstance();

        // Overlay is toggleable (development rule #2). In v0.1 the overlay is
        // text-only (chat mode); on-screen drawing arrives with Phase 2.
        auto& cfg = runtime.config();
        cfg.overlay.enabled = !cfg.overlay.enabled;

        if (cfg.overlay.enabled) {
            output.success("Debug overlay enabled (chat mode). Current state:");
            outputLines(output, ui::DebugOverlay::buildText(runtime));
        } else {
            output.success("Debug overlay disabled.");
        }
    });
}

} // namespace

void registerCommands() {
    registerInfo();
    registerFps();
    registerProfiler();
    registerReload();
    registerDebug();
    core::Logger::info("Client command registered: .br info|fps|profiler|reload|debug");
}

} // namespace bedrock_renderer::mod
