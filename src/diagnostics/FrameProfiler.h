#pragma once

#include "diagnostics/FrameStats.h"
#include "diagnostics/FPSCounter.h"

#include <algorithm>
#include <mutex>

namespace bedrock_renderer::diagnostics {

// Session-level summary: exact totals, cheap to copy.
struct FrameSessionSummary {
    std::uint64_t frames = 0;
    double totalMs = 0.0;
    double meanFrameMs = 0.0;
    double meanFps = 0.0;
    double maxFrameMs = 0.0;
};

// Thread-safe façade over the frame statistics. Frames are submitted from the
// render/present thread; snapshots are taken from the command/chat thread.
class FrameProfiler {
public:
    explicit FrameProfiler(std::size_t windowSize = 600)
    : recent_(windowSize) {}

    void setWindowSize(std::size_t size) {
        std::lock_guard lock(mutex_);
        recent_.setWindowSize(size);
    }

    void setSpikeThreshold(double thresholdMs) { spikeThresholdMs_ = thresholdMs; }

    // Called once per presented frame with the interval since the previous
    // presentation, in milliseconds.
    void submitFrame(double frameMs) {
        std::lock_guard lock(mutex_);
        recent_.submit(frameMs);
        session_.frames += 1;
        session_.totalMs += frameMs;
        session_.maxFrameMs = std::max(session_.maxFrameMs, frameMs);
        fpsCounter_.onFrame(frameMs);
    }

    // Copies the rolling-window statistics (percentiles, 1% low, spikes).
    FrameStats snapshotWindow() const {
        std::lock_guard lock(mutex_);
        return recent_;
    }

    // Session totals (unbounded, exact).
    FrameSessionSummary sessionSummary() const {
        std::lock_guard lock(mutex_);
        FrameSessionSummary s = session_;
        if (s.frames > 0) {
            s.meanFrameMs = s.totalMs / static_cast<double>(s.frames);
            s.meanFps = 1000.0 / s.meanFrameMs;
        }
        return s;
    }

    double currentFps() const {
        std::lock_guard lock(mutex_);
        return fpsCounter_.currentFps();
    }

    double smoothedFps() const {
        std::lock_guard lock(mutex_);
        return fpsCounter_.smoothedFps();
    }

    double peakFps() const {
        std::lock_guard lock(mutex_);
        return fpsCounter_.peakFps();
    }

    double spikeThresholdMs() const { return spikeThresholdMs_; }

    // Clears window and session; used when the measurement source changes.
    void reset() {
        std::lock_guard lock(mutex_);
        recent_.reset();
        session_ = FrameSessionSummary{};
        fpsCounter_.reset();
    }

private:
    mutable std::mutex mutex_;
    FrameStats recent_; // rolling window (percentiles / 1% low / spikes)
    FrameSessionSummary session_;
    FPSCounter fpsCounter_;
    double spikeThresholdMs_ = 50.0;
};

} // namespace bedrock_renderer::diagnostics
