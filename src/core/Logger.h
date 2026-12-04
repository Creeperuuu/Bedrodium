#pragma once

#include <string_view>

#include "ll/api/io/Logger.h"

namespace bedrock_renderer::core {

// Thin wrapper over the LeviLamina logger so subsystems never touch the mod
// object directly. Initialized once in BedrockRendererMod::load().
class Logger {
public:
    static void init(ll::io::Logger& logger);

    static void info(std::string_view message);
    static void warn(std::string_view message);
    static void error(std::string_view message);
    static void debug(std::string_view message);

    // Formatted variants (LeviLamina uses fmt-style formatting).
    static void info(std::string_view fmt, auto&&... args) {
        if (logger_) logger_->info(fmt, std::forward<decltype(args)>(args)...);
    }
    static void warn(std::string_view fmt, auto&&... args) {
        if (logger_) logger_->warn(fmt, std::forward<decltype(args)>(args)...);
    }
    static void error(std::string_view fmt, auto&&... args) {
        if (logger_) logger_->error(fmt, std::forward<decltype(args)>(args)...);
    }

private:
    static ll::io::Logger* logger_;
};

} // namespace bedrock_renderer::core
