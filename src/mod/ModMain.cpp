// Fluidium for LeviLamina Client (Windows x64). Feeds the portable CPU engine (src/core) with the camera and loaded
// chunks. Nothing is drawn yet: the Direct3D backend (src/gfx) is not implemented, see README.md.
#include <ll/api/memory/Hook.h>
#include <ll/api/mod/RegisterHelper.h>
#include <ll/api/service/TargetedBedrock.h>
#include <mc/client/game/ClientInstance.h>
#include <mc/client/game/MinecraftGame.h>
#include <mc/common/Globals.h>
#include <mc/deps/minecraft_renderer/framebuilder/FrameBuilder.h>
#include <mc/deps/renderer/Camera.h>
#include <mc/world/level/chunk/ChunkState.h>
#include <mc/world/level/chunk/LevelChunk.h>
#include <mc/world/level/dimension/Dimension.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <mutex>

#include "core/ConfigIO.hpp"
#include "core/ConfigNormalize.hpp"
#include "core/FluidiumEngine.hpp"
#include "gfx/DxgiHooks.hpp"
#include "gfx/DxgiProbeBackend.hpp"
#include "mod/WindowsSystem.hpp"

namespace fl {
namespace detail {

class Mod;
Mod* gMod = nullptr;
ll::mod::NativeMod* gSelf = nullptr;

void logSinkFn(LogLevel lv, char const* m) {
    if (!gSelf) return;
    auto& log = gSelf->getLogger();
    switch (lv) {
    case LogLevel::Debug: log.debug("{}", m); break;
    case LogLevel::Info:  log.info("{}", m); break;
    case LogLevel::Warn:  log.warn("{}", m); break;
    default:              log.error("{}", m); break;
    }
}

class Mod {
public:
    bool load();
    bool enable();
    bool disable();

    void afterUpdate();
    void onChunkLoaded(LevelChunk& chunk);

private:
    bool readConfig(bool writeBack);
    FluidiumConfig snapshot() { std::lock_guard l(mMutex); return mConfig; }

