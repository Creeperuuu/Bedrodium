#pragma once
// Diagnostic backend: reports which graphics API / device / backbuffer the game uses (via DxgiHooks). Draws nothing.
// It is the stepping stone for the real D3D12/D3D11 backends: once ready() they can start from the captured device + queue.
#include <format>
#include "gfx/DxgiHooks.hpp"
#include "gfx/IGfxBackend.hpp"

namespace fl::gfx {

class DxgiProbeBackend final : public IGfxBackend {
public:
    char const* name() const override { return "dxgi-probe"; }
    bool init(FluidiumConfig const&) override {
        auto i = DxgiHooks::info();
        if (!i.captured) return false;
        char const* api = i.api == Api::D3D12 ? "Direct3D 12" : i.api == Api::D3D11 ? "Direct3D 11" : "unknown";
        FL_LOGI("renderer: {}  backbuffer {}x{} format {} x{}  device 0x{:X}  direct queue 0x{:X}", api, i.width, i.height, int(i.format),
                i.bufferCount, i.device, i.queue);
        mReady = true; return true;
    }
    void shutdown() override { mReady = false; }
    bool ready() const override { return mReady; }
    std::string status() const override {
        auto i = DxgiHooks::info();
        if (!i.captured) return "probe: hooked, waiting for first Present";
        char const* api = i.api == Api::D3D12 ? "D3D12" : i.api == Api::D3D11 ? "D3D11" : "unknown";
        std::string out = std::format("probe: {} backbuffer {}x{} fmt {} x{}, direct queue {}", api, i.width, i.height, int(i.format), i.bufferCount, i.queue ? "seen" : "not seen");
        auto depth = DxgiHooks::depthTargets();
        out += std::format(", {} depth target(s)", depth.size());
        for (auto const& d : depth)
            out += std::format(" [{}x{} fmt {} x{}smp, {} views{}]", d.width, d.height, int(d.format), d.samples, d.views, (d.width == i.width && d.height == i.height) ? ", = backbuffer size" : "");
        return out;
    }
    void configure(FluidiumConfig const&) override {}
    void onFrame(FrameInputs const& in) override {
        if (in.frame % 1800 == 0) FL_LOGI("renderer probe: {} presents seen", DxgiHooks::info().presents);
    }
private:
    bool mReady = false;
};

}  // namespace fl::gfx
