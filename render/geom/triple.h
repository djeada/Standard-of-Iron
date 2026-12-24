#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace Render::GL::InSpace {

// Three numbers in space, as they lie in the corners of a model.
using Triple = std::array<float, 3>;

inline auto plus(const Triple& a, const Triple& b) -> Triple {
  return {a[0] + b[0], a[1] + b[1], a[2] + b[2]};
}

inline auto minus(const Triple& a, const Triple& b) -> Triple {
  return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
}

inline auto times(const Triple& a, float factor) -> Triple {
  return {a[0] * factor, a[1] * factor, a[2] * factor};
}

inline auto cross(const Triple& a, const Triple& b) -> Triple {
  return {(a[1] * b[2]) - (a[2] * b[1]),
          (a[2] * b[0]) - (a[0] * b[2]),
          (a[0] * b[1]) - (a[1] * b[0])};
}

inline auto dot(const Triple& a, const Triple& b) -> float {
  return (a[0] * b[0]) + (a[1] * b[1]) + (a[2] * b[2]);
}

inline auto length(const Triple& a) -> float {
  return std::sqrt(dot(a, a));
}

inline auto unit(const Triple& a) -> Triple {
  const float size = length(a);
  return size > 0.0F ? times(a, 1.0F / size) : Triple{0.0F, 1.0F, 0.0F};
}

inline auto any_across(const Triple& axis) -> Triple {
  const Triple up{0.0F, 1.0F, 0.0F};
  const Triple side{1.0F, 0.0F, 0.0F};
  const Triple from = std::abs(axis[1]) < 0.9F ? up : side;
  return unit(minus(from, times(axis, dot(from, axis))));
}

// The three directions a set of surfaces extends in, longest first.
struct Frame {
  std::array<Triple, 3> axes{};
};

inline auto principal_frame(std::array<std::array<double, 3>, 3> m) -> Frame {
  // Jacobi rotations: the matrix is symmetric and tiny.
  std::array<std::array<double, 3>, 3> v{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
  for (int sweep = 0; sweep < 24; ++sweep) {
    for (int p = 0; p < 2; ++p) {
      for (int q = p + 1; q < 3; ++q) {
        if (std::abs(m[p][q]) < 1.0e-18) {
          continue;
        }
        const double theta = (m[q][q] - m[p][p]) / (2.0 * m[p][q]);
        const double t = (theta >= 0 ? 1.0 : -1.0) /
                         (std::abs(theta) + std::sqrt((theta * theta) + 1.0));
        const double c = 1.0 / std::sqrt((t * t) + 1.0);
        const double s = t * c;
        for (int k = 0; k < 3; ++k) {
          const double kp = m[k][p];
          const double kq = m[k][q];
          m[k][p] = (c * kp) - (s * kq);
          m[k][q] = (s * kp) + (c * kq);
        }
        for (int k = 0; k < 3; ++k) {
          const double pk = m[p][k];
          const double qk = m[q][k];
          m[p][k] = (c * pk) - (s * qk);
          m[q][k] = (s * pk) + (c * qk);
        }
        for (int k = 0; k < 3; ++k) {
          const double kp = v[k][p];
          const double kq = v[k][q];
          v[k][p] = (c * kp) - (s * kq);
          v[k][q] = (s * kp) + (c * kq);
        }
      }
    }
  }
  std::array<int, 3> order{0, 1, 2};
  std::sort(
      order.begin(), order.end(), [&](int a, int b) { return m[a][a] > m[b][b]; });
  Frame frame;
  for (std::size_t i = 0; i < 3U; ++i) {
    for (std::size_t axis = 0; axis < 3U; ++axis) {
      frame.axes[i][axis] = static_cast<float>(v[axis][order[i]]);
    }
  }
  return frame;
}

} // namespace Render::GL::InSpace
