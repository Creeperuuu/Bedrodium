#pragma once

// Portable frame-time statistics. No LeviLamina, Windows, or game headers are
// included here so the class can be unit-tested on any platform (see
// tests/PortableDiagnostics.test.cpp).

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace bedrock_renderer::diagnostics {

// Accumulates frame times (milliseconds) into a bounded rolling window and
// derives the metrics used throughout the project:
//   - mean frame time / mean FPS
//   - frame-time percentiles
//   - 1% low FPS (average of the worst 1% of frame times, inverted)
//   - spike count above a threshold
// Session totals (frames, sum, max) are kept separately from the window so
// percentiles stay bounded while long-run averages remain exact.
class FrameStats {
public:
    FrameStats() : FrameStats(600) {}

    explicit FrameStats(std::size_t windowSize) { setWindowSize(windowSize); }

    void setWindowSize(std::size_t size) {
        capacity_ = std::max<std::size_t>(size, 16);
        times_.clear();
        head_ = 0;
        // Keep capacity from growing unboundedly across resets.
        times_.shrink_to_fit();
    }

    // Ignores non-finite and non-positive values: a 0 ms frame is a
    // measurement glitch, not data.
    void submit(double frameMs) {
        if (!isFinitePositive(frameMs)) return;
        if (times_.size() < capacity_) {
            times_.push_back(frameMs);
        } else {
            times_[head_] = frameMs;
            head_ = (head_ + 1) % capacity_;
        }
        ++frameCount_;
        sumMs_ += frameMs;
        maxMs_ = std::max(maxMs_, frameMs);
    }

    std::size_t windowSamples() const { return times_.size(); }
    std::size_t windowCapacity() const { return capacity_; }
    std::uint64_t frameCount() const { return frameCount_; }
    double totalMs() const { return sumMs_; }
    double maxFrameMs() const { return maxMs_; }

    // Mean over all frames since the last reset (not just the window).
    double meanFrameMs() const {
        return frameCount_ == 0 ? 0.0 : sumMs_ / static_cast<double>(frameCount_);
    }

    double meanFps() const {
        double mean = meanFrameMs();
        return mean > 0.0 ? 1000.0 / mean : 0.0;
    }

    // p in [0, 1]; linear interpolation between order statistics.
    // Computed over the rolling window (bounded memory).
    double percentileFrameMs(double p) const {
        if (times_.empty()) return 0.0;
        std::vector<double> sorted(times_);
        std::sort(sorted.begin(), sorted.end());
        double pos = std::clamp(p, 0.0, 1.0) * static_cast<double>(sorted.size() - 1);
        auto lo = static_cast<std::size_t>(std::floor(pos));
        auto hi = static_cast<std::size_t>(std::ceil(pos));
        if (lo == hi) return sorted[lo];
        double frac = pos - static_cast<double>(lo);
        return sorted[lo] + (sorted[hi] - sorted[lo]) * frac;
    }

    // 1% low: average of the worst 1% of window frame times (at least one
    // sample), expressed as FPS. This matches how "1% low" is commonly
    // reported and is robust to a single stall frame.
    double onePercentLowFps() const {
        if (times_.empty()) return 0.0;
        std::vector<double> sorted(times_);
        std::sort(sorted.begin(), sorted.end(), std::greater<double>{});
        auto k = std::max<std::size_t>(
            1,
            static_cast<std::size_t>(
                std::ceil(static_cast<double>(sorted.size()) * 0.01)
            )
        );
        double sum = 0.0;
        for (std::size_t i = 0; i < k; ++i) sum += sorted[i];
        double avgWorst = sum / static_cast<double>(k);
        return avgWorst > 0.0 ? 1000.0 / avgWorst : 0.0;
    }

    std::size_t spikeCount(double thresholdMs) const {
        std::size_t count = 0;
        for (double t : times_) {
            if (t >= thresholdMs) ++count;
        }
        return count;
    }

    void reset() {
        times_.clear();
        head_ = 0;
        frameCount_ = 0;
        sumMs_ = 0.0;
        maxMs_ = 0.0;
    }

private:
    static bool isFinitePositive(double v) {
        return std::isfinite(v) && v > 0.0;
    }

    std::vector<double> times_; // rolling window
    std::size_t head_ = 0;
    std::size_t capacity_ = 600;
    std::uint64_t frameCount_ = 0;
    double sumMs_ = 0.0;
    double maxMs_ = 0.0;
};

} // namespace bedrock_renderer::diagnostics
