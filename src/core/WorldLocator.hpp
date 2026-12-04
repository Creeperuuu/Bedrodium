#pragma once
// Finds the Bedrock world folder to attach the LOD cache to: the most recently played world under the given roots
// (each root is a ".../minecraftWorlds" directory). Recency = newest of level.dat and db/CURRENT.
#include <filesystem>
#include <string>
#include <vector>

namespace fl {

inline std::string findLatestWorld(const std::vector<std::string>& roots) {
  namespace fs = std::filesystem;
  std::string best; fs::file_time_type bestT{};
  for (auto& r : roots) {
    std::error_code ec; if (!fs::is_directory(r, ec)) continue;
    for (auto& d : fs::directory_iterator(r, ec)) {
      fs::path lv = d.path() / "level.dat"; if (!fs::exists(lv, ec)) continue;
      auto t = fs::last_write_time(lv, ec); auto t2 = fs::last_write_time(d.path() / "db" / "CURRENT", ec);
      if (!ec && t2 > t) t = t2;
      if (best.empty() || t > bestT) { best = d.path().string(); bestT = t; }
    }
  }
  return best;
}

}  // namespace fl
