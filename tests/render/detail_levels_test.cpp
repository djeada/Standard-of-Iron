#include <QVector3D>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <limits>
#include <span>
#include <vector>

#include "render/backend/instance_levels.h"
#include "render/geom/detail_build.h"
#include "render/geom/detail_levels.h"
#include "render/geom/detail_view.h"
#include "render/geom/mesh.h"
#include "render/geom/primitives.h"

namespace {

using Render::GL::CornerFormat;
using Render::GL::DetailLevel;
using Render::GL::DetailLevels;
using Render::GL::DetailView;
using Triple = std::array<float, 3>;

TEST(DetailLevels, TheCoarsestVersionThatIsGoodEnoughIsDrawn) {
  DetailLevels levels(300U);
  levels.add_coarser({.first_index = 300U, .index_count = 150U, .error = 0.1F});
  levels.add_coarser({.first_index = 450U, .index_count = 60U, .error = 0.4F});
  EXPECT_EQ(levels.within(0.0F), 0U);
  EXPECT_EQ(levels.within(0.09F), 0U);
  EXPECT_EQ(levels.within(0.1F), 1U);
  EXPECT_EQ(levels.within(0.39F), 1U);
  EXPECT_EQ(levels.within(100.0F), 2U);
  EXPECT_EQ(levels.within(std::numeric_limits<float>::quiet_NaN()), 0U);
  EXPECT_EQ(DetailLevels().within(1.0F), 0U);
}

TEST(DetailView, MoreIsAllowedTheFurtherAwayAndTheSmallerSomethingIs) {
  const auto view = DetailView::from_eye({0.0F, 0.0F, 0.0F}, 1000.0F, 0.5F);
  const QVector3D near_by(10.0F, 0.0F, 0.0F);
  const QVector3D far_off(110.0F, 0.0F, 0.0F);
  EXPECT_FLOAT_EQ(view.allowed_error(near_by, 0.0F, 1.0F), 0.005F)
      << "half a pixel at ten metres";
  EXPECT_FLOAT_EQ(view.allowed_error(far_off, 10.0F, 1.0F), 0.05F)
      << "what counts is the nearest point";
  EXPECT_FLOAT_EQ(view.allowed_error(far_off, 10.0F, 2.0F), 0.025F)
      << "errors grow with the model";
  EXPECT_FLOAT_EQ(view.allowed_error(near_by, 20.0F, 1.0F), 0.0F)
      << "the eye is inside of it";
  EXPECT_FLOAT_EQ(DetailView().allowed_error(far_off, 0.0F, 1.0F), 0.0F);
  EXPECT_FLOAT_EQ(DetailView::everywhere(0.2F).allowed_error(near_by, 0.0F, 4.0F),
                  0.05F);
  EXPECT_GT(view.in_unscouted_land().allowed_error(near_by, 0.0F, 1.0F),
            view.allowed_error(near_by, 0.0F, 1.0F))
      << "grey land may be drawn coarser";
}

// A model as the builder takes it: position, normal and what it is made of.
struct Model {
  static constexpr std::size_t k_words = 7;
  static constexpr std::array<std::size_t, 1> k_kind{6};

  std::vector<std::uint32_t> corners;
  std::vector<std::uint32_t> indices;

  void quad(const std::array<Triple, 4>& at, const Triple& normal, std::uint32_t kind) {
    const auto first = static_cast<std::uint32_t>(corners.size() / k_words);
    for (const Triple& corner : at) {
      for (const float value : corner) {
        corners.push_back(std::bit_cast<std::uint32_t>(value));
      }
      for (const float value : normal) {
        corners.push_back(std::bit_cast<std::uint32_t>(value));
      }
      corners.push_back(kind);
    }
    for (const std::uint32_t i : {0U, 1U, 2U, 0U, 2U, 3U}) {
      indices.push_back(first + i);
    }
  }

  void box(const Triple& low, const Triple& high, std::uint32_t kind) {
    const auto& [x0, y0, z0] = low;
    const auto& [x1, y1, z1] = high;
    quad({{{x0, y1, z0}, {x0, y1, z1}, {x1, y1, z1}, {x1, y1, z0}}}, {0, 1, 0}, kind);
    quad({{{x0, y0, z1}, {x0, y0, z0}, {x1, y0, z0}, {x1, y0, z1}}}, {0, -1, 0}, kind);
    quad({{{x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1}}}, {0, 0, 1}, kind);
    quad({{{x1, y0, z0}, {x0, y0, z0}, {x0, y1, z0}, {x1, y1, z0}}}, {0, 0, -1}, kind);
    quad({{{x1, y0, z1}, {x1, y0, z0}, {x1, y1, z0}, {x1, y1, z1}}}, {1, 0, 0}, kind);
    quad({{{x0, y0, z0}, {x0, y0, z1}, {x0, y1, z1}, {x0, y1, z0}}}, {-1, 0, 0}, kind);
  }

