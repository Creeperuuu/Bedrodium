#pragma once

#include <cstddef>

namespace bedrock_renderer::mod {

// Configuration schema (JSON, reflection-serialized by LeviLamina).
// Must stay an aggregate (no user-declared constructors): LeviLamina's
// reflection serializes aggregates. Missing fields on disk are filled with
// the default member initializers below.
struct Config {
    int version = 1;

    struct Diagnostics {
        // Measure frame times by observing DXGI Present calls.
        // This is observation only: the original Present is always called,
        // nothing about rendering is changed. Can be turned off entirely.
        bool enable_present_hook = true;

        // Enumerate DXGI adapters and loaded graphics modules at startup.
        bool collect_graphics_info = true;

        // A frame longer than this (ms) counts as a hitch/spike.
        double spike_threshold_ms = 50.0;

        // Rolling window (frames) used for percentiles and 1% low.
        std::size_t frame_window_size = 600;
    } diagnostics;

    struct Overlay {
        // v0.1: overlay text is produced for `.br debug`; on-screen drawing
        // requires the Phase 2 render hook and is intentionally not wired up.
        bool enabled = false;
        bool show_percentiles = true;
    } overlay;

    struct Logging {
        // Periodically log frame statistics while playing (file/console log,
        // not chat). Useful for unattended benchmark runs.
        bool log_frame_stats = false;
        int log_interval_seconds = 30;
    } logging;
};

} // namespace bedrock_renderer::mod
