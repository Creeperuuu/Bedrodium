#pragma once
// Culling data shared by the CPU path and the GPU backend. DrawElementsIndirectCmd has the same 20-byte layout as
// D3D12_DRAW_INDEXED_ARGUMENTS (IndexCountPerInstance, InstanceCount, StartIndexLocation, BaseVertexLocation,
// StartInstanceLocation), so the culling compute shader can write ExecuteIndirect arguments directly.
#include <unordered_map>
#include <vector>
#include "Common.hpp"

namespace fl {

#pragma pack(push, 4)
struct CullCandidate {            // HLSL StructuredBuffer compatible (48 bytes)
  float mn[4];                    // xyz = world AABB min (camera-relative), w unused
  float mx[4];
  uint32_t indexCount, firstIndex; int32_t baseVertex; uint32_t flags;  // flags: bit0 reuse previous result, bit1 fresh/unknown
};
struct DrawElementsIndirectCmd { uint32_t count, instanceCount, firstIndex; int32_t baseVertex; uint32_t startInstance; };
#pragma pack(pop)
static_assert(sizeof(CullCandidate) == 48 && sizeof(DrawElementsIndirectCmd) == 20, "layout");

// Decides which candidates may reuse last frame's GPU result (temporal occlusion reuse).
class TemporalReuse {
 public:
  void configure(bool enabled, int maxReuseFrames) { mEnabled = enabled; mMax = std::max(0, maxReuseFrames); }
  void beginFrame(uint64_t frame, bool cameraMovedFar) { mFrame = frame; mFar = cameraMovedFar; }
  uint32_t flagsFor(uint32_t id);   // call once per candidate
 private:
  bool mEnabled = true, mFar = false; int mMax = 2; uint64_t mFrame = 0;
  std::unordered_map<uint32_t, uint64_t> mSeen;
};

struct CullCPU {
  // Frustum-only fallback used when the GPU backend is unavailable.
  static void cull(const std::vector<CullCandidate>& list, const Frustum& f, std::vector<DrawElementsIndirectCmd>& out);
  static std::vector<uint32_t> sortFrontToBack(const std::vector<CullCandidate>& list);   // returns permutation
};

}  // namespace fl
