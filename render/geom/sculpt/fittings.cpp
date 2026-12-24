#include "render/geom/sculpt/fittings.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

namespace Render::GL::Sculpt {

namespace {

constexpr float k_tau = 6.2831853F;

auto next_index(const Mesh& mesh) -> std::uint16_t {
  return static_cast<std::uint16_t>(mesh.vertices.size());
}

void add_triangle(Mesh& mesh, int a, int b, int c) {
  mesh.indices.push_back(static_cast<std::uint16_t>(a));
  mesh.indices.push_back(static_cast<std::uint16_t>(b));
  mesh.indices.push_back(static_cast<std::uint16_t>(c));
}

} // namespace

void append_turned(Mesh& mesh,
                   const Pose& pose,
                   std::span<const Turn> outline,
                   int sides) {
  auto const slope = [&](std::size_t segment) {
    float const rise = outline[segment + 1].along - outline[segment].along;
    float const run = outline[segment + 1].radius - outline[segment].radius;
    float const length = std::max(std::sqrt((rise * rise) + (run * run)), 1.0e-6F);
    return std::array<float, 2>{rise / length, -run / length};
  };
  auto const ring = [&](const Turn& turn, std::array<float, 2> normal) {
    int const first = next_index(mesh);
    float const length =
        std::max(std::sqrt((normal[0] * normal[0]) + (normal[1] * normal[1])), 1.0e-6F);
    for (int side = 0; side < sides; ++side) {
      float const angle = k_tau * static_cast<float>(side) / static_cast<float>(sides);
      QVector3D const out = (pose.x * std::cos(angle)) + (pose.z * std::sin(angle));
      mesh.vertices.emplace_back(pose.origin + (pose.y * turn.along) +
                                     (out * turn.radius),
                                 ((out * normal[0]) + (pose.y * normal[1])) / length);
    }
    return first;
  };
  int below = -1;
  for (std::size_t i = 0; i + 1 < outline.size(); ++i) {
    auto const here = slope(i);
    if (below < 0 || outline[i].hard) {
      below = ring(outline[i], here);
    }
    bool const flows = i + 2 < outline.size() && !outline[i + 1].hard;
    auto normal = here;
    if (flows) {
      auto const after = slope(i + 1);
      normal = {here[0] + after[0], here[1] + after[1]};
    }
    int const above = ring(outline[i + 1], normal);
    for (int side = 0; side < sides; ++side) {
      int const next = (side + 1) % sides;
      if (outline[i].radius > 1.0e-5F) {
        add_triangle(mesh, below + side, above + side, below + next);
      }
      if (outline[i + 1].radius > 1.0e-5F) {
        add_triangle(mesh, below + next, above + side, above + next);
      }
    }
    below = above;
  }
}

void append_blade(Mesh& mesh, const Blade& blade) {
  QVector3D const axis = unit(blade.tip - blade.root);
  QVector3D const side = unit(QVector3D::crossProduct(axis, blade.face));
  QVector3D const face = QVector3D::crossProduct(side, axis);
  int const rows = std::max(blade.pieces, 1);
  struct Row {
    QVector3D spine;
    float half_width;
    float half_thickness;
  };
  std::vector<Row> row_at;
  for (int i = 0; i <= rows; ++i) {
    float const t = static_cast<float>(i) / static_cast<float>(rows);
    float const width =
        t < blade.belly ? mix(blade.root_width, 1.0F, ramp(0.0F, blade.belly, t))
                        : mix(1.0F,
                              blade.tip_width,
                              std::pow((t - blade.belly) / (1.0F - blade.belly), 1.7F));
    row_at.push_back({blade.root + ((blade.tip - blade.root) * t) +
                          (face * (blade.bow * 4.0F * t * (1.0F - t))),
                      0.5F * blade.width * width,
                      0.5F * blade.thickness * mix(1.0F, 0.25F, t)});
  }
  for (float const which : {1.0F, -1.0F}) {
    QVector3D const out = face * which;
    float const lean = blade.thickness / std::max(blade.width, 1.0e-4F);
    int const first = next_index(mesh);
    for (Row const& row : row_at) {
      mesh.vertices.emplace_back(row.spine - (side * row.half_width),
                                 unit(out - (side * (0.55F + lean))));
      mesh.vertices.emplace_back(row.spine + (out * row.half_thickness), out);
      mesh.vertices.emplace_back(row.spine + (side * row.half_width),
                                 unit(out + (side * (0.55F + lean))));
    }
    for (int i = 0; i < rows; ++i) {
      int const a = first + (3 * i);
      bool const pointed = i + 1 == rows && blade.tip_width <= 0.0F;
      for (int const half : {0, 1}) {
        int const p = a + half;
        if (which > 0.0F) {
          add_triangle(mesh, p, p + 1, p + 4);
          if (!pointed) {
            add_triangle(mesh, p, p + 4, p + 3);
          }
        } else {
          add_triangle(mesh, p, p + 4, p + 1);
          if (!pointed) {
            add_triangle(mesh, p, p + 3, p + 4);
          }
        }
      }
    }
  }
}

void append_pole(Mesh& mesh, const Pole& pole) {
  QVector3D const axis = pole.b - pole.a;
  QVector3D const ahead = std::abs(unit(axis).y()) < 0.9F ? QVector3D(0.0F, 1.0F, 0.0F)
                                                          : QVector3D(1.0F, 0.0F, 0.0F);
  float const length = length_of(axis);
  float const end = pole.snapped ? pole.radius_b * 0.45F : pole.radius_b;
  std::array<Turn, 5> const outline{
      {{0.0F, 0.0F, true},
       {0.0F, pole.radius_a, true},
       {length, pole.radius_b, true},
       {length + (pole.snapped ? pole.radius_b * 1.6F : 0.0F), end, true},
       {length + (pole.snapped ? pole.radius_b * 3.4F : 0.0F), 0.0F, true}}};
  // Without a splinter the last two rings fall together and the cap closes it.
  if (pole.snapped) {
    append_turned(mesh, along_axis(pole.a, axis, ahead), outline, pole.sides);
    return;
  }
  std::array<Turn, 4> const sawn{outline[0], outline[1], outline[2], outline[4]};
  append_turned(mesh, along_axis(pole.a, axis, ahead), sawn, pole.sides);
}

void append_plank(Mesh& mesh, const Pose& pose, const QVector3D& half) {
  std::array<QVector3D, 3> const axes{pose.x, pose.y, pose.z};
  std::array<float, 3> const reach{half.x(), half.y(), half.z()};
  for (std::size_t axis = 0; axis < 3; ++axis) {
    std::size_t const u = (axis + 1) % 3;
    std::size_t const v = (axis + 2) % 3;
    for (float const side : {1.0F, -1.0F}) {
      int const first = next_index(mesh);
      QVector3D const out = axes[axis] * side;
      QVector3D const middle = pose.origin + (out * reach[axis]);
      QVector3D const across = axes[u] * (reach[u] * side);
      QVector3D const up = axes[v] * reach[v];
      for (QVector3D const& corner : {middle - across - up,
                                      middle + across - up,
                                      middle + across + up,
                                      middle - across + up}) {
        mesh.vertices.emplace_back(corner, out);
      }
      add_triangle(mesh, first, first + 1, first + 2);
      add_triangle(mesh, first, first + 2, first + 3);
    }
  }
}

void append_inlaid_eyes(Mesh& mesh, const Pose& head, float size, Material pupil) {
  constexpr std::array<Turn, 4> k_white{{{0.0110F, 0.0142F, false},
                                         {0.0146F, 0.0106F, false},
                                         {0.0174F, 0.0046F, false},
                                         {0.0181F, 0.0000F, false}}};
  constexpr std::array<Turn, 4> k_pupil{{{0.0150F, 0.0088F, true},
                                         {0.0164F, 0.0078F, false},
                                         {0.0181F, 0.0042F, false},
                                         {0.0187F, 0.0000F, false}}};
  auto const scaled = [size](std::array<Turn, 4> outline) {
    for (Turn& turn : outline) {
      turn.along *= size;
      turn.radius *= size;
    }
    return outline;
  };
  for (float const side : {-1.0F, 1.0F}) {
    // Eyes sit in the balls that eye() in anatomy.cpp leaves bare, and look ahead.
    Pose const socket =
        along_axis(head.world(QVector3D(0.0690F, 0.0005F, side * 0.0350F) * size),
                   head.x + (head.z * (side * 0.05F)),
                   head.y);
    for (auto const& [outline, material] : {std::pair{scaled(k_white), Material::Bone},
                                            std::pair{scaled(k_pupil), pupil}}) {
      std::size_t const first = mesh.vertices.size();
      append_turned(mesh, socket, outline, 9);
      for (std::size_t i = first; i < mesh.vertices.size(); ++i) {
        mesh.vertices[i].second =
            tagged_normal(mesh.vertices[i].second, material, 0.72F);
      }
    }
  }
}

void append_hoop(Mesh& mesh,
                 const QVector3D& centre,
                 const QVector3D& axis,
                 float radius,
                 float thickness,
                 int pieces,
                 int sides) {
  Pose const pose = facing(centre,
                           std::abs(axis.y()) < 0.9F
                               ? QVector3D::crossProduct(axis, {0.0F, 1.0F, 0.0F})
                               : QVector3D(1.0F, 0.0F, 0.0F),
                           axis);
  int const first = next_index(mesh);
  for (int piece = 0; piece < pieces; ++piece) {
    float const turn = k_tau * static_cast<float>(piece) / static_cast<float>(pieces);
    QVector3D const out = (pose.x * std::cos(turn)) + (pose.z * std::sin(turn));
    for (int side = 0; side < sides; ++side) {
      float const lap = k_tau * static_cast<float>(side) / static_cast<float>(sides);
      QVector3D const normal = (out * std::cos(lap)) + (pose.y * std::sin(lap));
      mesh.vertices.emplace_back(centre + (out * radius) + (normal * thickness),
                                 normal);
    }
  }
  for (int piece = 0; piece < pieces; ++piece) {
    int const here = first + (piece * sides);
    int const there = first + (((piece + 1) % pieces) * sides);
    for (int side = 0; side < sides; ++side) {
      int const next = (side + 1) % sides;
      add_triangle(mesh, here + side, here + next, there + side);
      add_triangle(mesh, there + side, here + next, there + next);
    }
  }
}

void append_incense_box(Mesh& mesh, const QVector3D& foot) {
  static constexpr std::array<Turn, 9> k_box{{{0.000F, 0.000F, true},
                                              {0.000F, 0.050F, true},
                                              {0.012F, 0.054F, true},
                                              {0.074F, 0.054F, true},
                                              {0.078F, 0.060F, true},
                                              {0.092F, 0.060F, true},
                                              {0.114F, 0.040F, false},
                                              {0.124F, 0.014F, false},
                                              {0.142F, 0.000F, true}}};
  append_turned(mesh, {.origin = foot}, k_box, 14);
}

} // namespace Render::GL::Sculpt
