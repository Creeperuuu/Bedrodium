#include "MemoryPressureMonitor.hpp"
#include <chrono>

namespace fl {

void MemoryPressureMonitor::configure(const MemoryPressureConfig& c, int baseMB) {
  mCfg = c; mBaseMB = baseMB;
  if (!c.enabled && mPressured) apply(false);          // feature turned off: restore everything
}

void MemoryPressureMonitor::apply(bool pressured) {
  if (mPressured.exchange(pressured) == pressured) return;
  if (pressured) { mQ.vramPoolMB = std::max(64, mBaseMB / 2); mQ.aggressiveEviction = 1; mQ.distantGenAllowed = false; }
  else { mQ.vramPoolMB = mBaseMB; mQ.aggressiveEviction = 0; mQ.distantGenAllowed = true; }
  FL_LOGI("memory pressure {}: LOD pool {} MB", pressured ? "ON" : "OFF", mQ.vramPoolMB.load());
  if (onChange) onChange(pressured);
}

void MemoryPressureMonitor::evaluate(const MemoryStatus& s) {
  if (!mCfg.enabled || !s.valid || s.totalMB == 0) return;
  double frac = double(s.availMB) / double(s.totalMB);
  bool low  = s.availMB < 1024 || frac < 0.08;          // trigger
  bool calm = s.availMB > 2048 && frac > 0.12;          // hysteresis: must be clearly better to release
  if (low) { mCalmTicks = 0; apply(true); }
  else if (mPressured && calm && ++mCalmTicks > 15) apply(false);
  else if (!calm) mCalmTicks = 0;
}

void MemoryPressureMonitor::start(Provider p) {
  stop(); mProvider = std::move(p); mRun = true;
  mThread = std::thread([this] {
    while (mRun) {
      if (mProvider) evaluate(mProvider());
      for (int i = 0; i < 10 && mRun; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
  });
}
void MemoryPressureMonitor::stop() { mRun = false; if (mThread.joinable()) mThread.join(); }

}  // namespace fl
