# BedrockRenderer

Native LeviLamina FPS optimization and rendering project for **Minecraft Bedrock
1.26.60.05** (Windows x64, LeviLamina **client** mod, C++20, XMake).

**v0.1 – Foundation.** This build measures. It does not modify rendering yet:
no game-internal hooks, no custom renderer, no rendering behavior change. It
gives us the objective baseline (FPS, frame times, 1% low, spikes, backend
identification) that every future optimization will be benchmarked against.

## What v0.1 does

| Area | Behavior |
| --- | --- |
| Frame measurement | Observes DXGI `Present` / `Present1` calls and records the interval between consecutive presentations. The original function is always called; nothing about rendering changes. |
| Graphics API detection | Scans loaded modules (D3D11, D3D12, OpenGL, Vulkan, ANGLE) and identifies the backend actually used by the game's swap chain (D3D11 / D3D12). |
| GPU identification | Enumerates DXGI adapters: name, VRAM, vendor/device IDs. |
| Commands | `.br info`, `.br fps`, `.br profiler`, `.br reload`, `.br debug`. |
| Config | JSON at `<configDir>/BedrockRenderer.json`, hot-reloadable. |

## Architecture

```
Minecraft Bedrock 1.26.60.05      (untouched in v0.1)
        │
BedrockRenderer Bridge            LeviLamina mod entry, commands, config
        │
Optimization Engine               (Phase 2+: culling, LOD, batching)
        │
Original RenderDragon             preserved; replacement research in Phases 5–7
```

Repository layout follows the official LeviLamina mod template conventions
(`src/mod`, `xmake.lua`, `manifest.json` filled by `@levibuildscript/modpacker`):

```
src/
├── mod/          BedrockRenderer.cpp (entry), Commands.cpp, Config.cpp
├── core/         Logger.cpp, Renderer.cpp (Runtime singleton)
├── minecraft/    (Phase 2: BedrockBridge, EntityAccess, ChunkAccess, CameraAccess)
├── optimization/ (Phase 2+: culling / LOD implementations)
├── rhi/          (Phase 8: RHI abstraction)
├── diagnostics/  FrameStats.h, FPSCounter, FrameProfiler, GraphicsInfo, SwapChainSpy
└── ui/           DebugOverlay
tests/            portable unit tests (build on any OS, no game dependencies)
```

## Building

Requirements: Windows x64, XMake, MSVC or clang-cl (the template pins
clang-cl), LeviLamina client installed in Minecraft 1.26.60.05.

```powershell
xmake f -y -p windows -a x64 -m release --target_type=client
xmake
```

- `--target_type=client` is **required** — this is a client mod.
- Debug build for RE work: add `-m debug`.
- The LeviLamina package version is pinned in `xmake.lua`
  (`add_requires("levilamina 1.8.0", ...)`). If your installed LeviLamina
  client targets 1.26.60.05 with a different version, change that line to
  match — the mod must build against the exact LL version you run.
- Output: `bin/BedrockRenderer/` containing the DLL and `manifest.json`.

A GitHub Actions workflow (`.github/workflows/build.yml`) runs the portable
diagnostics tests on every push and builds the Windows mod artifact on demand
(workflow dispatch).

## Installing

Copy the packed folder `bin/BedrockRenderer/` into the LeviLamina client mods
directory (the same `mods/` folder used by the LeviLamina client loader), so
the layout is:

```
mods/BedrockRenderer/BedrockRenderer.dll
mods/BedrockRenderer/manifest.json
```

Launch the game. On first run the mod writes its default config to
`<configDir>/BedrockRenderer.json`.

## Commands

| Command | Function |
| --- | --- |
| `.br info` | Mod version, hook status, present-call count, loaded graphics APIs, primary GPU, detected backend |
| `.br fps` | Current / smoothed / peak FPS, mean frame time |
| `.br profiler` | Mean, p50/p95/p99, 1% low, worst frame, spike count, session totals |
| `.br reload` | Reload configuration from disk |
| `.br debug` | Toggle the debug overlay (v0.1: chat mode; on-screen overlay needs the Phase 2 render hook) |

## Configuration

