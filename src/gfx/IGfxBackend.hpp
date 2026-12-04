#pragma once
// Graphics backend seam. The Android build drew the LOD terrain with OpenGL ES 3.1 compute + indirect draws; on Windows
// the game renders through RenderDragon (Direct3D 12, D3D11 fallback). A backend owns everything GPU-side:
//   - capturing the scene depth buffer and building the HZB pyramid (compute),
//   - the LOD vertex/index pool (src/core FreeList accounting stays CPU-side),
//   - the GPU culling pass writing indirect arguments (CullCandidate -> DrawElementsIndirectCmd),
//   - the depth prepass / colour draw of the surviving LOD meshes.
// No Direct3D backend exists yet: NullBackend keeps the CPU pipeline (generation, cache, prefetch, adaptive quality) running.
#include <string>
#include "core/CameraState.hpp"
#include "core/Common.hpp"
#include "core/Config.hpp"

namespace fl {

struct FrameInputs {
  CameraState camera; uint64_t frame = 0; int width = 0, height = 0; bool reverseZ = false;
};

class IGfxBackend {
 public:
  virtual ~IGfxBackend() = default;
  virtual const char* name() const = 0;
  virtual bool init(const FluidiumConfig& cfg) = 0;      // render thread, device available
  virtual void shutdown() = 0;
  virtual bool ready() const = 0;
  virtual void configure(const FluidiumConfig& cfg) = 0;
  virtual void onFrame(const FrameInputs& in) = 0;       // game thread, once per frame (the GPU work itself runs from the Present hook)
  virtual std::string status() const { return {}; }      // one short line for the debug log
};

class NullBackend final : public IGfxBackend {
 public:
  const char* name() const override { return "none"; }
  bool init(const FluidiumConfig&) override { return false; }
  void shutdown() override {}
  bool ready() const override { return false; }
  void configure(const FluidiumConfig&) override {}
  void onFrame(const FrameInputs&) override {}
};

}  // namespace fl
