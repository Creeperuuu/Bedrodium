#include "CullTypes.hpp"
#include <algorithm>
#include <cstring>

namespace fl {

uint32_t TemporalReuse::flagsFor(uint32_t id) {
  auto it = mSeen.find(id);
  bool known = it != mSeen.end() && it->second + 1 == mFrame;   // submitted in the previous frame too
  mSeen[id] = mFrame;
  if (!known) return 2u;                                         // fresh: must be tested
  if (!mEnabled || mFar || mMax == 0) return 0u;                 // camera moved: revalidate everything
  // Round-robin: each candidate is re-tested every (mMax+1) frames and reuses its result in between.
  return ((id + mFrame) % uint64_t(mMax + 1) == 0) ? 0u : 1u;
}

void CullCPU::cull(const std::vector<CullCandidate>& list, const Frustum& f, std::vector<DrawElementsIndirectCmd>& out) {
  out.resize(list.size());
  for (size_t i = 0; i < list.size(); ++i) {
    const auto& c = list[i]; AABB b{{c.mn[0], c.mn[1], c.mn[2]}, {c.mx[0], c.mx[1], c.mx[2]}};
    out[i] = {c.indexCount, f.intersects(b) ? 1u : 0u, c.firstIndex, c.baseVertex, 0};
  }
}

std::vector<uint32_t> CullCPU::sortFrontToBack(const std::vector<CullCandidate>& list) {
  std::vector<uint64_t> keys(list.size());
  for (size_t i = 0; i < list.size(); ++i) {
    const auto& c = list[i];   // camera-relative boxes: nearest-point distance to origin
    float dx = std::max({c.mn[0], 0.f, -c.mx[0]}), dy = std::max({c.mn[1], 0.f, -c.mx[1]}), dz = std::max({c.mn[2], 0.f, -c.mx[2]});
    float d2 = dx * dx + dy * dy + dz * dz; uint32_t q; std::memcpy(&q, &d2, 4);   // positive floats order like uints
    keys[i] = (uint64_t(q) << 32) | uint32_t(i);
  }
  std::sort(keys.begin(), keys.end());
  std::vector<uint32_t> perm(list.size()); for (size_t i = 0; i < keys.size(); ++i) perm[i] = uint32_t(keys[i] & 0xFFFFFFFFu);
  return perm;
}

}  // namespace fl
