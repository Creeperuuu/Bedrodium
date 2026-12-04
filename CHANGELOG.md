# Changelog

All notable changes to BedrockRenderer are documented here.
Format follows Keep a Changelog; versioning is SemVer.

## [0.1.0] - Foundation

Initial release. Diagnostics only — no rendering behavior is modified.

### Added

- LeviLamina client mod entry (`load` / `enable` / `disable` / `unload`).
- JSON configuration with hot reload (`.br reload`).
- Client command `.br` with subcommands `info`, `fps`, `profiler`, `reload`, `debug`.
- Logger integration with the LeviLamina logging system.
- Graphics API detection by scanning loaded graphics modules
  (D3D11, D3D12, OpenGL, Vulkan, ANGLE).
- GPU identification via DXGI adapter enumeration
  (name, VRAM, vendor/device IDs).
- Frame-time measurement at the DXGI presentation layer
  (`SwapChainSpy`, toggled by `diagnostics.enable_present_hook`):
  - hooks `IDXGISwapChain::Present` / `Present1` through the shared
    DXGI interface vtable, discovered from a temporary 1x1 swap chain;
  - measures only (call-through, no rendering changes);
  - detects the active backend (D3D11 / D3D12) per swap chain;
  - fully restores the original vtable on disable (safe fallback).
- FPS statistics: current / smoothed / peak FPS, mean frame time,
  1% low, percentiles, spike counter, session totals.
- Frame-time profiler with thread-safe snapshots.
- Debug overlay state (text output via `.br debug`; on-screen rendering
  arrives with the Phase 2 render hook).
- Portable diagnostics core unit tests (`tests/`).
- GitHub Actions workflow (tests on push, Windows mod artifact on dispatch).

### Notes

- No game-internal hooks in this version. Per the plan, v0.1 does not
  touch RenderDragon; the presentation layer is observed, not modified.
