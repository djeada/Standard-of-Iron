#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <numbers>
#include <set>
#include <span>
#include <utility>
#include <vector>

#include "render/geom/detail_levels.h"
#include "render/geom/far_figure.h"
#include "render/geom/rigged_mesh.h"

namespace {

using Render::GL::DetailLevel;
using Render::GL::FarFigure;
using Render::GL::FigurePart;
using Render::GL::RiggedVertex;

struct Model {
  std::vector<RiggedVertex> vertices;
  std::vector<std::uint32_t> indices;

  [[nodiscard]] auto part() const -> FigurePart {
    return {.vertices = vertices, .indices = indices};
  }
};

constexpr std::uint8_t k_skin = 1U;
constexpr std::uint8_t k_iron = 2U;

// A square of n by n fields around `middle`, with corners of its own.
void add_square(Model& model,
                const QVector3D& middle,
                const QVector3D& right,
                const QVector3D& up,
                std::uint8_t color,
                std::uint8_t bone,
                int fields) {
  const auto first = static_cast<std::uint32_t>(model.vertices.size());
  const QVector3D faces = QVector3D::crossProduct(right, up).normalized();
  const int row = fields + 1;
  for (int y = 0; y < row; ++y) {
    for (int x = 0; x < row; ++x) {
      const float along = (2.0F * static_cast<float>(x) / fields) - 1.0F;
      const float above = (2.0F * static_cast<float>(y) / fields) - 1.0F;
      const QVector3D at = middle + (along * right) + (above * up);
      RiggedVertex corner{};
      corner.position_bone_local = {at.x(), at.y(), at.z()};
      corner.normal_bone_local = {faces.x(), faces.y(), faces.z()};
      corner.bone_indices = {bone, 0U, 0U, 0U};
      corner.bone_weights = {1.0F, 0.0F, 0.0F, 0.0F};
      corner.color_role = color;
      model.vertices.push_back(corner);
    }
  }
  for (int y = 0; y < fields; ++y) {
    for (int x = 0; x < fields; ++x) {
      const auto at = first + static_cast<std::uint32_t>((y * row) + x);
      const auto next = at + static_cast<std::uint32_t>(row);
      model.indices.insert(model.indices.end(),
                           {at, at + 1U, next + 1U, at, next + 1U, next});
    }
  }
}

auto box(const QVector3D& middle,
         const QVector3D& half,
         std::uint8_t color,
         std::uint8_t bone = 0U,
         int fields = 6) -> Model {
  Model model;
  const std::array<QVector3D, 3> axes{QVector3D(half.x(), 0.0F, 0.0F),
                                      QVector3D(0.0F, half.y(), 0.0F),
                                      QVector3D(0.0F, 0.0F, half.z())};
  for (std::size_t axis = 0; axis < 3U; ++axis) {
    const QVector3D& out = axes.at(axis);
    const QVector3D& right = axes.at((axis + 1U) % 3U);
    const QVector3D& up = axes.at((axis + 2U) % 3U);
    add_square(model, middle + out, right, up, color, bone, fields);
    add_square(model, middle - out, up, right, color, bone, fields);
  }
  return model;
}

// Unlike a box, which is at its simplest right away, this gets simpler step by step.
auto ball(const QVector3D& middle, const QVector3D& half, std::uint8_t color) -> Model {
  constexpr int k_around = 32;
  constexpr int k_down = 20;
  Model model;
  for (int y = 0; y <= k_down; ++y) {
    const float down = std::numbers::pi_v<float> * static_cast<float>(y) / k_down;
    for (int x = 0; x <= k_around; ++x) {
      const float around = 2.0F * std::numbers::pi_v<float> *
                           static_cast<float>(x % k_around) / k_around;
      const QVector3D out(std::sin(down) * std::cos(around),
                          std::cos(down),
                          std::sin(down) * std::sin(around));
      const QVector3D at = middle + (out * half);
      const QVector3D faces = (out / half).normalized();
      RiggedVertex corner{};
      corner.position_bone_local = {at.x(), at.y(), at.z()};
      corner.normal_bone_local = {faces.x(), faces.y(), faces.z()};
      corner.bone_weights = {1.0F, 0.0F, 0.0F, 0.0F};
      corner.color_role = color;
      model.vertices.push_back(corner);
    }
  }
  constexpr auto k_row = static_cast<std::uint32_t>(k_around + 1);
  for (std::uint32_t y = 0; y < k_down; ++y) {
    for (std::uint32_t x = 0; x < k_around; ++x) {
      const std::uint32_t at = (y * k_row) + x;
      model.indices.insert(
          model.indices.end(),
          {at, at + 1U, at + k_row + 1U, at, at + k_row + 1U, at + k_row});
    }
  }
  return model;
}

auto figure_of(std::span<const Model> models,
               std::span<const QMatrix4x4> poses = {},
               std::size_t bones = 0U) -> FarFigure {
  std::vector<FigurePart> parts;
  for (const Model& model : models) {
    parts.push_back(model.part());
  }
  return Render::GL::make_far_figure(parts, poses, bones);
}

auto indices_of(const FarFigure& figure,
                const DetailLevel& level) -> std::span<const std::uint32_t> {
  return std::span(figure.indices).subspan(level.first_index, level.index_count);
}

auto colors_in(const FarFigure& figure, const DetailLevel& level) -> std::set<int> {
  std::set<int> colors;
  for (const std::uint32_t index : indices_of(figure, level)) {
    colors.insert(figure.vertices[index].color_role);
  }
  return colors;
}

} // namespace

