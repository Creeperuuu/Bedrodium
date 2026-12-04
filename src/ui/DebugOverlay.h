#pragma once

// Debug overlay — v0.1 builds the overlay text only.
//
// Drawing on screen requires intercepting the game's UI/render pass
// (Phase 2 render hook / Phase 6 subsystem replacement). Until then the
// overlay is "chat mode": `.br debug` toggles it and prints the block below.
// The class is already separated so the Phase 2 hook can consume the same
// text through a real on-screen renderer.

#include <string>

namespace bedrock_renderer::core {
class Runtime;
}

namespace bedrock_renderer::ui {

class DebugOverlay {
public:
    // Multi-line overlay block from a runtime snapshot. Safe to call from
    // any thread; reads only copied statistics.
    static std::string buildText(class core::Runtime const& runtime);

private:
    DebugOverlay() = delete;
};

} // namespace bedrock_renderer::ui