See [resources/BedrockRenderer.config.example.json](resources/BedrockRenderer.config.example.json).

| Key | Default | Meaning |
| --- | --- | --- |
| `diagnostics.enable_present_hook` | `true` | Install the DXGI Present measurement hook. `false` = the mod installs nothing graphics-related. |
| `diagnostics.collect_graphics_info` | `true` | Enumerate adapters and loaded API modules at startup. |
| `diagnostics.spike_threshold_ms` | `50.0` | Frames longer than this count as hitches. |
| `diagnostics.frame_window_size` | `600` | Rolling window for percentiles / 1% low. |
| `overlay.enabled` | `false` | Debug overlay state. |
| `logging.log_frame_stats` | `false` | Periodic stats logging for unattended benchmark runs. |

Every feature is independently toggleable (development rule #2). Disabling
`enable_present_hook` removes all graphics-API interaction.

## Metrics definitions

- **Current FPS** — mean of the last 120 present intervals.
- **Smoothed FPS** — exponential moving average (α = 0.1).
- **1% low** — average of the worst 1% of window frame times, inverted to FPS.
- **Spikes** — frames ≥ `spike_threshold_ms` within the window.
- Present calls with the `DXGI_PRESENT_TEST` flag are not counted (they are
  probes, not frames). Intervals above 5 s are treated as stalls (alt-tab,
  loading screens) and discarded.

## Performance testing methodology (from the plan)

Every future optimization is validated with four configurations — vanilla,
mod installed but optimizations off, each optimization alone, all stable
optimizations together — across the seven planned scenarios (empty world,
dense forest, village with many block entities, large mob gathering,
particle-heavy environment, high render distance, multiplayer). Low-end
hardware, explicitly including **AMD Radeon Vega 8**, is a first-class test
target. v0.1 is the baseline-gathering tool for this program; the same
profiler surfaces (`FrameStats`, `FrameProfiler`) will feed the automated
A/B reporting in Phase 2.

## Known limitations (v0.1)

- Frame times are measured at the DXGI presentation layer: this captures the
  real presented frame cadence, but per-pass CPU/GPU breakdown (draw calls,
  GPU time) needs the Phase 2+ render instrumentation and DXGI query
  extensions.
- The overlay is text-only until a render hook exists.
- The mod was written against the LeviLamina 1.8.x public API and the
  template conventions; if your installed LeviLamina differs, adjust the
  pinned version (and any changed APIs) accordingly. The portable core
  (`FrameStats`, `FPSCounter`, `FrameProfiler`) is covered by unit tests
  (`tests/PortableDiagnostics.test.cpp`) and builds on any platform:

  ```
  g++ -std=c++20 -I src tests/PortableDiagnostics.test.cpp -o test && ./test
  ```

## Roadmap

| Phase | Scope | Status |
| --- | --- | --- |
| 1. Foundation and diagnostics | This build | **v0.1** |
| 2. Basic rendering optimizations | Entity/particle/block-entity culling, per-feature toggles | next |
| 3. Advanced visibility | Occlusion, section visibility, caching | planned |
| 4. Entity and geometry | LOD, animation throttling, batching | planned |
| 5. Custom rendering core | Render graph, managers, queues (test scenes only) | planned |
| 6. Partial RenderDragon replacement | Subsystem-by-subsystem, fallback to vanilla | planned |
| 7. Full replacement research | Experimental | experimental |
| 8. Graphics API abstraction (RHI) | D3D existing → D3D12 → Vulkan → OpenGL (optional) | experimental |

See [docs/RE-NOTES.md](docs/RE-NOTES.md) for the reverse-engineering approach,
current findings, and the Phase 2 research agenda.

## Development rules

1. Never modify game simulation just to improve rendering FPS.
2. Every optimization must be independently toggleable.
3. Every rendering hook must have a safe fallback.
4. Avoid hardcoded function addresses when symbols or signature-based
   discovery are available.
5. Never assume internal Bedrock structures remain unchanged between versions.
6. Benchmark before and after every optimization.
7. Preserve vanilla rendering whenever a custom replacement isn't ready.
8. Don't introduce alternative graphics APIs until the existing backend is
   working.
