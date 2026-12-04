# Fluidium for LeviLamina Client (Windows x64) — port in progress

Target: Minecraft Bedrock **1.26.60.5**, **LeviLamina Client 26.60.x**, Windows x64 (client-side only).
Ported from the Android/LeviLauncher mod `fluidium 1.0.1`.

## Status
| Part | State |
|---|---|
| Portable core (`src/core`): LOD cache + LZ4, chunk→LOD generation, distant generation, mesher, prefetch, sleep, adaptive quality, HZB/culling maths, entity visibility, meshlets, power/memory monitors, engine, config | **Done, host-tested** (330 checks, ASan/UBSan, Linux g++) |
| Windows code (`src/gfx/DxgiHooks.*`, `src/mod/WindowsSystem.*`, `JobSystem` Windows branch) | **Type-checked with MinGW-w64 against real D3D12/DXGI/Win32 headers; never run** |
| LeviLamina layer (`src/mod/ModMain.cpp`): entry point, `MinecraftGame::$update` + `LevelChunk::changeState` hooks, camera, RenderDragon timings, hot-reloaded config | Written against the 26.60.9 SDK headers. **NEVER COMPILED OR RUN** (needs the LL SDK + clang-cl) |
| Read-only D3D12 probe (`gfx.hookDxgi`): reports API, backbuffer, direct queue and depth-stencil targets, draws nothing | Written, **unrun** |
| Mod Menu (`modmenu.json`, ModMenuBE schema) | Written, untested |
| D3D12 LOD renderer | **Not implemented.** Nothing is drawn. |
| Android-only parts (GLES renderer, ASTC, sparse textures, early-Z predictor, JNI thermal, signature scanner, GL matrix sniffer) | Dropped; the GPU ones must be redone in D3D12 |

## What the other Windows mods taught us
Sources read: **Strontium** (sh-ayu, MIT) and **Latite Client** (GPL-3.0, *no code copied*; only public DXGI/D3D12 vtable slots, which are COM ABI facts).
* The game renders with **Direct3D 12**; other mods hook `IDXGISwapChain::Present` (slot 8), `ResizeBuffers` (13), `ResizeBuffers1` (39), `ID3D12CommandQueue::ExecuteCommandLists` (10) and `IDXGIFactory2::CreateSwapChainForHwnd` (15) by resolving vtables from a throw-away swapchain/queue. `DxgiHooks` does the same, plus `ID3D12Device::CreateDepthStencilView` (21) to discover the scene depth target.
* **RenderDragon's chunk drawing and mesh building are private.** Strontium found no safe hook for them; the main thread builds terrain render lists (`LevelBuilder::_prepareRenderChunkRenderList` → `LevelRendererCamera::queueChunk`) and a render thread submits them. So LOD terrain cannot be injected into the game's own chunk pipeline; it has to be drawn by our own D3D12 pass at `Present`.
* The SDK gives typed access to `mce::Camera`, `LevelRenderer::renderLevel`, `LevelChunk` and `renderDragonFrameBuilder()` (render-thread time, wait time, average GPU ms). We read the last one for the debug status line.
* Hook hygiene copied from Strontium's approach: count running detours, stop doing work on shutdown, wait for them to finish, unhook, wait again.
* Vanilla's main thread, not GPU, is usually the limiter (Strontium measured ~7-9 ms/frame without other mods), so an extra GPU pass for LOD should be cheap relative to the frame; the CPU side (this core) must stay cheap too.

## Build
```
xmake f -m release            # needs clang-cl (VS 2022 LLVM) and xmake >= 3.0
xmake                         # -> bin/Fluidium/Fluidium.dll (+ manifest.json, modmenu.json, icon.png)
xmake f --with_mod=n && xmake && xmake run fluidium_tests     # host unit tests only
```
Install: copy `bin/Fluidium/` to `<instance>/mods/Fluidium/`.

## Things to verify first on a real game (guesses)
1. Look at the log lines `chunk (x,z) loaded: used heightmap a..b, the other one c..d`. If the used range is all 0, set
   `gameBridge.useRenderHeightmap`. If `chunk loaded` never appears, `changeState(…, Loaded)` does not fire for client chunks.
2. `gameBridge.heightmapXMajor`: flip if LOD terrain is transposed inside a chunk.
3. Camera: FOV/aspect come from the projection matrix diagonal; position/basis from `mce::Camera`. Check `debugOverlay` output.
4. LOD colour is a neutral grass colour (no biome colour source yet).
5. Distant Generation uses its own Perlin terrain, not the world's real generator.
6. World folder auto-detection assumes `%APPDATA%\Minecraft Bedrock\Users\*\games\com.mojang\minecraftWorlds`; launchers that isolate instances may differ → set `gameBridge.worldDirectory`.

## Next: the GPU backend
1. Run the mod with `gfx.hookDxgi` and `general.debugOverlay` on and read the `probe:` line in the log. It answers: is it D3D12, backbuffer size/format, is the direct queue seen, and which depth-stencil targets exist (resize the window once so the game recreates them; the one matching the backbuffer is the scene depth).
2. Implement `IGfxBackend` for D3D12 on top of `DxgiHooks` (it already exposes the game's direct queue and per-Present / resize callbacks): own command allocator/list + fence on the game's queue, wait/copy of the scene depth, HZB compute, LOD vertex/index pool (use the `FreeList` logic from the Android `FluidiumLODRenderer`), culling compute writing `DrawElementsIndirectCmd` (same 20-byte layout as `D3D12_DRAW_INDEXED_ARGUMENTS`) for `ExecuteIndirect`, then draw LOD meshes. Release every swapchain-buffer reference in `onResizeBegin`.
3. Split the Android `FluidiumLODRenderer.cpp` (LOD selection / pool accounting vs GL calls) so the CPU half joins `src/core`.
Open questions only a real game can answer: RenderDragon's depth convention (`culling.reverseZ`), whether the depth resource can be read at `Present` time (it may be aliased or transitioned), and DXGI flip-model/HDR interactions with other Present hooks (MotionBlur, NeuroDragon, Arke).

## Credits / licenses
Fluidium core: original Fluidium author. Windows research: Strontium by sh-ayu (MIT) and Latite Client (GPL-3.0; studied only). LeviLamina: LGPL-3.0.
