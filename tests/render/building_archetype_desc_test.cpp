#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>
#include <set>
#include <string>
#include <vector>

#include "game/systems/nation_id.h"
#include "game/visuals/building_asset_key.h"
#include "render/entity/building_archetype_catalog.h"
#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_archetype_library.h"
#include "render/entity/building_decay.h"
#include "render/entity/building_ornaments.h"
#include "render/entity/home_renderer_common.h"
#include "render/entity/nations/iberians/wall_renderer.h"
#include "render/entity/nations/roman/home_renderer.h"
#include "render/frame/material_classification.h"
#include "render/frame/render_archetype.h"
#include "render/frame/submitter.h"
#include "render/geom/primitives.h"
#include "tools/building_preview/subjects.h"

namespace {

struct RecordedMesh {
  QVector3D color{1.0F, 1.0F, 1.0F};
};

class RecordingSubmitter final : public Render::GL::ISubmitter {
public:
  std::vector<RecordedMesh> meshes;

  void mesh(Render::GL::Mesh*,
            const QMatrix4x4&,
            const QVector3D& color,
            Render::GL::Texture*,
            float,
            int) override {
    meshes.push_back({color});
  }

  void cylinder(
      const QVector3D&, const QVector3D&, float, const QVector3D&, float) override {}
  void ground_marker(const Render::GL::GroundMarkerCmd&) override {}
  void grid(const QMatrix4x4&, const QVector3D&, float, float, float) override {}
  void selection_smoke(const QMatrix4x4&, const QVector3D&, float) override {}
  void healing_beam(const QVector3D&,
                    const QVector3D&,
                    const QVector3D&,
                    float,
                    float,
                    float,
                    float) override {}
  void healer_aura(const QVector3D&, const QVector3D&, float, float, float) override {}
  void combat_dust(const QVector3D&, const QVector3D&, float, float, float) override {}
  void stone_impact(const QVector3D&, const QVector3D&, float, float, float) override {}
  void mode_indicator(const QMatrix4x4&, int, const QVector3D&, float) override {}
};

TEST(BuildingArchetypeDesc, FiltersPartsByBuildingStateMask) {
  using namespace Render::GL;

  BuildingArchetypeDesc desc("state_filter_test");
  desc.add_box(QVector3D(0.0F, 0.0F, 0.0F),
               QVector3D(1.0F, 1.0F, 1.0F),
               QVector3D(1.0F, 0.0F, 0.0F));
  desc.add_box(QVector3D(1.0F, 0.0F, 0.0F),
               QVector3D(1.0F, 1.0F, 1.0F),
               QVector3D(0.0F, 1.0F, 0.0F),
               k_building_state_mask_intact);

  const RenderArchetype normal = build_building_archetype(desc, BuildingState::Normal);
  const RenderArchetype destroyed =
      build_building_archetype(desc, BuildingState::Destroyed);

  EXPECT_EQ(normal.lods[0].draws.size(), 2U);
  EXPECT_EQ(destroyed.lods[0].draws.size(), 1U);
}

TEST(BuildingArchetypeDesc, DistantMeshKeepsThinWallsAndTeamColors) {
  using namespace Render::GL;
  BuildingArchetypeDesc desc("distant");
  desc.add_box({}, {1.0F, 1.0F, 0.01F}, {1, 1, 1});
  desc.add_box({}, {0.01F, 0.01F, 0.01F}, {1, 1, 1});
  desc.add_palette_box({}, {0.01F, 0.01F, 0.01F}, 0);
  const auto full = build_building_archetype(desc, BuildingState::Normal);
  const auto distant = build_building_archetype(
      desc, BuildingState::Normal, RenderArchetypeLod::Minimal);
  EXPECT_EQ(full.lods[0].draws.size(), 3U);
  EXPECT_TRUE(full.lods[1].draws.empty());
  EXPECT_EQ(distant.lods[1].draws.size(), 2U);
}

TEST(BuildingArchetypeDesc, PreservesPaletteDrivenParts) {
  using namespace Render::GL;

  BuildingArchetypeDesc desc("palette_test");
  desc.add_palette_box(QVector3D(0.0F, 0.0F, 0.0F), QVector3D(1.0F, 1.0F, 1.0F), 0);

  RenderArchetype const archetype =
      build_building_archetype(desc, BuildingState::Normal);
  std::array<QVector3D, 1> palette{QVector3D(0.2F, 0.4F, 0.8F)};

  RenderInstance instance;
  instance.archetype = &archetype;
  instance.palette = palette;

  RecordingSubmitter submitter;
  submit_render_instance(submitter, instance);

  ASSERT_EQ(submitter.meshes.size(), 1U);
  EXPECT_EQ(submitter.meshes[0].color, palette[0]);
}

TEST(BuildingArchetypeDesc, TaperedPanelsRetainMaterialColorAndStateAtDistance) {
  using namespace Render::GL;
  BuildingArchetypeDesc desc("gable");
  desc.set_material(k_building_material_stone);
  desc.set_label("painted tympanum");
  desc.add_palette_tapered_box(
      {}, {0.4F, 0.04F, 0.02F}, {.top_x = 0.0F}, 1, k_building_state_mask_intact);

  ASSERT_EQ(desc.parts().size(), 1U);
  const auto& panel = desc.parts().front();
  EXPECT_EQ(panel.name, "painted tympanum");
  EXPECT_EQ(panel.taper.top_x, 0.0F);
  const auto model = build_building_archetype(
      desc, BuildingState::Damaged, RenderArchetypeLod::Minimal);
  ASSERT_EQ(model.lods[1].draws.size(), 1U);
  const auto& draw = model.lods[1].draws.front();
  EXPECT_EQ(draw.palette_slot, 1U);
  EXPECT_EQ(draw.material_id, k_building_material_stone);
  const auto ruin = build_building_archetype(desc, BuildingState::Destroyed);
  EXPECT_TRUE(ruin.lods[0].draws.empty());
}

TEST(BuildingPreview, CoversEveryBakedModelOnceAndKeepsDistantGeometry) {
  using namespace Render::GL;
  const auto subjects = BuildingPreview::catalog_subjects("");
  ASSERT_EQ(subjects.size(), building_archetype_catalog().size());
  std::set<std::string> names;
  for (const auto& subject : subjects) {
    SCOPED_TRACE(subject.name);
    ASSERT_NE(subject.source, nullptr);
    EXPECT_EQ(subject.source->name, subject.name);
    EXPECT_TRUE(names.insert(subject.name).second);
    EXPECT_FALSE(subject.kind().empty());
    for (const auto state :
         {BuildingState::Normal, BuildingState::Damaged, BuildingState::Destroyed}) {
      const auto model = build_building_archetype(
          subject.source->build(state), state, RenderArchetypeLod::Minimal);
      EXPECT_FALSE(model.lods[1].draws.empty());
    }
  }
}

TEST(BuildingPreview, KeepsStyledAndFactionSpecificSceneKeysDistinct) {
  const auto scenes = BuildingPreview::scene_subjects("");
  std::set<std::string> keys;
  for (const auto& subject : scenes) {
    EXPECT_TRUE(keys.insert(subject.renderer_key).second);
  }
  for (const auto& style : Game::Visuals::k_building_visual_styles) {
    const auto key =
        Game::Visuals::building_asset_key(style.nation_slug, style.building_type);
    const auto styled = style.style == "masonry"
                            ? Game::Visuals::apply_wall_style(key, style.style)
                            : key + "_" + std::string(style.style);
    EXPECT_TRUE(keys.contains(styled));
  }
  EXPECT_TRUE(keys.contains("troops/roman_masonry/wall_segment_corner"));
  EXPECT_TRUE(keys.contains("troops/iberians/wall_ladder"));
  EXPECT_TRUE(keys.contains("troops/iron_sepulcher/barracks"));
  const auto flag = std::string(Game::Visuals::k_cursed_gold_vein_flag_asset_key);
  EXPECT_TRUE(keys.contains(flag));
}

TEST(BuildingArchetypeDesc, BuildsPointedConePartsForTimberSilhouettes) {
  using namespace Render::GL;

  BuildingArchetypeDesc desc("cone_test");
  desc.add_cone(QVector3D(0.0F, 1.0F, 0.0F),
                QVector3D(0.0F, 1.5F, 0.0F),
                0.2F,
                QVector3D(0.3F, 0.2F, 0.1F));

  RenderArchetype const archetype =
      build_building_archetype(desc, BuildingState::Normal);

  ASSERT_EQ(archetype.lods[0].draws.size(), 1U);
  EXPECT_EQ(archetype.lods[0].draws[0].mesh, get_unit_cone());
}

TEST(BuildingArchetypeDesc, LibrarySetServesTheBakedMeshPerState) {
  using namespace Render::GL;

  const BuildingArchetypeSet& set = building_archetype_set("roman_home");
  for (const BuildingState state :
       {BuildingState::Normal, BuildingState::Damaged, BuildingState::Destroyed}) {
    const RenderArchetype& archetype = set.for_state(state);
    EXPECT_EQ(archetype.debug_name, building_mesh_key("roman_home", state));
    ASSERT_NE(archetype.merged_full, nullptr);
    EXPECT_TRUE(archetype.lods[0].draws.empty())
        << "the game keeps the baked mesh, not the parts";
  }
  const auto& home = set.for_state(BuildingState::Normal);
  ASSERT_NE(home.merged_minimal, nullptr);
  const auto size_of = [](const auto& mesh) {
    return mesh->levels[0].index_count;
  };
  EXPECT_LT(size_of(home.merged_minimal), size_of(home.merged_full));
  EXPECT_NE(size_of(home.merged_full),
            size_of(set.for_state(BuildingState::Destroyed).merged_full));
  EXPECT_EQ(&set, &building_archetype_set("roman_home"));
}

TEST(BuildingArchetypeDesc, EveryHomeVariantIsBakedForAllDamageStates) {
  using namespace Render::GL;
  int homes = 0;
  for (const auto& entry : building_archetype_catalog()) {
    if (!entry.name.starts_with("roman_home") &&
        !entry.name.starts_with("carthage_home")) {
      continue;
    }
    ++homes;
    const auto& set = building_archetype_set(entry.name);
    for (auto state :
         {BuildingState::Normal, BuildingState::Damaged, BuildingState::Destroyed}) {
      const auto& archetype = set.for_state(state);
      EXPECT_EQ(entry.build(state).name(), entry.name);
      EXPECT_EQ(archetype.debug_name, building_mesh_key(entry.name, state));
      ASSERT_NE(archetype.merged_full, nullptr) << archetype.debug_name;
      EXPECT_FALSE(archetype.merged_full->empty());
      EXPECT_TRUE(archetype.lods[0].draws.empty())
          << "variants must use the static building batch";
    }
  }
  EXPECT_EQ(homes, 2 * Render::GL::k_home_visual_variant_count);
}

TEST(BuildingArchetypeDesc, CarthaginianTerracePostsConnectTheRoofToItsShade) {
  using namespace Render::GL;
  int shades = 0;
  for (const auto& entry : building_archetype_catalog()) {
    if (!entry.name.starts_with("carthage_home")) {
      continue;
    }
    SCOPED_TRACE(entry.name);
    const auto home = entry.build(BuildingState::Normal);
    const auto& parts = home.parts();
    const auto held = [&](const QVector3D& tie) {
      return std::any_of(parts.begin(), parts.end(), [&](const auto& pole) {
        if (pole.name != "shade_posts" || pole.kind != BuildingPartKind::AxialMesh) {
          return false;
        }
        const QVector3D way = pole.point_b - pole.point_a;
        const float t = std::clamp(QVector3D::dotProduct(tie - pole.point_a, way) /
                                       way.lengthSquared(),
                                   0.0F,
                                   1.0F);
        const float away = (pole.point_a + (way * t) - tie).length();
        const bool from_below = pole.point_a.y() < tie.y() - 0.2F;
        const bool on_the_roof =
            std::any_of(parts.begin(), parts.end(), [&](const auto& part) {
              const auto delta = pole.point_a - part.point_a;
              return part.name == "terrace" &&
                     std::abs(delta.x()) <= part.point_b.x() + 0.001F &&
                     std::abs(delta.z()) <= part.point_b.z() + 0.001F &&
                     std::abs(delta.y()) <= part.point_b.y() + 0.03F;
            });
        return away < 0.02F && from_below && on_the_roof;
      });
    };
    for (const auto& part : parts) {
      if (part.name != "shade" || part.kind != BuildingPartKind::Cloth) {
        continue;
      }
      ++shades;
      for (const QVector3D& tie : building_sheet_ties(part.sheet)) {
        EXPECT_TRUE(held(tie + part.point_a)) << "the shade hangs in the air";
      }
    }
  }
  EXPECT_GT(shades, 1);
}

TEST(BuildingArchetypeDesc, HealthyStateKeepsAuthoredColors) {
  using namespace Render::GL;

  BuildingArchetypeDesc desc("healthy_color_test");
  const QVector3D authored(0.82F, 0.44F, 0.19F);
  desc.add_box(QVector3D(0.0F, 0.0F, 0.0F), QVector3D(1.0F, 1.0F, 1.0F), authored);

  const RenderArchetype archetype =
      build_building_archetype(desc, BuildingState::Normal);

  ASSERT_EQ(archetype.lods[0].draws.size(), 1U);
  EXPECT_EQ(archetype.lods[0].draws[0].color, authored);
}

TEST(BuildingArchetypeDesc, DecayDarkensAndDesaturatesEveryState) {
  using namespace Render::GL;

  const QVector3D authored(0.90F, 0.86F, 0.80F);
  const QVector3D damaged = decayed_color(authored, BuildingState::Damaged, 3);
  const QVector3D destroyed = decayed_color(authored, BuildingState::Destroyed, 3);

  const auto luma = [](const QVector3D& c) {
    return (0.299F * c.x()) + (0.587F * c.y()) + (0.114F * c.z());
  };
  const auto chroma = [](const QVector3D& c) {
    return std::max({c.x(), c.y(), c.z()}) - std::min({c.x(), c.y(), c.z()});
  };

  EXPECT_LT(luma(damaged), luma(authored));
  EXPECT_LT(luma(destroyed), luma(damaged));
  EXPECT_LE(chroma(destroyed), chroma(authored) + 1e-4F);
}

TEST(BuildingArchetypeDesc, RuinDressingOnlyAppearsOnDamagedStates) {
  using namespace Render::GL;

  BuildingArchetypeDesc desc("ruin_dressing_test");
  desc.add_box(QVector3D(0.0F, 0.5F, 0.0F),
               QVector3D(1.0F, 0.5F, 1.0F),
               QVector3D(0.8F, 0.8F, 0.8F));
  const std::size_t authored_parts = desc.parts().size();

  add_ruin_dressing(desc, RuinDressing{.extent = QVector3D(1.0F, 0.0F, 1.0F)});
  EXPECT_GT(desc.parts().size(), authored_parts);

  const RenderArchetype normal = build_building_archetype(desc, BuildingState::Normal);
  const RenderArchetype damaged =
      build_building_archetype(desc, BuildingState::Damaged);
  const RenderArchetype destroyed =
      build_building_archetype(desc, BuildingState::Destroyed);

  EXPECT_EQ(normal.lods[0].draws.size(), authored_parts);
  EXPECT_GT(damaged.lods[0].draws.size(), normal.lods[0].draws.size());
  EXPECT_GT(destroyed.lods[0].draws.size(), damaged.lods[0].draws.size());
}

TEST(BuildingArchetypeDesc, EveryAuthoredPartSurvivesAtAnyRange) {
  using namespace Render::GL;

  BuildingArchetypeDesc desc("lod_purge_test");
  desc.add_box(QVector3D(0.0F, 0.0F, 0.0F),
               QVector3D(1.0F, 1.0F, 1.0F),
               QVector3D(1.0F, 0.0F, 0.0F));
  desc.add_box(QVector3D(1.0F, 0.0F, 0.0F),
               QVector3D(1.0F, 1.0F, 1.0F),
               QVector3D(0.0F, 1.0F, 0.0F),
               BuildingStateMask::All);

  const RenderArchetype archetype =
      build_building_archetype(desc, BuildingState::Normal);

  EXPECT_EQ(archetype.lods[0].draws.size(), 2U);
  EXPECT_TRUE(archetype.lods[1].draws.empty());
  EXPECT_TRUE(std::isinf(archetype.lods[0].max_distance));
  EXPECT_EQ(select_render_archetype_lod(archetype, 10000.0F), RenderArchetypeLod::Full);
}

TEST(BuildingCulturalOrnaments, RomanAndPunicReliefsKeepDistinctProfiles) {
  using namespace Render::GL;

  BuildingArchetypeDesc roman("roman_aquila_test");
  add_roman_aquila_relief(roman,
                          QVector3D(0.0F, 1.0F, 0.0F),
                          BuildingFacadePlane::XY,
                          1.0F,
                          QVector3D(0.8F, 0.6F, 0.2F),
                          QVector3D(0.2F, 0.3F, 0.5F));
  BuildingArchetypeDesc punic("punic_tanit_test");
  add_punic_tanit_relief(punic,
                         QVector3D(0.0F, 1.0F, 0.0F),
                         BuildingFacadePlane::ZY,
                         1.0F,
                         QVector3D(0.7F, 0.5F, 0.2F),
                         QVector3D(0.3F, 0.2F, 0.2F));

  const RenderArchetype roman_archetype =
      build_building_archetype(roman, BuildingState::Normal);
  const RenderArchetype punic_archetype =
      build_building_archetype(punic, BuildingState::Normal);

  EXPECT_FALSE(roman_archetype.lods[0].draws.empty());
  EXPECT_FALSE(punic_archetype.lods[0].draws.empty());

  EXPECT_TRUE(roman_archetype.lods[1].draws.empty());
  EXPECT_TRUE(punic_archetype.lods[1].draws.empty());
  EXPECT_NE(roman_archetype.lods[0].draws.size(), punic_archetype.lods[0].draws.size());
  EXPECT_NE(roman_archetype.lods[0].draws[0].local_model,
            punic_archetype.lods[0].draws[0].local_model);
}

TEST(BuildingCulturalOrnaments, TheHornedCrownCarriesItsFullDetail) {
  using namespace Render::GL;

  BuildingArchetypeDesc punic("punic_horned_crown_test");
  add_punic_horned_crown(punic,
                         QVector3D(0.0F, 1.0F, 0.0F),
                         1.0F,
                         QVector3D(0.10F, 0.08F, 0.12F),
                         QVector3D(0.82F, 0.50F, 0.16F));
  const RenderArchetype archetype =
      build_building_archetype(punic, BuildingState::Normal);
  std::size_t corners = 0;
  for (const auto& draw : archetype.lods[0].draws) {
    corners += draw.mesh->get_vertices().size();
  }
  EXPECT_GE(corners, 200U) << "its horns and its disc are drawn as outlines";
}

} // namespace

