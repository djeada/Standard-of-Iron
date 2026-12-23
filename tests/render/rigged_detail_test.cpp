#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <limits>
#include <numbers>
#include <set>
#include <span>
#include <vector>

#include "render/geom/detail_levels.h"
#include "render/geom/rigged_detail.h"
#include "render/geom/rigged_mesh.h"

namespace {

using Render::GL::DetailLevel;
using Render::GL::DetailLevels;
using Render::GL::RiggedVertex;

constexpr std::size_t k_bones = 2U;
constexpr float k_radius = 0.05F;

struct Model {
  std::vector<RiggedVertex> vertices;
  std::vector<std::uint32_t> indices;
  DetailLevels levels;
};

// An arm of length one along y. Its upper half follows the second bone, and around the
// elbow both pull at it.
auto arm() -> Model {
  constexpr std::uint32_t k_rings = 40U;
  constexpr std::uint32_t k_sides = 24U;
  Model model;
  for (std::uint32_t ring = 0; ring <= k_rings; ++ring) {
    const float along = static_cast<float>(ring) / k_rings;
    const float upper = std::clamp(((along - 0.5F) * 5.0F) + 0.5F, 0.0F, 1.0F);
    for (std::uint32_t side = 0; side < k_sides; ++side) {
      const float turn =
          2.0F * std::numbers::pi_v<float> * static_cast<float>(side) / k_sides;
      RiggedVertex vertex;
      vertex.position_bone_local = {
          k_radius * std::cos(turn), along, k_radius * std::sin(turn)};
      vertex.normal_bone_local = {std::cos(turn), 0.0F, std::sin(turn)};
      vertex.bone_indices = {0U, 1U, 0U, 0U};
      vertex.bone_weights = {1.0F - upper, upper, 0.0F, 0.0F};
      vertex.color_role = 3U;
      model.vertices.push_back(vertex);
    }
  }
  for (std::uint32_t ring = 0; ring < k_rings; ++ring) {
    for (std::uint32_t side = 0; side < k_sides; ++side) {
      const std::uint32_t a = (ring * k_sides) + side;
      const std::uint32_t b = (ring * k_sides) + ((side + 1U) % k_sides);
      model.indices.insert(model.indices.end(),
                           {a, a + k_sides, b, b, a + k_sides, b + k_sides});
    }
  }
  return model;
}

// Hanging down, and bent at the elbow.
auto poses() -> std::vector<QMatrix4x4> {
  QMatrix4x4 bent;
  bent.translate(0.0F, 0.5F, 0.0F);
  bent.rotate(100.0F, 0.0F, 0.0F, 1.0F);
  bent.translate(0.0F, -0.5F, 0.0F);
  return {QMatrix4x4(), QMatrix4x4(), QMatrix4x4(), bent};
}

auto posed(const RiggedVertex& vertex, std::span<const QMatrix4x4> pose) -> QVector3D {
  const QVector3D at(vertex.position_bone_local[0],
                     vertex.position_bone_local[1],
                     vertex.position_bone_local[2]);
  QVector3D sum;
  for (std::size_t i = 0; i < vertex.bone_weights.size(); ++i) {
    sum += pose[vertex.bone_indices[i]].map(at) * vertex.bone_weights[i];
  }
  return sum;
}

auto distance_to_triangle(const QVector3D& p,
                          const std::array<QVector3D, 3>& corners) -> float {
  float best = std::numeric_limits<float>::max();
  const QVector3D normal = QVector3D::normal(corners[0], corners[1], corners[2]);
  bool inside = !normal.isNull();
  for (std::size_t i = 0; i < 3U; ++i) {
    const QVector3D& a = corners[i];
    const QVector3D edge = corners[(i + 1U) % 3U] - a;
    const float along =
        edge.isNull()
            ? 0.0F
            : std::clamp(QVector3D::dotProduct(p - a, edge) / edge.lengthSquared(),
                         0.0F,
                         1.0F);
    best = std::min(best, (p - (a + edge * along)).length());
    inside = inside && QVector3D::dotProduct(QVector3D::crossProduct(edge, p - a),
                                             normal) >= 0.0F;
  }
  return inside
             ? std::min(best, std::abs(QVector3D::dotProduct(p - corners[0], normal)))
             : best;
}

// How far the corners one version uses lie from the surface of another.
auto furthest_off(const Model& model,
                  const DetailLevel& from,
                  const DetailLevel& to,
                  std::span<const QMatrix4x4> pose) -> float {
  const auto used_by = [&](const DetailLevel& level) {
    return std::span(model.indices).subspan(level.first_index, level.index_count);
  };
  std::vector<std::array<QVector3D, 3>> surface(to.index_count / 3U);
  for (std::size_t i = 0; i < surface.size() * 3U; ++i) {
    surface[i / 3U].at(i % 3U) = posed(model.vertices[used_by(to)[i]], pose);
  }
  const std::set<std::uint32_t> corners(used_by(from).begin(), used_by(from).end());
  float worst = 0.0F;
  for (const std::uint32_t corner : corners) {
    const QVector3D at = posed(model.vertices[corner], pose);
    float nearest = std::numeric_limits<float>::max();
    for (const auto& triangle : surface) {
      nearest = std::min(nearest, distance_to_triangle(at, triangle));
    }
    worst = std::max(worst, nearest);
  }
  return worst;
}

TEST(RiggedDetail, NoPoseShowsAVersionFurtherOffThanItSays) {
  Model model = arm();
  const auto seen_in = poses();
  model.levels = add_coarser_versions(model.vertices, model.indices, seen_in, k_bones);
  ASSERT_GE(model.levels.count(), 3U);
  for (std::size_t i = 1; i < model.levels.count(); ++i) {
    const DetailLevel& level = model.levels[i];
    for (std::size_t pose = 0; pose * k_bones < seen_in.size(); ++pose) {
      const auto bones = std::span(seen_in).subspan(pose * k_bones, k_bones);
      EXPECT_LE(furthest_off(model, level, model.levels[0], bones), level.error * 1.05F)
          << "version " << i << " sticks out in pose " << pose;
      EXPECT_LE(furthest_off(model, model.levels[0], level, bones), level.error * 1.5F)
          << "version " << i << " lacks something in pose " << pose;
    }
  }
}

TEST(RiggedDetail, EveryVersionIsSimplerThanTheOneBefore) {
  Model model = arm();
  const std::size_t full = model.indices.size();
  model.levels = add_coarser_versions(model.vertices, model.indices, poses(), k_bones);
  EXPECT_EQ(model.levels[0].index_count, full) << "the finest one is the model itself";
  EXPECT_FLOAT_EQ(model.levels[0].error, 0.0F);
  for (std::size_t i = 1; i < model.levels.count(); ++i) {
    EXPECT_LT(model.levels[i].index_count, model.levels[i - 1U].index_count);
    EXPECT_GT(model.levels[i].error, model.levels[i - 1U].error);
    EXPECT_EQ(model.levels[i].first_index,
              model.levels[i - 1U].first_index + model.levels[i - 1U].index_count);
  }
  EXPECT_LT(model.levels[model.levels.count() - 1U].index_count, full / 8U);
}

TEST(RiggedDetail, EveryCornerStillHangsOnBonesOfTheModel) {
  Model model = arm();
  model.levels = add_coarser_versions(model.vertices, model.indices, poses(), k_bones);
  for (const std::uint32_t corner : model.indices) {
    ASSERT_LT(corner, model.vertices.size());
    const RiggedVertex& vertex = model.vertices[corner];
    float pull = 0.0F;
    for (std::size_t i = 0; i < vertex.bone_weights.size(); ++i) {
      ASSERT_LT(vertex.bone_indices[i], k_bones);
      pull += vertex.bone_weights[i];
    }
    ASSERT_NEAR(pull, 1.0F, 1.0e-4F);
    ASSERT_EQ(vertex.color_role, 3U);
  }
}

// The back of something closed need not be drawn, that of a cloak has to.
TEST(RiggedDetail, WhatIsClosedComesFirst) {
  Model model;
  const auto add_ball = [&model](float x, bool open) {
    constexpr std::uint32_t k_rings = 12U;
    constexpr std::uint32_t k_sides = 16U;
    const auto first = static_cast<std::uint32_t>(model.vertices.size());
    for (std::uint32_t ring = 0; ring <= k_rings; ++ring) {
      const float tilt = std::numbers::pi_v<float> * static_cast<float>(ring) / k_rings;
      for (std::uint32_t side = 0; side < k_sides; ++side) {
        const float turn =
            2.0F * std::numbers::pi_v<float> * static_cast<float>(side) / k_sides;
        const QVector3D out(std::sin(tilt) * std::cos(turn),
                            std::cos(tilt),
                            std::sin(tilt) * std::sin(turn));
        RiggedVertex vertex;
        vertex.position_bone_local = {
            x + (0.2F * out.x()), 0.2F * out.y(), 0.2F * out.z()};
        vertex.normal_bone_local = {out.x(), out.y(), out.z()};
        vertex.bone_weights = {1.0F, 0.0F, 0.0F, 0.0F};
        model.vertices.push_back(vertex);
      }
    }
    for (std::uint32_t ring = 0; ring < (open ? k_rings / 2U : k_rings); ++ring) {
      for (std::uint32_t side = 0; side < k_sides; ++side) {
        const std::uint32_t a = first + (ring * k_sides) + side;
        const std::uint32_t b = first + (ring * k_sides) + ((side + 1U) % k_sides);
        model.indices.insert(model.indices.end(),
                             {a, b, a + k_sides, b, b + k_sides, a + k_sides});
      }
    }
  };
  add_ball(5.0F, true);
  add_ball(0.0F, false);
  model.levels = add_coarser_versions(
      model.vertices, model.indices, std::vector<QMatrix4x4>(1U), 1U);

  for (const DetailLevel& level : model.levels.all()) {
    EXPECT_GT(level.closed_count, 0U);
    EXPECT_LT(level.closed_count, level.index_count);
    for (std::uint32_t i = 0; i < level.index_count; ++i) {
      const float x =
          model.vertices[model.indices[level.first_index + i]].position_bone_local[0];
      ASSERT_EQ(x < 2.0F, i < level.closed_count) << "error " << level.error;
    }
  }
}

} // namespace
