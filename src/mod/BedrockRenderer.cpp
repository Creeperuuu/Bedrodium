#include "mod/BedrockRenderer.h"

#include "core/Logger.h"
#include "core/Renderer.h"
#include "mod/Commands.h"
#include "mod/Config.h"

#include "ll/api/mod/RegisterHelper.h"

namespace bedrock_renderer {

BedrockRendererMod& BedrockRendererMod::getInstance() {
    static BedrockRendererMod instance;
    return instance;
}

BedrockRendererMod::BedrockRendererMod() : self_(*ll::mod::NativeMod::current()) {}

void BedrockRendererMod::load() {
    core::Logger::init(self().getLogger());

    auto& runtime = core::Runtime::getInstance();
    runtime.initialize(*this);

    core::Logger::info(
        "BedrockRenderer {} loaded (target Minecraft {}, LeviLamina client mod).",
        kModVersion,
        kTargetMinecraft
    );
}

void BedrockRendererMod::enable() {
    auto& runtime = core::Runtime::getInstance();

    mod::registerCommands();

    if (runtime.config().diagnostics.collect_graphics_info) {
        runtime.collectGraphicsInfo();
    }
    if (runtime.config().diagnostics.enable_present_hook) {
        runtime.enablePresentHook();
    }

    enabled_ = true;
    core::Logger::info("BedrockRenderer enabled — diagnostics active, no rendering modified.");
}

void BedrockRendererMod::disable() {
    auto& runtime = core::Runtime::getInstance();

    // Stop measuring and release graphics resources; full teardown happens in
    // unload(). Logging stays alive until unload so disable messages appear.
    runtime.disablePresentHook();

    enabled_ = false;
    core::Logger::info("BedrockRenderer disabled.");
}

void BedrockRendererMod::unload() {
    core::Runtime::getInstance().shutdown();
    core::Logger::info("BedrockRenderer unloaded.");
}

LL_REGISTER_MOD(BedrockRendererMod, BedrockRendererMod::getInstance());

} // namespace bedrock_renderer
