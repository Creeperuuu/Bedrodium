#pragma once
// Power awareness for laptops: Windows Battery Saver, battery level and AC state (GetSystemPowerStatus, queried by the
// platform layer in src/mod/WindowsSystem.cpp and injected as a Provider so this file stays portable and unit-testable).
// Windows has no per-process thermal status API, so thermalStatus stays 0 unless a provider supplies one.
#include <atomic>
#include <functional>
#include <thread>
#include "Common.hpp"
#include "Config.hpp"

namespace fl {

struct PowerState { bool powerSave = false; int thermalStatus = 0; int batteryPercent = 100; bool charging = false; bool valid = false; };
struct PowerDecision { float qualityCap = 1.f; bool allowDistantGen = true; bool pauseBackgroundJobs = false; int lodLevelLimit = 3; };

class PowerMonitor {
 public:
  using Provider = std::function<PowerState()>;
  explicit PowerMonitor(QualityState& q) : mQ(q) {}
  ~PowerMonitor() { stop(); }
  void configure(const PowerConfig& c) { mCfg = c; }
  void start(Provider provider);          // polls every 2 s
  void stop();
  PowerState state() const { return mState; }
  PowerDecision decision() const { return mDecision; }
  static PowerDecision evaluate(const PowerState& s, const PowerConfig& c);
  void pollOnce();
  std::function<void(const PowerDecision&)> onChange;
 private:
  QualityState& mQ; PowerConfig mCfg; Provider mProvider;
  std::atomic<bool> mRun{false}; std::thread mThread; PowerState mState; PowerDecision mDecision;
};

}  // namespace fl