    std::shared_ptr<ll::mod::NativeMod> mSelf;
    std::filesystem::path               mConfigPath;
    std::filesystem::file_time_type     mConfigTime{};
    std::mutex                          mMutex;
    FluidiumConfig                      mConfig;
    FluidiumEngine                      mEngine;
    gfx::DxgiProbeBackend               mProbe;
    bool                                mDxgiHooked = false;
    std::atomic<bool>                   mActive{false};
    std::atomic<int>                    mLoggedChunks{0};
    uint64_t                            mTick = 0;
};

Mod mod;

LL_TYPE_INSTANCE_HOOK(FrameHook, ll::memory::HookPriority::Normal, MinecraftGame, &MinecraftGame::$update, void) {
    origin();
    try { if (gMod) gMod->afterUpdate(); } catch (std::exception const& e) { if (gSelf) gSelf->getLogger().error("frame update failed: {}", e.what()); }
}

LL_TYPE_INSTANCE_HOOK(ChunkStateHook, ll::memory::HookPriority::Normal, LevelChunk, &LevelChunk::changeState, void,
                      ChunkState from, ChunkState to) {
    origin(from, to);
    if (to == ChunkState::Loaded && gMod) {
        try { gMod->onChunkLoaded(*this); } catch (...) {}
    }
}

bool Mod::readConfig(bool writeBack) {
    try {
        std::error_code ec;
        FluidiumConfig  cfg;
        bool            exists = std::filesystem::exists(mConfigPath, ec);
        if (exists) {
            std::ifstream in(mConfigPath, std::ios::binary);
            cfg = nlohmann::json::parse(in).get<FluidiumConfig>();   // missing keys keep their defaults
            mConfigTime = std::filesystem::last_write_time(mConfigPath, ec);
        }
        normalize(cfg);
        if (writeBack && !exists) {
            std::filesystem::create_directories(mConfigPath.parent_path(), ec);
            std::ofstream out(mConfigPath, std::ios::binary | std::ios::trunc);
            out << nlohmann::json(cfg).dump(4) << '\n';
            out.close();
            mConfigTime = std::filesystem::last_write_time(mConfigPath, ec);
        }
        { std::lock_guard l(mMutex); mConfig = cfg; }
        return true;
    } catch (std::exception const& e) {
        mSelf->getLogger().warn("config.json not applied: {}", e.what());
        return false;
    }
}

bool Mod::load() {
    mSelf = ll::mod::NativeMod::current();
    if (!mSelf) return false;
    gSelf = mSelf.get();
    logSink() = &logSinkFn;
    mConfigPath = mSelf->getConfigDir() / "config.json";
    readConfig(true);
    return true;
}

bool Mod::enable() {
    gMod = this;
    auto cfg = snapshot();
    EnginePlatform pf;
    pf.power       = [] { return win::queryPower(); };
    pf.memory      = [] { return win::queryMemory(); };
    pf.locateWorld = [] { return win::locateLatestWorld(); };
    mEngine.init(mSelf->getDataDir(), cfg, std::move(pf));

    if (FrameHook::hook() != 0) { mSelf->getLogger().error("could not hook MinecraftGame::update"); return false; }
    if (cfg.gameBridge.useChunkHook && ChunkStateHook::hook() != 0)
        mSelf->getLogger().warn("could not hook LevelChunk::changeState; LOD data will come from Distant Generation only");
    if (cfg.gfx.hookDxgi) {
        std::string err;
        mDxgiHooked = gfx::DxgiHooks::install({}, &err);
        if (mDxgiHooked) mEngine.setBackend(&mProbe);
        else mSelf->getLogger().warn("DXGI hooks not installed: {}", err);
    }
    mActive = true;
    mSelf->getLogger().info("Fluidium enabled (CPU pipeline + renderer probe; no GPU terrain renderer yet)");
    return true;
}

bool Mod::disable() {
    mActive = false;
    ChunkStateHook::unhook();
    FrameHook::unhook();
    gMod = nullptr;
    mEngine.shutdown();                                                     // stops the backend before the DXGI hooks go away
    mEngine.setBackend(nullptr);
    if (mDxgiHooked) { gfx::DxgiHooks::uninstall(); mDxgiHooked = false; }  // drains running Present detours, then unhooks
    return true;
}

void Mod::afterUpdate() {
    if (!mActive) return;
    ++mTick;
    if (mTick % 30 == 0) {   // hot reload (Mod Menu edits config.json in place)
        std::error_code ec;
        auto t = std::filesystem::last_write_time(mConfigPath, ec);
        if (!ec && t != mConfigTime && readConfig(false)) mEngine.applyConfig(snapshot());
    }
    auto client = ll::service::getClientInstance();
    CameraState s;
    if (client) {
        auto& cam = client->getCamera();
        s.pos     = {cam.mPosition->x, cam.mPosition->y, cam.mPosition->z};
        s.right   = {cam.mRight->x, cam.mRight->y, cam.mRight->z};
        s.up      = {cam.mUp->x, cam.mUp->y, cam.mUp->z};
        s.forward = {cam.mForward->x, cam.mForward->y, cam.mForward->z};
        s.aspect  = cam.mAspectRatio; s.zNear = cam.mZNear; s.zFar = cam.mZFar; s.fovY = cam.mFov;
        // The projection diagonal is storage-order independent and in the unit the renderer really uses, so it wins over mFov.
        auto const& p = cam.projectionMatrixStack->top()._m.get();   // glm::mat4: p[col][row]
        s.setFromProjectionDiagonal(p[0][0], p[1][1]);
        s.valid = s.finite();
    }
    // RenderDragon's own timings for the last completed frame (read-only; same queries Strontium uses).
    if (auto* fb = renderDragonFrameBuilder()) {
        auto const t = fb->getLastFrameTimings();
        double rt = t.renderThreadDurationInSeconds * 1000.0, wait = t.waitUntilCompletedDurationInSeconds * 1000.0;
        if (std::isfinite(rt) && std::isfinite(wait) && rt >= 0 && wait >= 0 && rt < 10000 && wait < 10000)
            mEngine.setRenderTimings(rt, wait, fb->getAverageGPUTime());   // getAverageGPUTime() is already in ms
    }
    mEngine.onFrame(s, nowMs());
}

void Mod::onChunkLoaded(LevelChunk& chunk) {
    if (!mActive) return;
    if (int(chunk.mDimension.getDimensionId()) != 0) return;   // overworld only
    GameBridgeConfig gb; { std::lock_guard l(mMutex); gb = mConfig.gameBridge; }
    if (!gb.useChunkHook) return;

    ChunkSnapshot snap;
    snap.cx = chunk.mPosition->x; snap.cz = chunk.mPosition->z;
    auto const& hm = gb.useRenderHeightmap ? chunk.mRenderHeightmap.get() : chunk.mHeightmap.get();
    int hmin = 1 << 20, hmax = -1;
    for (int z = 0; z < 16; ++z)
        for (int x = 0; x < 16; ++x) {
            int v = hm[size_t(gb.heightmapXMajor ? x * 16 + z : z * 16 + x)].mVal;   // blocks above the world floor
            v = std::clamp(v, 0, 65535);
            snap.height[z * 16 + x] = uint16_t(v);
            snap.color[z * 16 + x]  = packRGB565(96, 140, 70);                       // no biome colour source yet: neutral grass
            hmin = std::min(hmin, v); hmax = std::max(hmax, v);
        }
    if (gb.logFirstChunks && mLoggedChunks.fetch_add(1) < 5) {
        auto const& other = gb.useRenderHeightmap ? chunk.mHeightmap.get() : chunk.mRenderHeightmap.get();
        int omin = 1 << 20, omax = -1;
        for (auto const& h : other) { omin = std::min<int>(omin, h.mVal); omax = std::max<int>(omax, h.mVal); }
        mSelf->getLogger().info("chunk ({},{}) loaded: used heightmap {}..{}, the other one {}..{} (if the used one is all 0, set gameBridge.useRenderHeightmap)",
                                snap.cx, snap.cz, hmin, hmax, omin, omax);
    }
    mEngine.onChunkLoaded(snap);
}

}  // namespace detail
}  // namespace fl

LL_REGISTER_MOD(fl::detail::Mod, fl::detail::mod)
