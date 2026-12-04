#include "ui/DebugOverlay.h"

#include "core/Renderer.h"
#include "mod/BedrockRenderer.h"
#include "mod/Config.h"

#include <fmt/format.h>

#include <sstream>

namespace bedrock_renderer::ui {

std::string DebugOverlay::buildText(core::Runtime const& runtime) {
    std::ostringstream out;

    out << fmt::format("BedrockRenderer {} | target MC {}",
                       kModVersion,
                       kTargetMinecraft) << '\n';

    if (!runtime.presentHookActive()) {
        out << "Frame measurement: inactive (enable_present_hook=false or install failed)";
        return out.str();
    }

    auto const& cfg = runtime.config();

    auto session = runtime.profiler().sessionSummary();
    auto window = runtime.profiler().snapshotWindow();

    out << fmt::format("FPS now {:.1f} (smoothed {:.1f}, session peak {:.1f})",
                       runtime.profiler().currentFps(),
                       runtime.profiler().smoothedFps(),
                       runtime.profiler().peakFps()) << '\n';
    out << fmt::format("Frame: mean {:.2f} ms | 1% low {:.1f} fps | p99 {:.2f} ms",
                       window.meanFrameMs(),
                       window.onePercentLowFps(),
                       window.percentileFrameMs(0.99)) << '\n';
    out << fmt::format(
        "Session: {} frames | spikes >{:.0f} ms: {} | backend: {}",
        session.frames,
        cfg.diagnostics.spike_threshold_ms,
        window.spikeCount(cfg.diagnostics.spike_threshold_ms),
        runtime.graphics().activeBackend) << '\n';

    if (cfg.overlay.show_percentiles) {
        out << fmt::format("p50 {:.2f} | p95 {:.2f} | max {:.2f} ms",
                           window.percentileFrameMs(0.50),
                           window.percentileFrameMs(0.95),
                           window.maxFrameMs());
    }

    return out.str();
}

} // namespace bedrock_renderer::ui