TEST(FarFigure, NothingMakesNothing) {
  EXPECT_EQ(Render::GL::make_far_figure({}, {}, 0U).levels.count(), 0U);
  EXPECT_EQ(figure_of(std::array{Model{}}).levels.count(), 0U);
}

TEST(FarFigure, WhatIsCoveredFromEverySideIsLeftOut) {
  const std::array models{box({}, {0.3F, 0.9F, 0.2F}, k_skin),
                          box({}, {0.35F, 0.95F, 0.25F}, k_iron, 1U)};
  const FarFigure figure = figure_of(models);
  ASSERT_GT(figure.levels.count(), 0U);
  for (const DetailLevel& level : figure.levels.all()) {
    EXPECT_EQ(colors_in(figure, level), std::set<int>{k_iron});
  }
}

TEST(FarFigure, WhatAnyPoseShowsStays) {
  const std::array models{box({}, {0.3F, 0.9F, 0.2F}, k_skin),
                          box({}, {0.35F, 0.95F, 0.25F}, k_iron, 1U)};
  std::array<QMatrix4x4, 4> poses;
  poses[3].translate(1.0F, 0.0F, 0.0F);
  const FarFigure figure = figure_of(models, poses, 2U);
  ASSERT_GT(figure.levels.count(), 0U);
  for (const DetailLevel& level : figure.levels.all()) {
    EXPECT_EQ(colors_in(figure, level), (std::set<int>{k_skin, k_iron}));
  }
}

TEST(FarFigure, EveryVersionIsAsLargeAsItWasWithinItsError) {
  const std::array models{ball({}, {0.3F, 0.9F, 0.2F}, k_skin),
                          ball({0.4F, 0.3F, 0.0F}, {0.12F, 0.5F, 0.1F}, k_iron)};
  const FarFigure figure = figure_of(models);
  ASSERT_GT(figure.levels.count(), 2U);
  EXPECT_GT(figure.levels[0].error, 0.0F) << "not even the finest is exact";
  auto before = static_cast<std::uint32_t>(2U * models[0].indices.size());
  float error_before = 0.0F;
  for (const DetailLevel& level : figure.levels.all()) {
    EXPECT_LT(level.index_count, before);
    EXPECT_GT(level.error, error_before);
    before = level.index_count;
    error_before = level.error;
    QVector3D low(9.0F, 9.0F, 9.0F);
    QVector3D high = -low;
    for (const std::uint32_t index : indices_of(figure, level)) {
      const auto& [x, y, z] = figure.vertices[index].position_bone_local;
      low = {std::min(low.x(), x), std::min(low.y(), y), std::min(low.z(), z)};
      high = {std::max(high.x(), x), std::max(high.y(), y), std::max(high.z(), z)};
    }
    EXPECT_LE((low - QVector3D(-0.3F, -0.9F, -0.2F)).length(), 1.8F * level.error);
    EXPECT_LE((high - QVector3D(0.52F, 0.9F, 0.2F)).length(), 1.8F * level.error);
  }
}

