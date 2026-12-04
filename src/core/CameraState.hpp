#pragma once
// Camera as the game exposes it on Windows (mce::Camera: position + right/up/forward basis + projection diagonal).
// Building view/projection ourselves from the basis avoids depending on the engine's matrix storage order: the two
// projection diagonal entries m[0][0] and m[1][1] are identical in row- and column-major layouts.
#include "Common.hpp"

namespace fl {

struct CameraState {
  Vec3 pos, right{1, 0, 0}, up{0, 1, 0}, forward{0, 0, -1};
  float fovY = 1.2217f, aspect = 16.f / 9.f, zNear = 0.05f, zFar = 1000.f;
  int width = 0, height = 0;
  bool valid = false;

  // m00 = f/aspect, m11 = f with f = 1/tan(fovY/2)
  void setFromProjectionDiagonal(float m00, float m11) {
    if (!(m11 > 1e-4f) || !(m00 > 1e-4f) || !std::isfinite(m11) || !std::isfinite(m00)) return;
    fovY = 2.f * std::atan(1.f / m11); aspect = m11 / m00;
  }
  // OpenGL-style view matrix (camera looks down -Z): rows are right, up, -forward.
  Mat4 view() const {
    Mat4 r;
    r.at(0, 0) = right.x; r.at(0, 1) = right.y; r.at(0, 2) = right.z;
    r.at(1, 0) = up.x;    r.at(1, 1) = up.y;    r.at(1, 2) = up.z;
    r.at(2, 0) = -forward.x; r.at(2, 1) = -forward.y; r.at(2, 2) = -forward.z;
    r.at(0, 3) = -right.dot(pos); r.at(1, 3) = -up.dot(pos); r.at(2, 3) = forward.dot(pos);
    return r;
  }
  Mat4 proj() const { return Mat4::perspective(fovY, aspect, zNear, zFar); }
  bool finite() const {
    for (float f : {pos.x, pos.y, pos.z, right.x, right.y, right.z, up.x, up.y, up.z, forward.x, forward.y, forward.z, fovY, aspect, zNear, zFar})
      if (!std::isfinite(f)) return false;
    return fovY > 0.05f && fovY < 3.1f && aspect > 0.1f && aspect < 10.f && zFar > zNear;
  }
};

}  // namespace fl
