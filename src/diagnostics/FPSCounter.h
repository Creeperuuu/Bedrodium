#pragma once

// Portable instantaneous FPS counter. No platform or game dependencies.
// Fed one frame interval at a time (milliseconds between consecutive
// presentations) by the frame source (SwapChainSpy today, a render hook in
// Phase 2).

#include <cstddef>
#include <deque>
#include <cstdint>

namespace bedrock_renderer::diagnostics {

class FPSCounter {
public:
    explicit FPSCounter(std::size_t rollFrames = 120)
    : rollFrames_(rollFrames) {}

    void onFrame(double frameMs) {
        if (!(frameMs > 0.0)) return; // ignore measurement glitches

        window_.push_back(frameMs);
        while (window_.size() > rollFrames_) window_.pop_front();

        // Exponential moving average, standard smoothing for a live readout.
        emaFrameMs_ = (emaFrameMs_ <= 0.0) ? frameMs
                                           : emaAlpha_ * frameMs + (1.0 - emaAlpha_) * emaFrameMs_;

        double fps = 1000.0 / frameMs;
        if (fps > peakFps_) peakFps_ = fps;
        ++frameCount_;
    }

    // Mean FPS over the rolling window.
    double currentFps() const {
        if (window_.empty()) return 0.0;
        double sum = 0.0;
        for (double t : window_) sum += t;
        double mean = sum / static_cast<double>(window_.size());
        return mean > 0.0 ? 1000.0 / mean : 0.0;
    }

    double currentFrameMs() const {
        if (window_.empty()) return 0.0;
        double sum = 0.0;
        for (double t : window_) sum += t;
        return sum / static_cast<double>(window_.size());
    }

    double smoothedFps() const {
        return emaFrameMs_ > 0.0 ? 1000.0 / emaFrameMs_ : 0.0;
    }

    double peakFps() const { return peakFps_; }
    std::uint64_t frameCount() const { return frameCount_; }
    std::size_t rollFrames() const { return rollFrames_; }

    void reset() {
        window_.clear();
        emaFrameMs_ = 0.0;
        peakFps_ = 0.0;
        frameCount_ = 0;
    }

private:
    std::deque<double> window_;
    std::size_t rollFrames_;
    double emaFrameMs_ = 0.0;
    double emaAlpha_ = 0.1;
    double peakFps_ = 0.0;
    std::uint64_t frameCount_ = 0;
};

} // namespace bedrock_renderer::diagnostics