TEST(FarFigure, APartGoesOnceItIsMuchSmallerThanAPixel) {
  const std::array models{ball({}, {0.3F, 0.9F, 0.2F}, k_skin),
                          box({0.4F, 0.0F, 0.0F}, {0.05F, 0.05F, 0.05F}, k_iron),
                          box({-0.4F, 0.0F, 0.0F}, {0.004F, 0.004F, 0.004F}, 3U)};
  const FarFigure figure = figure_of(models);
  ASSERT_GT(figure.levels.count(), 2U);
  EXPECT_EQ(colors_in(figure, figure.levels[0]), (std::set<int>{k_skin, k_iron}));
  EXPECT_EQ(colors_in(figure, figure.levels.all().back()), std::set<int>{k_skin});
}

TEST(FarFigure, OnlyWhatShowsItsBackIsDrawnFromBothSides) {
  std::array models{box({}, {0.3F, 0.9F, 0.2F}, k_skin), Model{}};
  add_square(models[1],
             {0.0F, 0.0F, 0.6F},
             {0.3F, 0.0F, 0.0F},
             {0.0F, 0.4F, 0.0F},
             k_iron,
             0U,
             6);
  const FarFigure figure = figure_of(models);
  ASSERT_GT(figure.levels.count(), 0U);
  for (const DetailLevel& level : figure.levels.all()) {
    const auto indices = indices_of(figure, level);
    ASSERT_GT(level.closed_count, 0U);
    ASSERT_LT(level.closed_count, level.index_count);
    for (std::size_t i = 0; i < indices.size(); ++i) {
      EXPECT_EQ(figure.vertices[indices[i]].color_role,
                i < level.closed_count ? k_skin : k_iron);
    }
  }
}

TEST(FarFigure, EveryTriangleFacesTheWayItIsLitAndHasOneColour) {
  std::array models{ball({}, {0.3F, 0.9F, 0.2F}, k_skin),
                    ball({0.4F, 0.3F, 0.0F}, {0.12F, 0.5F, 0.1F}, k_iron)};
  // Models from elsewhere turn some of theirs the wrong way round.
  for (std::size_t i = 0; i < models[0].indices.size(); i += 9U) {
    std::swap(models[0].indices[i], models[0].indices[i + 1U]);
  }
  const FarFigure figure = figure_of(models);
  ASSERT_GT(figure.levels.count(), 1U);
  for (const DetailLevel& level : figure.levels.all()) {
    const auto indices = indices_of(figure, level);
    float all = 0.0F;
    float turned_away = 0.0F;
    for (std::size_t i = 0; i < indices.size(); i += 3U) {
      std::array<QVector3D, 3> at;
      QVector3D lit;
      for (std::size_t corner = 0; corner < 3U; ++corner) {
        const RiggedVertex& vertex = figure.vertices[indices[i + corner]];
        const auto& [x, y, z] = vertex.position_bone_local;
        const auto& [nx, ny, nz] = vertex.normal_bone_local;
        at.at(corner) = {x, y, z};
        lit += {nx, ny, nz};
        EXPECT_EQ(vertex.color_role, figure.vertices[indices[i]].color_role);
      }
      const QVector3D across = QVector3D::crossProduct(at[1] - at[0], at[2] - at[0]);
      all += across.length();
      turned_away +=
          QVector3D::dotProduct(across, lit) <= 0.0F ? across.length() : 0.0F;
    }
    // One small triangle on an edge may: which one it is differs with the rounding of
    // each compiler, and the coarsest versions have only fifty.
    EXPECT_LT(turned_away, 0.02F * all) << level.error;
  }
}

