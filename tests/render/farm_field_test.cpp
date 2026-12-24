#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <set>
#include <string>
#include <utility>

#include "render/cache/static_building_batch.h"
#include "render/cache/static_mesh_pack.h"
#include "render/entity/building_archetype_library.h"
#include "render/entity/farm_activity.h"
#include "render/entity/farm_field.h"
#include "render/entity/farm_meshes.h"

namespace {
using namespace Render::GL;

TEST(FarmFieldTest, GrowthKeepsRootsInTheirFurrowsAndOutOfClearings) {
  constexpr std::array gaps{FarmFieldClearing{{0.60F, 0, -0.60F}, 0.18F}};
  for (const bool along_x : {true, false}) {
    // Fill the plot up to the fence to exclude the wildflowers on its margins.
    const FarmFieldSpec spec{.half_x = 0.9F,
                             .half_z = 0.9F,
                             .rows = 15,
                             .stalks_per_row = 25,
                             .rows_along_x = along_x,
                             .worker_clearings = true,
                             .clearings = gaps};
    std::set<std::pair<float, float>> sprouts;
    float soil = 0.0F;
    for (int stage = 1; stage < k_farm_render_stage_count; ++stage) {
      SCOPED_TRACE(stage);
      BuildingArchetypeDesc desc("test_field");
      add_farm_field(desc, spec, FarmFieldPalette{}, stage);
      std::set<std::pair<float, float>> roots;
      for (const auto& part : desc.parts()) {
        if (part.mesh_source != FarmMesh::leaf) {
          continue;
        }
        const auto& base = part.point_a;
        if (stage == 1) {
          soil = base.y();
        } else if (base.y() > soil) {
          continue; // Flag leaf attached higher up the stem.
        }
        EXPECT_FALSE(farm_activity_clearing(base, along_x));
        const auto delta = base - gaps[0].center;
        EXPECT_GE(std::hypot(delta.x(), delta.z()), gaps[0].radius);
        roots.emplace(base.x(), base.z());
      }
      ASSERT_FALSE(roots.empty());
      if (stage == 1) {
        sprouts = roots;
      } else {
        EXPECT_EQ(roots, sprouts);
      }
    }
  }
}

TEST(FarmFieldTest, EarsGrowFromStemTipsAndTurnGoldAtHarvest) {
  for (int stage = 0; stage < k_farm_render_stage_count; ++stage) {
    SCOPED_TRACE(stage);
    BuildingArchetypeDesc desc("test_wheat");
    add_farm_field(desc, FarmFieldSpec{}, FarmFieldPalette{}, stage);
    std::set<std::array<float, 3>> tips;
    for (const auto& part : desc.parts()) {
      if (part.mesh_source == FarmMesh::stem) {
        const auto& p = part.point_b;
        tips.insert({p.x(), p.y(), p.z()});
      }
    }
    int ears = 0;
    QVector3D color;
    for (const auto& part : desc.parts()) {
      if (part.mesh_source == FarmMesh::ear) {
        const auto& p = part.point_a;
        EXPECT_TRUE(tips.contains({p.x(), p.y(), p.z()}));
        EXPECT_GT(part.point_b.y(), p.y());
        color += part.color;
        ++ears;
      }
    }
    if (stage < 3) {
      EXPECT_EQ(ears, 0);
    } else {
      ASSERT_GT(ears, 0);
      color /= static_cast<float>(ears);
      const bool golden = color.x() > color.y() * 1.15F && color.y() > color.z();
      EXPECT_EQ(golden, stage == 4);
    }
  }
}

TEST(FarmFieldTest, BothFarmsBakeOneBatchWithTallerCropsAtEachStage) {
  for (const auto* nation : {"roman", "carthage"}) {
    float previous_height = 0.0F;
    for (int stage = 0; stage < k_farm_render_stage_count; ++stage) {
      const auto name = std::string(nation) + "_farm_stage_" + std::to_string(stage);
      SCOPED_TRACE(name);
      const auto& set = building_archetype_set(name);
      for (const auto state :
           {BuildingState::Normal, BuildingState::Damaged, BuildingState::Destroyed}) {
        ASSERT_NE(set.for_state(state).merged_full, nullptr);
        const auto mesh =
            StaticMeshLibrary::instance().load(set.for_state(state).debug_name);
        ASSERT_NE(mesh, nullptr);
        EXPECT_FALSE(mesh->vertices.empty());
        float height = 0.0F;
        for (const auto& vertex : mesh->vertices) {
          // The wind shader must only pick up rooted plants.
          if (vertex.material[3] == k_building_material_plant &&
              vertex.tex_coord[0] == FarmMesh::k_flexible_u) {
            height = std::max(height, vertex.position[1]);
          }
        }
        if (state == BuildingState::Destroyed) {
          EXPECT_EQ(height, 0.0F);
        } else if (state == BuildingState::Normal) {
          EXPECT_GT(height, previous_height);
          previous_height = height;
        } else {
          EXPECT_GT(height, 0.0F);
        }
      }
    }
  }
}
} // namespace
