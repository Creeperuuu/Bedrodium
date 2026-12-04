# RE-NOTES — Reverse-engineering notes

Working notes for BedrockRenderer. Per development rules #4/#5, nothing here
is a hardcoded address; everything is derived at runtime or from public
interface layouts. These notes record what v0.1 relies on and what Phase 2
still needs to verify against **1.26.60.05** specifically.

## 1. What v0.1 actually touches (and what it does not)

v0.1 has **zero game-internal hooks**. The only graphics-related code path is
the DXGI presentation layer, which is public API territory:

- `CreateDXGIFactory1`, `D3D11CreateDevice` — public exports, used to build a
  temporary throwaway device + swap chain of our own.
- `IDXGISwapChain::Present` / `IDXGISwapChain1::Present1` — hooked by vtable
  pointer swap (see §2). The game's own COM objects are never modified except
  for the two vtable function pointers that all swap chains share.

The mod never touches entity simulation, ticking, networking, or any game
class. That boundary is deliberate and is the acceptance criterion for
Phase 1.

## 2. The shared-vtable technique (why it works)

1. COM interface vtables for `IDXGISwapChain1` are static, read-only data
   inside `dxgi.dll`. Every instance of the interface in the process uses the
   same vtable pointer. This is guaranteed by how COM/MSVC lays out interface
   implementations — the game cannot get a different vtable for the same
   interface unless a driver ships an intermediate layer (see §6, risk R6).
2. We create a 1x1 hidden-window swap chain of our own via
   `IDXGIFactory2::CreateSwapChainForHwnd` on the device we created with
   `D3D11CreateDevice` (hardware; WARP fallback).
3. From our instance we read `*(void***)swapChain` — the shared vtable.
4. Slot indices follow the interface declaration order in `dxgi.h`:

   | Index | Method |
   | --- | --- |
   | 0–2 | `IUnknown`: QueryInterface, AddRef, Release |
   | 3–6 | `IDXGIObject`: SetPrivateData, SetPrivateDataInterface, GetPrivateData, GetParent |
   | 7 | `IDXGIDeviceSubObject::GetDevice` |
   | **8** | **`Present`** |
   | 9–18 | GetBuffer … CheckInterfaceSupport |
   | **19** | **`Present1`** (added by `IDXGISwapChain1`) |

   Bedrock's RenderDragon uses flip-model presentation, which goes through
   `Present1`; hooking slot 8 alone would miss it, so both slots are patched.
5. Each slot is patched with a `VirtualProtect` round-trip
   (`PAGE_EXECUTE_READWRITE` during the write, original protection restored).
6. On disable, both original pointers are restored before anything else
   happens (safe fallback, rule #3).

This technique is the same one used by established overlays/FPS meters, and
it needs no MinHook/inline patching and no game symbols.

## 3. Why this approach and not a game-function hook for v0.1

- The plan's Phase 1 acceptance criteria forbid rendering modifications and
  crashes; a present-layer observation hook is the smallest possible surface.
- Any RenderDragon-internal hook requires symbols or signatures for
  **1.26.60.05** specifically. Bedrock ships almost no exports for internals;
  signatures would have to be generated and validated per build (rule #4/#5).
  That work is scheduled for Phase 2, where it is actually needed.
- Present-layer measurement already yields the plan's Phase 1 metrics:
  average FPS, 1% low, frame-time spikes, and a true frame cadence. Draw
  calls and GPU time need deeper instrumentation (§5).

## 4. Frame-time semantics

- Frame interval = time between consecutive successful presents. When the
  game presents with `SyncInterval = 1` (vsync), this measures the presented
  cadence at the monitor refresh rate — the same thing users perceive.
- `DXGI_PRESENT_TEST` presents are skipped (probe calls, not frames).
- Intervals > 5 s are treated as stalls and discarded so alt-tab/loading
  screens don't pollute percentiles.
- Backend detection: once per distinct swap chain pointer we call
  `IDXGISwapChain::GetDevice` with the `ID3D12Device` IID, then
  `ID3D11Device`. This identifies RenderDragon's active backend without
  touching game code.

## 5. Phase 2 research agenda (what actually needs RE)

Phase 2 introduces the first rendering-adjacent hooks. Order of work:

1. **Symbol layer.** Build a discovery module that resolves functions by
   exported symbols when available and by signatures otherwise, caching
   results per Bedrock version string (rule #4). Deliverables: a
   version-fingerprint (from `minecraftpe`/binary metadata) checked against a
   per-version signature table.
2. **Targets to investigate on 1.26.60.05**, in the order Phase 2 needs them:
   - per-frame render entry (the client tick → frame boundary) for precise
     CPU frame-time attribution;
   - the entity render-list construction pass, for frustum/render-distance
     culling of *render items only* — simulation, collision and networking
     must keep running regardless (rule #1);
   - the block-entity renderer list, same constraint;
   - the particle spawn→render queue boundary.
3. **Verification per hook**: before/after A/B with `.br profiler` snapshots
   on all seven test scenarios (rule #6), plus a functional checklist
   (entity counts in F3-style debug, animations, shadows) to prove nothing
   is culled that should be visible.
4. **Fallback contract**: every Phase 2 hook is gated by a per-feature config
   toggle and a runtime self-check; on failure it disables itself for the
   session and logs (rule #3).

## 6. Known risks / open items

- **R1 – factory/swap chain creation order.** If RenderDragon creates its
  device before the mod loads, that is fine for v0.1 (we hook the shared
  vtable, not the creation call). Verified reasoning; still worth a manual
  test on real hardware.
- **R2 – multiple swap chains.** Menus, in-game, and screenshots may use
  distinct swap chains. All share the vtable, so all are measured; the frame
  interval treats a swap chain switch as a (discarded) stall via the 5 s
  guard only if it is slow. Quick menu round-trips may add short intervals.
- **R3 – vsync masking.** With vsync on, optimizations that raise *render*
  FPS won't change presented FPS. Benchmark runs should toggle vsync per
  scenario and also watch `presentCalls` and dropped-presentation behavior
  (`IDXGISwapChain::GetFrameStatistics` — candidate for `.br profiler` in
  v0.2).
- **R4 – LeviLamina version drift.** The LL API surface (config, commands,
  logger) is pinned in `xmake.lua`; re-check on any LL update.
- **R5 – non-D3D backends.** If the device is neither D3D11 nor D3D12 (e.g.
  ANGLE/GLES on some builds), backend detection reports "other" and
  measurement still works (the vtable hook is DXGI-level).
- **R6 – driver-level interface wrappers.** Rare GPU driver overlays
  (Radeon companion overlays, etc.) can wrap swap chains and change instance
  vtables. Mitigation: if the game's presents don't arrive within the first
  seconds of gameplay, `.br info` will show hook active but 0 presents —
  document and investigate per-GPU (Vega 8 testing matters here).

## 7. Facts used for the build (verified during development)

- LeviLamina mod template: `xmake.lua` with `target_type` option
  (`client`), `@levibuildscript/linkrule` + `@levibuildscript/modpacker`,
  clang-cl flags; `manifest.json` with `${modName}`-style placeholders filled
  at build time; build via `xmake f -y -p windows -a x64 -m release`.
- Client commands: `CommandRegistrar::getInstance(true)` registers
  client-side commands; overloads via `command.text(...).execute(...)`.
- Config: `ll::config::loadConfig/saveConfig` with reflection-serialized
  structs and an `int version` field.
- Minecraft Bedrock 1.26.60 is a real release line (current-era versioning).

Sources: LiteLDev/levilamina-mod-template (`xmake.lua`, `manifest.json`),
levimc.org command guide and first-mod tutorial.
