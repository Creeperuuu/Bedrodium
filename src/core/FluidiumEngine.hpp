#pragma once
// CPU-side orchestrator (the platform-independent half of the old FluidiumRenderer). Owns the job system, LOD cache,
// chunk->LOD generator, distant generation, prefetcher, sleep detector, adaptive quality and the power/memory monitors.
// Graphics work is delegated to an optional IGfxBackend (src/gfx).
#include <atomic>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <unordered_set>
#include "AdaptiveQualityManager.hpp"
#include "BitmaskOccupancyCache.hpp"
#include "CameraState.hpp"
#include "Config.hpp"
#include "DistantGeneration.hpp"
#include "JobSystem.hpp"
#include "LODChunkGenerator.hpp"
#include "MemoryPressureMonitor.hpp"
#include "PowerMonitor.hpp"
#include "PredictivePrefetcher.hpp"
#include "SleepDetector.hpp"
#include "WorldLODCache.hpp"
#include "gfx/IGfxBackend.hpp"

namespace fl {

struct EnginePlatform {
  PowerMonitor::Provider power;               // may be empty
  MemoryPressureMonitor::Provider memory;     // may be empty
  std::function<std::string()> locateWorld;   // directory of the world being played; empty string = unknown
};

class FluidiumEngine {
 public:
  FluidiumEngine();
  ~FluidiumEngine();
  bool init(const std::filesystem::path& dataDir, const FluidiumConfig& cfg, EnginePlatform platform);
  void shutdown();
  void setBackend(IGfxBackend* backend) { mBackend = backend ? backend : &mNull; }
  void applyConfig(const FluidiumConfig& cfg);               // any thread; takes effect on the next frame

  void onChunkLoaded(const ChunkSnapshot& snap);             // any thread (game worker threads)
  void onFrame(const CameraState& cam, double nowMs);        // game/render thread, once per frame
  void setRenderTimings(double renderThreadMs, double waitMs, double gpuMs) { mRtMs = renderThreadMs; mWaitMs = waitMs; mGpuMs = gpuMs; }   // from RenderDragon's frame builder
  void worldClosed();                                        // leaving a world: next frame re-locates the cache

  bool isRealLoaded(int cx, int cz) const;
  QualityState& quality() { return mQuality; }
  WorldLODCache& cache() { return mCache; }
  uint64_t generatedColumns() const { return mGenerator.generated(); }
  uint64_t frame() const { return mFrame; }
  bool running() const { return mRunning; }
  std::string statusLine();

 private:
  void applyPendingConfig();
  void openWorldIfNeeded();

  mutable std::mutex mCfgMutex; FluidiumConfig mPending, mCfg; std::atomic<bool> mCfgDirty{false};
  std::filesystem::path mDataDir; EnginePlatform mPlatform;
  QualityState mQuality; JobSystem mJobs; WorldLODCache mCache; LODChunkGenerator mGenerator; DistantGeneration mDistant;
  AdaptiveQualityManager mAdaptive; PowerMonitor mPower; MemoryPressureMonitor mMemory;
  SleepDetector mSleep; PredictivePrefetcher mPrefetch; BitmaskOccupancyCache mBitmask;
  NullBackend mNull; IGfxBackend* mBackend = &mNull;

  mutable std::mutex mChunkMutex; std::unordered_set<uint64_t> mRealChunks;
  PowerDecision mPowerDecision; double mRtMs = 0, mWaitMs = 0, mGpuMs = 0;
  bool mRunning = false, mWorldOpen = false; uint64_t mFrame = 0, mLastWorldTry = 0; double mLastMs = 0; Vec3 mLastCamPos;
};

}  // namespace fl
