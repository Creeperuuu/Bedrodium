#include "FluidiumEngine.hpp"

namespace fl {

FluidiumEngine::FluidiumEngine()
    : mJobs(0, true), mGenerator(mJobs, mCache), mDistant(mJobs, mCache, mQuality), mAdaptive(mQuality), mPower(mQuality), mMemory(mQuality) {}
FluidiumEngine::~FluidiumEngine() { shutdown(); }

bool FluidiumEngine::init(const std::filesystem::path& dataDir, const FluidiumConfig& cfg, EnginePlatform platform) {
  if (mRunning) return true;
  mDataDir = dataDir; mPlatform = std::move(platform); mCfg = mPending = cfg;
  mQuality.vramPoolMB = cfg.lod.vramPoolMB;
  applyPendingConfig();
  mPower.onChange = [this](const PowerDecision& d) {
    mPowerDecision = d; mAdaptive.setExternalCap(d.qualityCap);
    mQuality.distantGenAllowed = d.allowDistantGen && !mMemory.active();
    mJobs.setLowPriorityPaused(d.pauseBackgroundJobs);
    FL_LOGI("power: cap={:.2f} distantGen={} pauseJobs={}", d.qualityCap, d.allowDistantGen, d.pauseBackgroundJobs);
  };
  mMemory.onChange = [this](bool) { mQuality.distantGenAllowed = mPowerDecision.allowDistantGen && !mMemory.active(); };
  if (mPlatform.power) mPower.start(mPlatform.power);
  if (mPlatform.memory) mMemory.start(mPlatform.memory);
  FL_LOGI("Fluidium core ready: {} job workers", mJobs.workerCount());
  mRunning = true; return true;
}

void FluidiumEngine::shutdown() {
  if (!mRunning) return;
  mRunning = false;
  mPower.stop(); mMemory.stop();
  mJobs.setPaused(false); mJobs.waitIdle();
  if (mBackend && mBackend->ready()) mBackend->shutdown();
  mCache.close(); mWorldOpen = false;
  { std::lock_guard<std::mutex> l(mChunkMutex); mRealChunks.clear(); }
}

void FluidiumEngine::applyConfig(const FluidiumConfig& cfg) { { std::lock_guard<std::mutex> l(mCfgMutex); mPending = cfg; } mCfgDirty = true; }

void FluidiumEngine::applyPendingConfig() {
  FluidiumConfig c; { std::lock_guard<std::mutex> l(mCfgMutex); c = mPending; } mCfgDirty = false; mCfg = c;
  mDistant.configure(c.distantGeneration); mAdaptive.configure(c.adaptive); mPower.configure(c.power); mSleep.configure(c.sleep);
  mPrefetch.configure(c.prefetch); mBitmask.configure(c.speculative); mMemory.configure(c.memoryPressure, c.lod.vramPoolMB);
  if (!mMemory.active()) mQuality.vramPoolMB = c.lod.vramPoolMB;
  mCache.setMemoryBudget(size_t(std::max(4, c.lod.cacheMemoryMB)) << 20);
  if (!c.memoryPressure.enabled) mQuality.aggressiveEviction = 0;
  mBackend->configure(c);
}

void FluidiumEngine::onChunkLoaded(const ChunkSnapshot& snap) {
  { std::lock_guard<std::mutex> l(mChunkMutex); mRealChunks.insert(chunkKey(snap.cx, snap.cz)); if (mRealChunks.size() > 20000) mRealChunks.clear(); }
  if (mRunning && mCfg.general.enabled && mCfg.lod.enabled && mCache.isOpen()) mGenerator.submit(snap);
  mBitmask.invalidateChunk(snap.cx, snap.cz);
}

void FluidiumEngine::worldClosed() { mCache.close(); mWorldOpen = false; mLastWorldTry = 0; std::lock_guard<std::mutex> l(mChunkMutex); mRealChunks.clear(); }

void FluidiumEngine::openWorldIfNeeded() {
  if (mWorldOpen || mFrame < mLastWorldTry + 300) return;
  mLastWorldTry = mFrame;
  std::string w = !mCfg.gameBridge.worldDirectory.empty() ? mCfg.gameBridge.worldDirectory : (mPlatform.locateWorld ? mPlatform.locateWorld() : std::string());
  if (w.empty()) { w = (mDataDir / "lod_cache" / "default").string(); FL_LOGW("no Bedrock world found; LOD cache stored in {}", w); }
  mCache.close(); mCache.open(w, size_t(std::max(4, mCfg.lod.cacheMemoryMB)) << 20, mCfg.lod.persistToDisk);
  mWorldOpen = true; FL_LOGI("LOD cache: {}", mCache.directory());
}

bool FluidiumEngine::isRealLoaded(int cx, int cz) const {
  float dx = float(cx) + 0.5f - mLastCamPos.x / 16.f, dz = float(cz) + 0.5f - mLastCamPos.z / 16.f;
  if (std::sqrt(dx * dx + dz * dz) <= float(mCfg.lod.vanillaDistanceChunks) - 0.5f) return true;   // inside the vanilla radius
  std::lock_guard<std::mutex> l(mChunkMutex); return mRealChunks.count(chunkKey(cx, cz)) != 0;
}

void FluidiumEngine::onFrame(const CameraState& cam, double nowMs) {
  if (!mRunning) return;
  ++mFrame; double dt = mLastMs > 0 ? nowMs - mLastMs : 16.6; mLastMs = nowMs;
  if (mCfgDirty) applyPendingConfig();
  if (!mCfg.general.enabled) return;
  mAdaptive.pushFrame(dt);
  openWorldIfNeeded();
  if (!cam.valid) return;
  bool sleeping = mSleep.update(cam.pos, cam.forward, false);
  mPrefetch.observe(cam.pos, std::max(1e-3, dt / 1000.0));
  mLastCamPos = cam.pos;
  // While the camera sleeps the ring is still topped up periodically (same cadence as the Android renderer: every 8th frame).
  if (mCfg.lod.enabled && mCache.isOpen() && (!sleeping || mFrame % 8 == 0) && mDistant.active()) {
    Vec3 pp = mPrefetch.predictedPosition(cam.pos);
    mDistant.update(floorDiv(int(std::floor(pp.x)), 16), floorDiv(int(std::floor(pp.z)), 16), mCfg.lod.vanillaDistanceChunks, 24);
  }
  // The device only exists after the first Present, so keep retrying (cheaply) until the backend reports ready.
  if (!mBackend->ready() && mBackend->name() != std::string("none") && mFrame % 120 == 1) mBackend->init(mCfg);
  if (mBackend->ready()) {
    FrameInputs in; in.camera = cam; in.frame = mFrame; in.width = cam.width; in.height = cam.height; in.reverseZ = mCfg.culling.reverseZ;
    mBackend->onFrame(in);
  }
  if (mCfg.general.debugOverlay && mFrame % 300 == 0) FL_LOGI("{}", statusLine());
}

std::string FluidiumEngine::statusLine() {
  auto cs = mCache.stats();
  return std::format("frame {} avg {:.1f}ms p95 {:.1f}ms q={:.2f} lodScale={:.2f} | cache cols {} ({} KB) generated {} | backend {} | RD render {:.2f}ms wait {:.2f}ms gpu {:.2f}ms | power cap {:.2f}",
                     mFrame, mAdaptive.averageMs(), mAdaptive.p95Ms(), mAdaptive.level(), mQuality.lodDistanceScale.load(), cs.columns,
                     cs.compressedBytes >> 10, mGenerator.generated(), mBackend->name(), mRtMs, mWaitMs, mGpuMs, mPowerDecision.qualityCap)
         + (mBackend->status().empty() ? std::string() : " | " + mBackend->status());
}

}  // namespace fl
