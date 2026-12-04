#pragma once

#include <string_view>

#include "ll/api/mod/NativeMod.h"

namespace bedrock_renderer {

inline constexpr std::string_view kModName = "BedrockRenderer";
inline constexpr std::string_view kModVersion = "0.1.0";
// Target client version. The mod refuses nothing automatically, but all
// reverse-engineered assumptions are recorded against this build.
inline constexpr std::string_view kTargetMinecraft = "1.26.60.05";

// Native mod entry object. Lifetime is managed by LeviLamina.
class BedrockRendererMod {
public:
    static BedrockRendererMod& getInstance();

    BedrockRendererMod();

    void load();
    void enable();
    void disable();
    void unload();

    ll::mod::NativeMod& self() { return self_; }

private:
    ll::mod::NativeMod& self_;
    bool enabled_ = false;
};

} // namespace bedrock_renderer
