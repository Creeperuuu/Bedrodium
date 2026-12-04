// Unit tests for the portable diagnostics core (FrameStats / FPSCounter /
// FrameProfiler). No platform dependencies; builds with any C++20 compiler:
//   g++ -std=c++20 -I src tests/PortableDiagnostics.test.cpp -o test && ./test

#include "diagnostics/FrameProfiler.h"
#include "diagnostics/FrameStats.h"
#include "diagnostics/FPSCounter.h"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <limits>
#include <vector>

using namespace bedrock_renderer::diagnostics;

namespace {

bool nearlyEqual(double a, double b, double eps = 1e-9) {
    return std::fabs(a - b) < eps;
}

void testMeanFps() {
    FrameStats stats;
    // 100 frames of exactly 10 ms -> 100 fps, 10 ms mean.
    for (int i = 0; i < 100; ++i) stats.submit(10.0);
    assert(stats.frameCount() == 100);
    assert(nearlyEqual(stats.meanFrameMs(), 10.0));
    assert(nearlyEqual(stats.meanFps(), 100.0));
    assert(nearlyEqual(stats.maxFrameMs(), 10.0));
    std::puts("testMeanFps ok");
}

void testIgnoresInvalidInput() {
    FrameStats stats;
    stats.submit(0.0);
    stats.submit(-5.0);
    stats.submit(std::nan(""));
    stats.submit(std::numeric_limits<double>::infinity());
    assert(stats.frameCount() == 0);
    stats.submit(16.0);
    assert(stats.frameCount() == 1);
    std::puts("testIgnoresInvalidInput ok");
}

void testPercentile() {
    FrameStats stats;
    for (int ms = 1; ms <= 100; ++ms) stats.submit(static_cast<double>(ms)); // 1..100 ms
    assert(nearlyEqual(stats.percentileFrameMs(0.0), 1.0));
    assert(nearlyEqual(stats.percentileFrameMs(1.0), 100.0));
    assert(nearlyEqual(stats.percentileFrameMs(0.5), 50.5)); // interpolated
    // p99 over the window: near the top end.
    assert(stats.percentileFrameMs(0.99) > 98.0);
    std::puts("testPercentile ok");
}

void testOnePercentLow() {
    FrameStats stats;
    // 100 frames at 10 ms + 1 frame at 500 ms.
    for (int i = 0; i < 100; ++i) stats.submit(10.0);
    stats.submit(500.0);
    // Worst 1% of 101 samples = 2 samples (ceil(101 * 0.01) = 2):
    // sorted desc -> 500, then 10. avg = 255 -> fps ~3.92.
    double low = stats.onePercentLowFps();
    double expectedAvg = (500.0 + 10.0) / 2.0;
    assert(nearlyEqual(low, 1000.0 / expectedAvg));
    std::puts("testOnePercentLow ok");
}

void testSpikes() {
    FrameStats stats;
    for (int i = 0; i < 50; ++i) stats.submit(16.0);
    stats.submit(120.0);
    stats.submit(60.0);
    assert(stats.spikeCount(50.0) == 2);
    assert(stats.spikeCount(100.0) == 1);
    assert(stats.spikeCount(500.0) == 0);
    std::puts("testSpikes ok");
}

void testRollingWindow() {
    FrameStats stats(64);
    // Submit 1000 frames; window must keep exactly 64 samples.
    for (int i = 0; i < 1000; ++i) stats.submit(10.0);
    assert(stats.frameCount() == 1000);
    assert(stats.windowSamples() == 64);
    assert(nearlyEqual(stats.meanFrameMs(), 10.0));
    // Reset clears everything.
    stats.reset();
    assert(stats.frameCount() == 0 && stats.windowSamples() == 0);
    std::puts("testRollingWindow ok");
}

void testFpsCounter() {
    FPSCounter counter(60);
    for (int i = 0; i < 60; ++i) counter.onFrame(10.0);
    assert(nearlyEqual(counter.currentFps(), 100.0));
    assert(nearlyEqual(counter.currentFrameMs(), 10.0));
    assert(nearlyEqual(counter.peakFps(), 100.0));
    assert(counter.frameCount() == 60);
    // Faster frames raise the rolling FPS; peak stays at the best one.
    for (int i = 0; i < 60; ++i) counter.onFrame(5.0);
    assert(nearlyEqual(counter.currentFps(), 200.0));
    assert(nearlyEqual(counter.peakFps(), 200.0));
    // Smoothed FPS lies between the two regimes.
    double smoothed = counter.smoothedFps();
    assert(smoothed > 100.0 && smoothed < 200.0);
    counter.reset();
    assert(counter.frameCount() == 0 && counter.currentFps() == 0.0);
    std::puts("testFpsCounter ok");
}

void testFrameProfilerThreadSafe() {
    FrameProfiler profiler(128);
    profiler.setSpikeThreshold(50.0);
    for (int i = 0; i < 200; ++i) profiler.submitFrame(8.0);
    profiler.submitFrame(80.0); // one spike

    auto session = profiler.sessionSummary();
    assert(session.frames == 201);
    assert(nearlyEqual(session.maxFrameMs, 80.0));
    assert(session.meanFps > 0.0);

    auto window = profiler.snapshotWindow();
    assert(window.windowSamples() == 128);
    assert(window.spikeCount(50.0) == 1);

    assert(profiler.currentFps() > 0.0);
    profiler.reset();
    assert(profiler.sessionSummary().frames == 0);
    std::puts("testFrameProfilerThreadSafe ok");
}

} // namespace

int main() {
    testMeanFps();
    testIgnoresInvalidInput();
    testPercentile();
    testOnePercentLow();
    testSpikes();
    testRollingWindow();
    testFpsCounter();
    testFrameProfilerThreadSafe();
    std::puts("All portable diagnostics tests passed.");
    return 0;
}