  auto reduce() -> DetailLevels {
    return Render::GL::add_coarser_versions(
        CornerFormat{.words = k_words, .kind = k_kind, .may_turn = true},
        corners,
        indices);
  }

  [[nodiscard]] auto position(std::uint32_t corner) const -> Triple {
    return triple_at(corner, 0U);
  }
  [[nodiscard]] auto normal(std::uint32_t corner) const -> Triple {
    return triple_at(corner, 3U);
  }
  [[nodiscard]] auto kind(std::uint32_t corner) const -> std::uint32_t {
    return corners[corner * k_words + 6U];
  }

  [[nodiscard]] auto area(const DetailLevel& level) const -> float {
    float area = 0.0F;
    for (std::uint32_t i = 0; i < level.index_count; i += 3U) {
      const Triple a = position(indices[level.first_index + i]);
      const Triple b = position(indices[level.first_index + i + 1U]);
      const Triple c = position(indices[level.first_index + i + 2U]);
      const QVector3D ab(b[0] - a[0], b[1] - a[1], b[2] - a[2]);
      const QVector3D ac(c[0] - a[0], c[1] - a[1], c[2] - a[2]);
      area += QVector3D::crossProduct(ab, ac).length() * 0.5F;
    }
    return area;
  }

private:
  [[nodiscard]] auto triple_at(std::uint32_t corner, std::size_t word) const -> Triple {
    Triple values{};
    for (std::size_t i = 0; i < 3U; ++i) {
      values[i] = std::bit_cast<float>(corners[corner * k_words + word + i]);
    }
    return values;
  }
};

void expect_well_formed(const Model& model, const DetailLevels& levels) {
  std::uint32_t next = 0;
  float error = -1.0F;
  std::uint32_t count = std::numeric_limits<std::uint32_t>::max();
  for (const DetailLevel& level : levels.all()) {
    EXPECT_EQ(level.first_index, next);
    EXPECT_EQ(level.index_count % 3U, 0U);
    EXPECT_GT(level.index_count, 0U);
    EXPECT_LE(level.closed_count, level.index_count);
    EXPECT_LT(level.index_count, count) << "a coarser version with no fewer triangles";
    EXPECT_GT(level.error, error);
    next += level.index_count;
    error = level.error;
    count = level.index_count;
  }
  EXPECT_EQ(next, model.indices.size());
  for (const std::uint32_t index : model.indices) {
    ASSERT_LT(index, model.corners.size() / Model::k_words);
  }
}

TEST(DetailBuild, WhatIsTooSmallGoesAndTheWallsStayWhereTheyAre) {
  // A house with a hundred bricks standing out of its front by a centimetre.
  Model model;
  model.box({0.0F, 0.0F, 0.0F}, {10.0F, 5.0F, 8.0F}, 1U);
  for (int i = 0; i < 100; ++i) {
    const float x = 0.5F + static_cast<float>(i % 20) * 0.45F;
    const float y = 0.5F + static_cast<float>(i / 20) * 0.8F;
    model.box({x, y, 8.0F}, {x + 0.2F, y + 0.1F, 8.01F}, 2U);
  }
  const std::size_t made = model.indices.size();
  const DetailLevels levels = model.reduce();
  ASSERT_GE(levels.count(), 2U);
  EXPECT_EQ(levels[0].index_count, made) << "the finest version is the model itself";
  expect_well_formed(model, levels);

  const DetailLevel& coarsest = levels[levels.count() - 1U];
  EXPECT_LT(coarsest.index_count, made / 4U);
  for (std::uint32_t i = 0; i < coarsest.index_count; ++i) {
    const std::uint32_t corner = model.indices[coarsest.first_index + i];
    const Triple at = model.position(corner);
    const Triple normal = model.normal(corner);
    if (model.kind(corner) != 1U) {
      continue;
    }
    // Each corner of a wall is still in the plane its normal belongs to.
    const float plane = normal[0] * at[0] + normal[1] * at[1] + normal[2] * at[2];
    const float expected = normal[0] > 0.5F   ? 10.0F
                           : normal[1] > 0.5F ? 5.0F
                           : normal[2] > 0.5F ? 8.0F
                                              : 0.0F;
    EXPECT_NEAR(plane, expected, 1.0e-4F);
  }
}

TEST(DetailBuild, ATreeKeepsItsCrownWhenItHasFewerLeaves) {
  Model model;
  model.box({-0.2F, 0.0F, -0.2F}, {0.2F, 3.0F, 0.2F}, 1U);
  for (int i = 0; i < 600; ++i) {
    const float turn = static_cast<float>(i) * 2.399963F;
    const float up = 1.0F - 2.0F * (static_cast<float>(i) + 0.5F) / 600.0F;
    const float out = std::sqrt(1.0F - up * up);
    const Triple outwards{out * std::cos(turn), up, out * std::sin(turn)};
    const Triple at{outwards[0] * 1.5F, 4.0F + up * 1.5F, outwards[2] * 1.5F};
    const Triple side{-std::sin(turn) * 0.06F, 0.0F, std::cos(turn) * 0.06F};
    const Triple rise{0.0F, 0.06F, 0.0F};
    model.quad({{{at[0] - side[0], at[1] - rise[1], at[2] - side[2]},
                 {at[0] + side[0], at[1] - rise[1], at[2] + side[2]},
                 {at[0] + side[0], at[1] + rise[1], at[2] + side[2]},
                 {at[0] - side[0], at[1] + rise[1], at[2] - side[2]}}},
               outwards,
               2U);
  }
  const DetailLevels levels = model.reduce();
  ASSERT_GE(levels.count(), 2U);
  expect_well_formed(model, levels);
  const float full = model.area(levels[0]);
  for (std::size_t level = 1; level < levels.count(); ++level) {
    EXPECT_NEAR(model.area(levels[level]), full, full * 0.2F) << "version " << level;
  }
  EXPECT_LT(levels[levels.count() - 1U].index_count, levels[0].index_count / 2U);
}

TEST(DetailBuild, ABoxCannotGetAnySimpler) {
  Model model;
  model.box({0.0F, 0.0F, 0.0F}, {2.0F, 1.0F, 1.0F}, 1U);
  const DetailLevels levels = model.reduce();
  EXPECT_EQ(levels.count(), 1U);
  EXPECT_EQ(levels[0].closed_count, 36U) << "nobody sees the inside of a closed box";
}

TEST(UnitShapes, RoundOnesComeWithCoarserVersionsThatStayWithinTheirError) {
  const auto* const sphere = Render::GL::get_unit_sphere();
  const DetailLevels& levels = sphere->levels();
  ASSERT_GE(levels.count(), 2U);
  const std::size_t own = sphere->get_vertices().size();
  std::vector<unsigned int> indices = sphere->get_indices();
  const auto& coarser = sphere->coarser();
  indices.insert(indices.end(), coarser.indices.begin(), coarser.indices.end());
  float radius = 0.0F;
  for (const auto& vertex : sphere->get_vertices()) {
    const auto& at = vertex.position;
    radius = std::max(radius, QVector3D(at[0], at[1], at[2]).length());
  }
  for (std::size_t level = 1; level < levels.count(); ++level) {
    EXPECT_LT(levels[level].index_count, levels[level - 1U].index_count);
    for (std::uint32_t i = 0; i < levels[level].index_count; ++i) {
      const unsigned int index = indices[levels[level].first_index + i];
      const auto& at = index < own ? sphere->get_vertices()[index].position
                                   : coarser.vertices[index - own].position;
      EXPECT_NEAR(QVector3D(at[0], at[1], at[2]).length(),
                  radius,
                  levels[level].error + 1.0e-4F);
    }
  }
}

TEST(InstanceLevels, InstancesOfOneVersionLieNextToEachOther) {
  struct Instance {
    int id;
    std::size_t level;
  };
  const std::vector<Instance> instances{{1, 2U}, {2, 0U}, {3, 2U}, {4, 1U}, {5, 0U}};
  Render::GL::BackendPipelines::InstanceLevels<Instance> levels;
  const auto level_of = [](const Instance& instance) {
    return instance.level;
  };
  const auto sorted = levels.sort(std::span<const Instance>(instances), level_of);
  std::vector<int> ids;
  for (const Instance& instance : sorted) {
    ids.push_back(instance.id);
  }
  EXPECT_EQ(ids, (std::vector<int>{2, 5, 4, 1, 3}));

  std::vector<std::array<std::size_t, 3>> draws;
  levels.each([&](std::size_t level, std::size_t first, std::size_t count) {
    draws.push_back({level, first, count});
  });
  EXPECT_EQ(draws,
            (std::vector<std::array<std::size_t, 3>>{{0, 0, 2}, {1, 2, 1}, {2, 3, 2}}));

  // See-through ones are drawn in the order they come in, so all get the finest.
  const auto kept = levels.sort(std::span<const Instance>(instances), level_of, true);
  EXPECT_EQ(kept.data(), instances.data());
  draws.clear();
  levels.each([&](std::size_t level, std::size_t first, std::size_t count) {
    draws.push_back({level, first, count});
  });
  EXPECT_EQ(draws, (std::vector<std::array<std::size_t, 3>>{{0, 0, 5}}));
}

} // namespace
