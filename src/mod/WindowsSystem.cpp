#include "mod/WindowsSystem.hpp"

#include <windows.h>

#include <cstdlib>
#include <filesystem>
#include <vector>

#include "core/WorldLocator.hpp"

namespace fl::win {

PowerState queryPower() {
    PowerState s;
    SYSTEM_POWER_STATUS p{};
    if (!GetSystemPowerStatus(&p)) return s;
    s.valid = true;
    s.charging = p.ACLineStatus == 1;                                              // on AC counts as charging (desktops report AC)
    s.batteryPercent = p.BatteryLifePercent == 255 ? -1 : int(p.BatteryLifePercent);  // 255 = unknown / no battery
    s.powerSave = (p.SystemStatusFlag & 1) != 0;                                   // Battery Saver
    return s;
}

MemoryStatus queryMemory() {
    MemoryStatus m;
    MEMORYSTATUSEX x{};
    x.dwLength = sizeof(x);
    if (!GlobalMemoryStatusEx(&x)) return m;
    m.valid = true;
    m.availMB = x.ullAvailPhys >> 20;
    m.totalMB = x.ullTotalPhys >> 20;
    return m;
}

std::string locateLatestWorld() {
    namespace fs = std::filesystem;
    std::vector<std::string> roots;
    auto env = [](char const* n) -> std::string { char const* v = std::getenv(n); return v ? v : ""; };

    // GDK (Microsoft Store / Xbox app) Bedrock: %APPDATA%\Minecraft Bedrock\Users\<id>\games\com.mojang\minecraftWorlds
    if (auto appdata = env("APPDATA"); !appdata.empty()) {
        fs::path users = fs::path(appdata) / "Minecraft Bedrock" / "Users";
        std::error_code ec;
        if (fs::is_directory(users, ec))
            for (auto& u : fs::directory_iterator(users, ec))
                roots.push_back((u.path() / "games" / "com.mojang" / "minecraftWorlds").string());
    }
    // Legacy UWP package
    if (auto local = env("LOCALAPPDATA"); !local.empty())
        roots.push_back((fs::path(local) / "Packages" / "Microsoft.MinecraftUWP_8wekyb3d8bbwe" / "LocalState" / "games" / "com.mojang" / "minecraftWorlds").string());
    return fl::findLatestWorld(roots);
}

}  // namespace fl::win
