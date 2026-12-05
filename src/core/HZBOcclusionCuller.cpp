#include "HZBOcclusionCuller.hpp"

namespace fl {

void HZBOcclusionCuller::buildCPU(const float* d, int w, int h, bool rz, Pyramid& p) {
  p.w = w; p.h = h; p.reverseZ = rz;
  p.levels = 1; for (int m = std::max(w, h); m > 1; m >>= 1) ++p.levels;
  p.mips.assign(size_t(p.levels), {});
  p.mips[0].assign(d, d + size_t(w) * h);
  for (int l = 1; l < p.levels; ++l) {
    int sw = p.mipW(l - 1), sh = p.mipH(l - 1), dw = p.mipW(l), dh = p.mipH(l);
    p.mips[size_t(l)].resize(size_t(dw) * dh);
    for (int y = 0; y < dh; ++y) for (int x = 0; x < dw; ++x) {
      float v = p.mips[size_t(l - 1)][size_t(std::min(y * 2, sh - 1)) * sw + std::min(x * 2, sw - 1)];
      for (int dy = 0; dy < 2; ++dy) for (int dx = 0; dx < 2; ++dx) {
        float s = p.mips[size_t(l - 1)][size_t(std::min(y * 2 + dy, sh - 1)) * sw + std::min(x * 2 + dx, sw - 1)];
        v = rz ? std::min(v, s) : std::max(v, s);      // keep the FARTHEST depth => conservative
      }
      p.mips[size_t(l)][size_t(y) * dw + x] = v;
    }
  }
}

bool HZBOcclusionCuller::occludedCPU(const Pyramid& p, const Mat4& vp, const AABB& b, float bias) {
  if (p.levels == 0) return false;
  float minX = 1e9f, minY = 1e9f, maxX = -1e9f, maxY = -1e9f, nearest = p.reverseZ ? -1e9f : 1e9f;
  for (int i = 0; i < 8; ++i) {
    auto c = vp.transform((i & 1) ? b.mx.x : b.mn.x, (i & 2) ? b.mx.y : b.mn.y, (i & 4) ? b.mx.z : b.mn.z);
    if (c[3] <= 1e-4f) return false;                  // crosses the camera plane: cannot be tested
    float nx = c[0] / c[3] * 0.5f + 0.5f, ny = c[1] / c[3] * 0.5f + 0.5f, nz = c[2] / c[3] * 0.5f + 0.5f;
    minX = std::min(minX, nx); maxX = std::max(maxX, nx); minY = std::min(minY, ny); maxY = std::max(maxY, ny);
    nearest = p.reverseZ ? std::max(nearest, nz) : std::min(nearest, nz);
  }
  minX = std::clamp(minX, 0.f, 1.f); maxX = std::clamp(maxX, 0.f, 1.f); minY = std::clamp(minY, 0.f, 1.f); maxY = std::clamp(maxY, 0.f, 1.f);
  if (maxX <= minX || maxY <= minY) return false;
  float px = (maxX - minX) * float(p.w), py = (maxY - minY) * float(p.h);
  int mip = std::clamp(int(std::ceil(std::log2(std::max(std::max(px, py), 1.f)))), 0, p.levels - 1);
  int mw = p.mipW(mip), mh = p.mipH(mip);
  int x0 = std::clamp(int(minX * mw), 0, mw - 1), x1 = std::clamp(int(maxX * mw), 0, mw - 1);
  int y0 = std::clamp(int(minY * mh), 0, mh - 1), y1 = std::clamp(int(maxY * mh), 0, mh - 1);
  const auto& m = p.mips[size_t(mip)];
  // Farthest stored depth over every texel the box touches (<= 2x2 at the chosen mip). The box is hidden only
  // if its nearest point is still behind that value.
  float farthest = p.reverseZ ? 1e9f : -1e9f;
  for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) {
    float s = m[size_t(y) * mw + x]; farthest = p.reverseZ ? std::min(farthest, s) : std::max(farthest, s); }
  float limit = farthest;
  return p.reverseZ ? (nearest + bias < limit) : (nearest - bias > limit);
}

}  // namespace fl
