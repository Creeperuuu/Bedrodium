#pragma once
// Hierarchical-Z occlusion maths, CPU reference only. The GPU pyramid build (compute) lives in the graphics
// backend (src/gfx); both share this layout: mips[l] = farthest depth per texel, depth in 0..1.
#include <vector>
#include "Common.hpp"

namespace fl {

class HZBOcclusionCuller {
 public:
  struct Pyramid {
    int w = 0, h = 0, levels = 0; bool reverseZ = false;
    std::vector<std::vector<float>> mips;
    int mipW(int l) const { return std::max(1, (w + (1 << l) - 1) >> l); }
    int mipH(int l) const { return std::max(1, (h + (1 << l) - 1) >> l); }
  };
  static void buildCPU(const float* depth01, int w, int h, bool reverseZ, Pyramid& out);
  // true => the AABB is fully hidden behind geometry already in the pyramid (conservative).
  static bool occludedCPU(const Pyramid& p, const Mat4& viewProj, const AABB& box, float bias = 1e-5f);
};

}  // namespace fl