TEST(BuildingArchetypeDesc, DressedBlocksKeepTheirPartCountAndAuthoredBounds) {
  using namespace Render::GL;
  BuildingArchetypeDesc desc("dressed_stone");
  QVector3D const center(0.3F, 0.8F, -0.2F);
  QVector3D const half(0.4F, 0.6F, 0.25F);
  desc.add_box(center, half, {0.84F, 0.82F, 0.74F});
  auto const archetype = build_building_archetype(desc, BuildingState::Normal);
  ASSERT_EQ(archetype.lods[0].draws.size(), 1U);
  auto const& draw = archetype.lods[0].draws[0];
  ASSERT_NE(draw.mesh, nullptr);
  EXPECT_NE(draw.mesh, get_unit_cube());
  EXPECT_EQ(draw.material_id, k_building_material_stone);
  QVector3D low(100, 100, 100), high(-100, -100, -100);
  for (auto const& vertex : draw.mesh->get_vertices()) {
    auto const p = draw.local_model.map(
        QVector3D(vertex.position[0], vertex.position[1], vertex.position[2]));
    for (int axis = 0; axis < 3; ++axis) {
      low[axis] = std::min(low[axis], p[axis]);
      high[axis] = std::max(high[axis], p[axis]);
    }
  }
  EXPECT_LT((low - (center - half)).length(), 1.0e-5F);
  EXPECT_LT((high - (center + half)).length(), 1.0e-5F);
  auto const& vertices = draw.mesh->get_vertices();
  auto const& indices = draw.mesh->get_indices();
  for (std::size_t i = 0; i < indices.size(); i += 3) {
    auto point = [&](std::size_t index) {
      auto const& v = vertices[indices[index]];
      return QVector3D(v.position[0], v.position[1], v.position[2]);
    };
    auto const cross =
        QVector3D::crossProduct(point(i + 1) - point(i), point(i + 2) - point(i));
    EXPECT_GT(cross.lengthSquared(), 1.0e-10F);
    auto const& n = vertices[indices[i]].normal;
    EXPECT_GT(QVector3D::dotProduct(cross, QVector3D(n[0], n[1], n[2])), 0.0F);
  }
}

