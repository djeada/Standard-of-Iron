#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <gtest/gtest.h>
#include <string>
#include <vector>

#include "render/entity/building_archetype_catalog.h"
#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_battlements.h"
#include "render/frame/render_archetype.h"
#include "render/geom/primitives.h"

namespace {

using namespace Render::GL;

constexpr float k_tolerance = 1.0e-4F;
const QVector3D k_stone{0.84F, 0.82F, 0.74F};
const Battlement::MerlonColors k_merlon{k_stone, k_stone * 1.05F};

auto world_points(const RenderArchetype& archetype) -> std::vector<QVector3D> {
  std::vector<QVector3D> points;
  for (const auto& draw : archetype.lods[0].draws) {
    if (draw.mesh == nullptr) {
      continue;
    }
    for (const auto& vertex : draw.mesh->get_vertices()) {
      points.push_back(draw.local_model.map(
          QVector3D(vertex.position[0], vertex.position[1], vertex.position[2])));
    }
  }
  return points;
}

struct Reach {
  float x{0.0F};
  float z{0.0F};
};

auto reach_at_height(const std::vector<QVector3D>& points,
                     const QVector3D& center,
                     float y) -> Reach {
  Reach reach;
  for (const QVector3D& point : points) {
    if (std::abs(point.y() - y) > k_tolerance) {
      continue;
    }
    reach.x = std::max(reach.x, std::abs(point.x() - center.x()));
    reach.z = std::max(reach.z, std::abs(point.z() - center.z()));
  }
  return reach;
}

auto top_of(const BuildingArchetypeDesc& desc) -> float {
  float top = -1000.0F;
  for (const QVector3D& point :
       world_points(build_building_archetype(desc, BuildingState::Normal))) {
    top = std::max(top, point.y());
  }
  return top;
}

auto catalog_desc(const std::string& name,
                  BuildingState state) -> BuildingArchetypeDesc {
  const auto& catalog = building_archetype_catalog();
  const auto found = std::find_if(
      catalog.begin(), catalog.end(), [&](const auto& e) { return e.name == name; });
  EXPECT_NE(found, catalog.end()) << name;
  return found != catalog.end() ? found->build(state) : BuildingArchetypeDesc(name);
}

// A rounded merlon is the only masonry cylinder a wall lays on its side. Wall
// masonry carries no material tag of its own; gatehouse masonry is tagged stone.
auto rounded_crowns(const BuildingArchetypeDesc& desc,
                    BuildingStateMask state) -> std::size_t {
  return static_cast<std::size_t>(
      std::count_if(desc.parts().begin(), desc.parts().end(), [&](const auto& part) {
        const bool masonry =
            part.material_id == 0 || part.material_id == k_building_material_stone;
        return part.kind == BuildingPartKind::Cylinder && masonry &&
               (part.states & state) != BuildingStateMask::None &&
               std::abs(part.point_a.y() - part.point_b.y()) < k_tolerance;
      }));
}

TEST(BuildingTaperedBox, LeansInFromItsFootToItsTop) {
  BuildingArchetypeDesc desc("battered_wall");
  const QVector3D center(0.3F, 0.8F, -0.2F);
  const QVector3D half(0.4F, 0.6F, 0.25F);
  desc.add_tapered_box(
      center, half, BuildingTaper{.top_x = 0.5F, .top_z = 0.75F}, k_stone);

  const auto archetype = build_building_archetype(desc, BuildingState::Normal);
  ASSERT_EQ(archetype.lods[0].draws.size(), 1U);
  const auto points = world_points(archetype);

  const Reach foot = reach_at_height(points, center, center.y() - half.y());
  EXPECT_NEAR(foot.x, half.x(), k_tolerance);
  EXPECT_NEAR(foot.z, half.z(), k_tolerance);
  const Reach top = reach_at_height(points, center, center.y() + half.y());
  EXPECT_NEAR(top.x, half.x() * 0.5F, k_tolerance);
  EXPECT_NEAR(top.z, half.z() * 0.75F, k_tolerance);
}

TEST(BuildingTaperedBox, EveryFaceLooksOutward) {
  BuildingArchetypeDesc desc("battered_wall");
  desc.add_tapered_box({},
                       {0.5F, 0.5F, 0.5F},
                       BuildingTaper{.bottom_x = 0.75F, .top_x = 0.5F, .top_z = 0.25F},
                       k_stone);

  const auto archetype = build_building_archetype(desc, BuildingState::Normal);
  ASSERT_EQ(archetype.lods[0].draws.size(), 1U);
  const auto& mesh = *archetype.lods[0].draws[0].mesh;
  const auto& vertices = mesh.get_vertices();
  const auto& indices = mesh.get_indices();
  ASSERT_EQ(indices.size(), 36U);
  for (std::size_t i = 0; i < indices.size(); i += 3) {
    const auto point = [&](std::size_t index) {
      const auto& v = vertices[indices[index]];
      return QVector3D(v.position[0], v.position[1], v.position[2]);
    };
    const QVector3D cross =
        QVector3D::crossProduct(point(i + 1) - point(i), point(i + 2) - point(i));
    EXPECT_GT(cross.lengthSquared(), 1.0e-10F);
    const auto& n = vertices[indices[i]].normal;
    EXPECT_GT(QVector3D::dotProduct(cross, QVector3D(n[0], n[1], n[2])), 0.0F);
    EXPECT_GT(QVector3D::dotProduct(cross, point(i) + point(i + 1) + point(i + 2)),
              0.0F);
  }
}

TEST(BuildingTaperedBox, ATopWithNoDepthClosesIntoARidge) {
  BuildingArchetypeDesc desc("gable");
  const QVector3D center(0.0F, 1.0F, 0.0F);
  const QVector3D half(0.8F, 0.3F, 0.5F);
  desc.add_tapered_box(center, half, BuildingTaper{.top_z = 0.0F}, k_stone);

  const auto archetype = build_building_archetype(desc, BuildingState::Normal);
  ASSERT_EQ(archetype.lods[0].draws.size(), 1U);
  const Reach ridge =
      reach_at_height(world_points(archetype), center, center.y() + half.y());
  EXPECT_NEAR(ridge.x, half.x(), k_tolerance);
  EXPECT_NEAR(ridge.z, 0.0F, k_tolerance);

  // A floor, two slopes and a triangle at each end; the top face is gone.
  EXPECT_EQ(archetype.lods[0].draws[0].mesh->get_indices().size(), 24U);
}

TEST(Battlements, EveryCrenelStyleRisesToTheSameHeight) {
  const QVector3D foot(1.0F, 2.0F, -1.0F);
  const QVector3D half(0.16F, 0.0F, 0.08F);
  constexpr float k_height = 0.30F;

  BuildingArchetypeDesc plain("plain");
  Battlement::add_merlon(
      plain, Battlement::Crenel::Plain, foot, half, k_height, k_merlon);
  ASSERT_EQ(plain.parts().size(), 1U);
  EXPECT_NEAR(top_of(plain), foot.y() + k_height, k_tolerance);

  BuildingArchetypeDesc capped("capped");
  Battlement::add_merlon(
      capped, Battlement::Crenel::Capped, foot, half, k_height, k_merlon);
  ASSERT_EQ(capped.parts().size(), 2U);
  EXPECT_NEAR(top_of(capped), foot.y() + k_height, k_tolerance);
  // The capstone stands proud of the body on every side.
  EXPECT_GT(capped.parts()[1].point_b.x(), capped.parts()[0].point_b.x());
  EXPECT_GT(capped.parts()[1].point_b.z(), capped.parts()[0].point_b.z());

  BuildingArchetypeDesc rounded("rounded");
  Battlement::add_merlon(
      rounded, Battlement::Crenel::Rounded, foot, half, k_height, k_merlon);
  ASSERT_EQ(rounded.parts().size(), 2U);
  const auto& crown = rounded.parts()[1];
  ASSERT_EQ(crown.kind, BuildingPartKind::Cylinder);
  EXPECT_NEAR(crown.point_a.y() + crown.radius, foot.y() + k_height, k_tolerance);
  EXPECT_NEAR(crown.radius, half.x(), k_tolerance);
  // The roll lies through the wall, so the merlon shows a round head from outside.
  EXPECT_NEAR(
      std::abs(crown.point_b.z() - crown.point_a.z()), 2.0F * half.z(), k_tolerance);
  EXPECT_NEAR(crown.point_a.x(), crown.point_b.x(), k_tolerance);
}

TEST(Battlements, ARoundedMerlonTurnsWithItsWall) {
  BuildingArchetypeDesc desc("rounded_along_z");
  Battlement::add_merlon(desc,
                         Battlement::Crenel::Rounded,
                         {},
                         {0.08F, 0.0F, 0.16F},
                         0.30F,
                         k_merlon,
                         BuildingStateMask::All,
                         true);
  ASSERT_EQ(desc.parts().size(), 2U);
  const auto& crown = desc.parts()[1];
  EXPECT_NEAR(crown.radius, 0.16F, k_tolerance);
  EXPECT_NEAR(std::abs(crown.point_b.x() - crown.point_a.x()), 0.16F, k_tolerance);
  EXPECT_NEAR(crown.point_a.z(), crown.point_b.z(), k_tolerance);
}

TEST(Battlements, AParapetRingsItsRoofAndStaysOnIt) {
  const Battlement::Parapet parapet{.center = QVector3D(0.5F, 3.0F, -0.5F),
                                    .half_x = 1.0F,
                                    .half_z = 0.8F,
                                    .per_x = 2,
                                    .per_z = 1,
                                    .colors = k_merlon};
  BuildingArchetypeDesc desc("parapet");
  Battlement::add_parapet(desc, Battlement::Crenel::Plain, parapet);

  // Four breastwork runs, four corner merlons and two per side pair.
  constexpr std::size_t k_breastwork = 4U;
  constexpr std::size_t k_merlons = 4U + (2U * 2U) + (2U * 1U);
  EXPECT_EQ(desc.parts().size(), k_breastwork + k_merlons);

  float reach_x = 0.0F;
  float reach_z = 0.0F;
  float floor = 1000.0F;
  for (const QVector3D& point :
       world_points(build_building_archetype(desc, BuildingState::Normal))) {
    reach_x = std::max(reach_x, std::abs(point.x() - parapet.center.x()));
    reach_z = std::max(reach_z, std::abs(point.z() - parapet.center.z()));
    floor = std::min(floor, point.y());
  }
  EXPECT_NEAR(reach_x, parapet.half_x, k_tolerance);
  EXPECT_NEAR(reach_z, parapet.half_z, k_tolerance);
  EXPECT_NEAR(floor, parapet.center.y(), k_tolerance);
  EXPECT_NEAR(top_of(desc),
              parapet.center.y() + parapet.breast_height + parapet.merlon_height,
              k_tolerance);

  Battlement::Parapet broken = parapet;
  broken.fallen = 0b101U;
  BuildingArchetypeDesc ruined("broken_parapet");
  Battlement::add_parapet(ruined, Battlement::Crenel::Plain, broken);
  EXPECT_EQ(ruined.parts().size(), k_breastwork + k_merlons - 2U);
}

TEST(Battlements, AGorgeCorniceFlaresOutAsItRises) {
  const QVector3D foot(0.0F, 2.0F, 0.0F);
  constexpr float k_half_x = 1.0F;
  constexpr float k_half_z = 0.6F;
  constexpr float k_height = 0.30F;
  constexpr float k_flare = 0.16F;
  BuildingArchetypeDesc desc("gorge");
  Battlement::add_cavetto_cornice(
      desc, foot, k_half_x, k_half_z, k_height, k_flare, k_stone, k_stone * 1.05F);

  ASSERT_EQ(desc.parts().size(), 3U);
  const auto& throat = desc.parts()[1];
  ASSERT_EQ(throat.kind, BuildingPartKind::TaperedBox);
  EXPECT_LT(throat.taper.bottom_x, throat.taper.top_x);
  EXPECT_LT(throat.taper.bottom_z, throat.taper.top_z);

  const auto points =
      world_points(build_building_archetype(desc, BuildingState::Normal));
  const Reach crown = reach_at_height(points, foot, foot.y() + k_height);
  EXPECT_GT(crown.x, k_half_x + k_flare);
  EXPECT_GT(crown.z, k_half_z + k_flare);
  const Reach base = reach_at_height(points, foot, foot.y());
  EXPECT_LT(base.x, k_half_x + (k_flare * 0.5F));
  EXPECT_LT(base.z, k_half_z + (k_flare * 0.5F));
  EXPECT_NEAR(top_of(desc), foot.y() + k_height, k_tolerance);
}

TEST(Battlements, ABatteredBlockStandsOnItsFootAndLeansIn) {
  const QVector3D foot(0.0F, 0.5F, 0.0F);
  BuildingArchetypeDesc desc("pylon");
  Battlement::add_battered_block(desc, foot, 1.0F, 0.5F, 2.0F, 0.125F, k_stone);

  const auto points =
      world_points(build_building_archetype(desc, BuildingState::Normal));
  const Reach base = reach_at_height(points, foot, foot.y());
  EXPECT_NEAR(base.x, 1.0F, k_tolerance);
  EXPECT_NEAR(base.z, 0.5F, k_tolerance);
  const Reach top = reach_at_height(points, foot, foot.y() + 2.0F);
  EXPECT_NEAR(top.x, 0.875F, k_tolerance);
  EXPECT_NEAR(top.z, 0.375F, k_tolerance);
}

TEST(Battlements, CarthageRoundsItsStoneMerlonsAndRomeSquaresThem) {
  constexpr const char* k_straight = "_masonry_wall_variant_2";
  const auto roman =
      catalog_desc(std::string("roman") + k_straight, BuildingState::Normal);
  const auto punic =
      catalog_desc(std::string("carthage") + k_straight, BuildingState::Normal);
  EXPECT_EQ(rounded_crowns(roman, BuildingStateMask::Normal), 0U);
  EXPECT_GT(rounded_crowns(punic, BuildingStateMask::Normal), 0U);

  const auto roman_gate =
      catalog_desc("roman_masonry_wall_variant_gate", BuildingState::Normal);
  const auto punic_gate =
      catalog_desc("carthage_masonry_wall_variant_gate", BuildingState::Normal);
  EXPECT_EQ(rounded_crowns(roman_gate, BuildingStateMask::Normal), 0U);
  EXPECT_GT(rounded_crowns(punic_gate, BuildingStateMask::Normal),
            rounded_crowns(punic, BuildingStateMask::Normal));
}

TEST(Battlements, ADamagedStoneWallLosesSomeMerlonsAndKeepsOthers) {
  for (const char* variant : {"0", "1", "2", "3", "4", "5"}) {
    SCOPED_TRACE(variant);
    const auto wall = catalog_desc(
        std::string("carthage_masonry_wall_variant_") + variant, BuildingState::Normal);
    const std::size_t whole = rounded_crowns(wall, BuildingStateMask::Normal);
    const std::size_t damaged = rounded_crowns(wall, BuildingStateMask::Damaged);
    EXPECT_GT(whole, 0U);
    EXPECT_LE(damaged, whole);
    EXPECT_EQ(rounded_crowns(wall, BuildingStateMask::Destroyed), 0U);
  }
  const auto straight =
      catalog_desc("carthage_masonry_wall_variant_2", BuildingState::Normal);
  const std::size_t damaged = rounded_crowns(straight, BuildingStateMask::Damaged);
  EXPECT_GT(damaged, 0U);
  EXPECT_LT(damaged, rounded_crowns(straight, BuildingStateMask::Normal));
}

} // namespace
