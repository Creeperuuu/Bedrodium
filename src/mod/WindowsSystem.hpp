#pragma once
#include <string>
#include "core/MemoryPressureMonitor.hpp"
#include "core/PowerMonitor.hpp"

namespace fl::win {

PowerState queryPower();                 // GetSystemPowerStatus: AC line, battery %, Battery Saver
MemoryStatus queryMemory();              // GlobalMemoryStatusEx
std::string locateLatestWorld();         // newest world under the GDK / UWP minecraftWorlds folders

}  // namespace fl::win