TEST(BuildingArchetypeDesc, DamageDoesNotTurnMasonryIntoMetalOrCloth) {
  using namespace Render::GL;
  BuildingArchetypeDesc desc("material_identity");
  desc.add_box({}, {0.5F, 0.5F, 0.5F}, {0.84F, 0.82F, 0.74F});
  for (auto state :
       {BuildingState::Normal, BuildingState::Damaged, BuildingState::Destroyed}) {
    auto const archetype = build_building_archetype(desc, state);
    auto const& draw = archetype.lods[0].draws[0];
    EXPECT_EQ(Render::resolve_material_id(draw.material_id, draw.color),
              k_building_material_stone);
    EXPECT_EQ(Render::resolve_material_id(damage_material_id(draw.material_id, 20),
                                          draw.color),
              25);
  }
}

TEST(BuildingArchetypeDesc, IberianWallsAreStoneAndTheirTownStaysPunic) {
  using Game::Systems::NationID;
  EXPECT_EQ(Game::Visuals::building_asset_key(NationID::Iberians, "wall_segment"),
            "troops/iberians/wall_segment");
  EXPECT_EQ(Game::Visuals::building_asset_key(NationID::Iberians, "wall_gate"),
            "troops/iberians/wall_gate");
  EXPECT_EQ(Game::Visuals::building_asset_key(NationID::Iberians, "home"),
            "troops/carthage/home");
  EXPECT_TRUE(Render::GL::Iberians::wall_geometry().solid_masonry);

  const auto& catalog = Render::GL::building_archetype_catalog();
  for (const char* name : {"iberians_wall_variant_0", "iberians_wall_variant_gate"}) {
    const auto found = std::find_if(
        catalog.begin(), catalog.end(), [&](const auto& e) { return e.name == name; });
    ASSERT_NE(found, catalog.end()) << name;
    EXPECT_FALSE(found->build(Render::GL::BuildingState::Normal).parts().empty())
        << name;
  }
}

TEST(BuildingArchetypeDesc, AMasonryWallWalksOnStoneAndKeepsItsNationsLadder) {
  using namespace Render::GL;
  const auto timber = [](const std::string& name) {
    std::vector<QVector3D> colors;
    for (const auto& entry : building_archetype_catalog()) {
      if (entry.name != name) {
        continue;
      }
      const auto desc = entry.build(BuildingState::Normal);
      for (const auto& part : desc.parts()) {
        if (part.material_id == k_building_material_wood &&
            (part.states & BuildingStateMask::Normal) != BuildingStateMask::None) {
          colors.push_back(part.color);
        }
      }
    }
    return colors;
  };

  for (const std::string nation : {"roman", "carthage"}) {
    SCOPED_TRACE(nation);
    const auto palisade = timber(nation + "_wall_variant_ladder");
    ASSERT_FALSE(palisade.empty());
    EXPECT_EQ(timber(nation + "_masonry_wall_variant_ladder"), palisade);
    for (const auto* part : {"walk_span", "walk_landing"}) {
      SCOPED_TRACE(part);
      EXPECT_FALSE(timber(nation + "_wall_variant_" + part).empty());
      EXPECT_TRUE(timber(nation + "_masonry_wall_variant_" + part).empty());
    }
  }
}