// A cloak: folds down its length, two sides six millimetres apart, and a rim.
TEST(FarFigure, TheInsideOfAClothNeverShowsThroughItsOutside) {
  constexpr std::uint8_t k_inside = 4U;
  constexpr float k_thick = 0.006F;
  constexpr int k_wide = 30;
  constexpr int k_long = 20;
  Model cloth;
  for (const bool outside : {true, false}) {
    for (int y = 0; y <= k_long; ++y) {
      for (int x = 0; x <= k_wide; ++x) {
        const float along = static_cast<float>(x) / k_wide;
        const float down = static_cast<float>(y) / k_long;
        const float turn = along * 9.0F * std::numbers::pi_v<float>;
        const float deep = 0.022F * down;
        const QVector3D faces =
            QVector3D(-deep * 9.0F * std::numbers::pi_v<float> * std::cos(turn) / 0.6F,
                      0.0F,
                      1.0F)
                .normalized();
        const QVector3D at = QVector3D((0.6F * along) - 0.3F,
                                       0.7F - down,
                                       0.4F + (deep * std::sin(turn))) -
                             (outside ? QVector3D() : k_thick * faces);
        RiggedVertex corner{};
        corner.position_bone_local = {at.x(), at.y(), at.z()};
        const QVector3D lit = outside ? faces : -faces;
        corner.normal_bone_local = {lit.x(), lit.y(), lit.z()};
        corner.bone_weights = {1.0F, 0.0F, 0.0F, 0.0F};
        corner.color_role = outside ? k_iron : k_inside;
        cloth.vertices.push_back(corner);
      }
    }
  }
  constexpr std::uint32_t k_row = k_wide + 1;
  constexpr std::uint32_t k_side = k_row * (k_long + 1);
  for (std::uint32_t y = 0; y < k_long; ++y) {
    for (std::uint32_t x = 0; x < k_wide; ++x) {
      const std::uint32_t at = (y * k_row) + x;
      const std::uint32_t in = at + k_side;
      cloth.indices.insert(
          cloth.indices.end(),
          {at, at + k_row, at + 1U, at + 1U, at + k_row, at + k_row + 1U});
      cloth.indices.insert(
          cloth.indices.end(),
          {in, in + 1U, in + k_row, in + 1U, in + k_row + 1U, in + k_row});
    }
  }
  const std::array models{box({}, {0.3F, 0.9F, 0.2F}, k_skin), cloth};
  const FarFigure figure = figure_of(models);
  ASSERT_GT(figure.levels.count(), 0U);

  // From behind him, and from in front of the cloth, which side is nearer?
  const auto colour_at = [&](const DetailLevel& level, float x, float y, float from) {
    const auto indices = indices_of(figure, level);
    float nearest = 1.0e9F;
    int colour = -1;
    for (std::size_t i = 0; i < indices.size(); i += 3U) {
      const auto corner = [&](std::size_t k) {
        const auto& [cx, cy, cz] = figure.vertices[indices[i + k]].position_bone_local;
        return QVector3D(cx, cy, cz);
      };
      const QVector3D a = corner(0U);
      const QVector3D b = corner(1U) - a;
      const QVector3D c = corner(2U) - a;
      const float twice = (b.x() * c.y()) - (b.y() * c.x());
      if (std::abs(twice) < 1.0e-9F) {
        continue;
      }
      const float to_b = (((x - a.x()) * c.y()) - ((y - a.y()) * c.x())) / twice;
      const float to_c = ((b.x() * (y - a.y())) - (b.y() * (x - a.x()))) / twice;
      if (to_b < 0.0F || to_c < 0.0F || to_b + to_c > 1.0F) {
        continue;
      }
      const float away = std::abs(from - (a.z() + (to_b * b.z()) + (to_c * c.z())));
      if (away < nearest) {
        nearest = away;
        colour = figure.vertices[indices[i]].color_role;
      }
    }
    return colour;
  };
  for (const DetailLevel& level : figure.levels.all()) {
    int looked = 0;
    int wrong = 0;
    for (float x = -0.25F; x <= 0.25F; x += 0.0131F) {
      for (float y = -0.2F; y <= 0.6F; y += 0.0171F) {
        ++looked;
        wrong += colour_at(level, x, y, 2.0F) == k_inside ? 1 : 0;
      }
    }
    // The coarsest are for somebody a few pixels tall, and fold a cloth sharply.
    EXPECT_LE(wrong * 100, looked)
        << wrong << " of " << looked << " at " << level.error;
  }
}
