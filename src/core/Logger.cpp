#include "core/Logger.h"

namespace bedrock_renderer::core {

ll::io::Logger* Logger::logger_ = nullptr;

void Logger::init(ll::io::Logger& logger) { logger_ = &logger; }

void Logger::info(std::string_view message) {
    if (logger_) logger_->info(message);
}

void Logger::warn(std::string_view message) {
    if (logger_) logger_->warn(message);
}

void Logger::error(std::string_view message) {
    if (logger_) logger_->error(message);
}

void Logger::debug(std::string_view message) {
    if (logger_) logger_->debug(message);
}

} // namespace bedrock_renderer::core
