#pragma once
// OPTIONAL (config.memoryPressure.enabled, default on). Windows replacement for the Android onTrimMemory handler: when
// free physical RAM gets low it halves the LOD GPU pool, evicts more aggressively and turns Distant Generation off.
// The platform layer injects the Provider (GlobalMemoryStatusEx); the hysteresis logic here is portable.
#include <atomic>
#include <functional>
#include <thread>
#include "Common.hpp"
#include "Config.hpp"

namespace fl {

struct MemoryStatus { uint64_t availMB = 0, totalMB = 0; bool valid = false; };

class MemoryPressureMonitor {
 public:
  using Provider = std::function<MemoryStatus()>;
  explicit MemoryPressureMonitor(QualityState& q) : mQ(q) {}
  ~MemoryPressureMonitor() { stop(); }
  void configure(const MemoryPressureConfig& c, int baseVramMB);
  void start(Provider provider);
  void stop();
  void evaluate(const MemoryStatus& s);     // one step of the state machine (called every second by the thread; also for tests)
  bool active() const { return mPressured; }
  std::function<void(bool pressured)> onChange;
 private:
  void apply(bool pressured);
  QualityState& mQ; MemoryPressureConfig mCfg; int mBaseMB = 512; std::atomic<bool> mPressured{false}, mRun{false};
  Provider mProvider; std::thread mThread; int mCalmTicks = 0;
};

}  // namespace fl
