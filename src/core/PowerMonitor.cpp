#include "PowerMonitor.hpp"
#include <chrono>

namespace fl {

PowerDecision PowerMonitor::evaluate(const PowerState& s, const PowerConfig& c) {
  PowerDecision d; if (!s.valid) return d;
  if (c.thermalAware) {
    // 0 NONE, 1 LIGHT, 2 MODERATE, 3 SEVERE, 4 CRITICAL, 5 EMERGENCY, 6 SHUTDOWN (same scale as Android's thermal status)
    static const float caps[] = {1.f, 0.85f, 0.6f, 0.4f, 0.25f, 0.2f, 0.2f};
    d.qualityCap = std::min(d.qualityCap, caps[std::clamp(s.thermalStatus, 0, 6)]);
    if (s.thermalStatus >= 1) d.allowDistantGen = false;
    if (s.thermalStatus >= 3) { d.pauseBackgroundJobs = true; d.lodLevelLimit = 1; }
    else if (s.thermalStatus == 2) d.lodLevelLimit = 2;
  }
  if (c.respectPowerSave && s.powerSave) { d.qualityCap = std::min(d.qualityCap, 0.6f); d.allowDistantGen = false; }
  if (c.batteryAware && !s.charging && s.batteryPercent >= 0 && s.batteryPercent <= c.lowBatteryPercent) {
    d.qualityCap = std::min(d.qualityCap, s.batteryPercent <= c.lowBatteryPercent / 2 ? 0.45f : 0.7f); d.allowDistantGen = false;
  }
  return d;
}

void PowerMonitor::pollOnce() {
  PowerState s = mProvider ? mProvider() : PowerState{};
  PowerDecision d = evaluate(s, mCfg);
  bool changed = d.qualityCap != mDecision.qualityCap || d.allowDistantGen != mDecision.allowDistantGen ||
                 d.pauseBackgroundJobs != mDecision.pauseBackgroundJobs || d.lodLevelLimit != mDecision.lodLevelLimit;
  mState = s; mDecision = d;
  if (changed && onChange) onChange(d);
}

void PowerMonitor::start(Provider p) {
  stop(); mProvider = std::move(p); mRun = true;
  mThread = std::thread([this] {
    while (mRun) {
      pollOnce();
      for (int i = 0; i < 20 && mRun; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
  });
}
void PowerMonitor::stop() { mRun = false; if (mThread.joinable()) mThread.join(); }

}  // namespace fl
