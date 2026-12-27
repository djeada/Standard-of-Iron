#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>
#include <vector>

#include "game/accessibility/motion_settings.h"
#include "game/core/component_core.h"
#include "game/core/component_gameplay.h"
#include "game/core/component_presentation.h"
#include "game/core/entity.h"
#include "game/core/wall_walk_geometry.h"
#include "game/map/map_definition.h"
#include "game/map/terrain.h"
#include "game/map/terrain_service.h"
#include "game/session/session_context.h"
#include "game/units/building_body.h"
#include "game/visuals/team_colors.h"
#include "render/cache/static_building_batch.h"
#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_collapse.h"
#include "render/entity/building_render_common.h"
#include "render/entity/registry.h"
#include "render/entity/wall_renderer.h"
#include "render/entity/wall_renderer_common.h"
#include "render/frame/entity_appearance.h"
#include "render/frame/render_archetype.h"
#include "render/frame/submitter.h"
#include "render/frame/world_view.h"
#include "render/geom/mesh.h"

namespace {

struct RecordedMesh {
  Render::GL::Mesh* mesh{nullptr};
  QMatrix4x4 model;
  QVector3D color{1.0F, 1.0F, 1.0F};
  int material_id{0};
};

class RecordingSubmitter final : public Render::GL::ISubmitter {
public:
  std::vector<RecordedMesh> meshes;
  QMatrix4x4 glow;

  void mesh(Render::GL::Mesh* mesh,
            const QMatrix4x4& model,
            const QVector3D& color,
            Render::GL::Texture*,
            float,
            int material_id) override {
    meshes.push_back({mesh, model, color, material_id});
  }

  void cylinder(
      const QVector3D&, const QVector3D&, float, const QVector3D&, float) override {}
  void ground_marker(const Render::GL::GroundMarkerCmd&) override {}
  void grid(const QMatrix4x4&, const QVector3D&, float, float, float) override {}
  void selection_smoke(const QMatrix4x4& model, const QVector3D&, float) override {
    glow = model;
  }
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

auto fake_mesh(int id) -> Render::GL::Mesh* {
  return reinterpret_cast<Render::GL::Mesh*>(static_cast<intptr_t>(id));
}

auto highest_point(const RecordingSubmitter& sink) -> float {
  float height = 0.0F;
  for (const auto& draw : sink.meshes) {
    for (const auto& vertex : draw.mesh->get_vertices()) {
      const auto& p = vertex.position;
      height = std::max(height, draw.model.map(QVector3D(p[0], p[1], p[2])).y());
    }
  }
  return height;
}

TEST(BuildingRenderCommon, SelectsNationVariantRendererKey) {
  using namespace Render::GL;

  EXPECT_EQ(building_renderer_key("roman", "home"), "troops/roman/home");
  EXPECT_EQ(building_renderer_key(Game::Systems::NationID::Carthage, "barracks"),
            "troops/carthage/barracks");
  EXPECT_EQ(canonicalize_building_renderer_key("barracks_roman"),
            "troops/roman/barracks");
  EXPECT_EQ(canonicalize_building_renderer_key("barracks_carthage"),
            "troops/carthage/barracks");
  EXPECT_EQ(resolve_building_renderer_key(
                "", "defense_tower", Game::Systems::NationID::RomanRepublic),
            "troops/roman/defense_tower");
  EXPECT_EQ(resolve_building_renderer_key(
                "barracks", "barracks", Game::Systems::NationID::Carthage),
            "troops/carthage/barracks");
  EXPECT_EQ(canonicalize_building_renderer_key("home"), "home");
  EXPECT_EQ(select_nation_variant_renderer_key(
                "roman", "carthage", Game::Systems::NationID::RomanRepublic),
            "roman");
  EXPECT_EQ(select_nation_variant_renderer_key(
                "roman", "carthage", Game::Systems::NationID::Carthage),
            "carthage");
}

TEST(BuildingRenderCommon, ResolvesBuildingStateFromUnitHealth) {
  using namespace Render::GL;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 0.0F, 0.0F);
  ASSERT_NE(unit, nullptr);

  DrawContext ctx;
  ctx.entity = &entity;

  unit->health = 85;
  EXPECT_EQ(resolve_building_state(ctx), BuildingState::Normal);

  unit->health = 50;
  EXPECT_EQ(resolve_building_state(ctx), BuildingState::Damaged);

  unit->health = 10;
  EXPECT_EQ(resolve_building_state(ctx), BuildingState::Destroyed);
}

TEST(BuildingRenderCommon, DamageMaterialTierPreservesSurfaceMaterial) {
  using namespace Render::GL;

  for (const int damage_tier : {10, 20}) {
    for (const int surface : {0, 1, 2, 3, 4}) {
      const int resolved = damage_material_id(surface, damage_tier);
      EXPECT_EQ(resolved % 10, surface);
      EXPECT_EQ(resolved / 10, damage_tier / 10);
    }
  }
}

TEST(BuildingRenderCommon, WallArchetypeSetDiffersPerState) {
  using namespace Render::GL;

  const WallArchetypeSet set = wall_archetype_set("roman_wall_variant");

  for (const BuildingArchetypeSet* set_for_variant : set.variants) {
    ASSERT_NE(set_for_variant, nullptr);
    const auto indices = [&](BuildingState state) {
      const auto& mesh = set_for_variant->for_state(state).merged_full;
      return mesh != nullptr ? mesh->levels[0].index_count : 0U;
    };
    EXPECT_GT(indices(BuildingState::Normal), 0U);
    EXPECT_NE(indices(BuildingState::Normal), indices(BuildingState::Damaged));
    EXPECT_NE(indices(BuildingState::Damaged), indices(BuildingState::Destroyed));
  }
}

TEST(BuildingRenderCommon, RegisteredVariantDispatcherRoutesByNation) {
  using namespace Render::GL;

  EntityRendererRegistry registry;
  int roman_calls = 0;
  int carthage_calls = 0;
  registry.register_renderer(
      "troops/roman/test_building",
      [&roman_calls](const DrawContext&, ISubmitter&) { ++roman_calls; });
  registry.register_renderer(
      "troops/carthage/test_building",
      [&carthage_calls](const DrawContext&, ISubmitter&) { ++carthage_calls; });
  register_nation_variant_renderer(registry,
                                   "test_building",
                                   "troops/roman/test_building",
                                   "troops/carthage/test_building");

  const auto dispatcher = registry.get("test_building");
  ASSERT_TRUE(static_cast<bool>(dispatcher));

  Engine::Core::StandaloneEntity entity_scratch(2);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 0.0F, 0.0F);
  ASSERT_NE(unit, nullptr);

  DrawContext ctx;
  ctx.entity = &entity;
  RecordingSubmitter submitter;

  unit->nation_id = Game::Systems::NationID::RomanRepublic;
  dispatcher(ctx, submitter);
  EXPECT_EQ(roman_calls, 1);
  EXPECT_EQ(carthage_calls, 0);

  unit->nation_id = Game::Systems::NationID::Carthage;
  dispatcher(ctx, submitter);
  EXPECT_EQ(roman_calls, 1);
  EXPECT_EQ(carthage_calls, 1);
}

TEST(BuildingRenderCommon, BuildingInstanceCarriesEntityAndDamageState) {
  using namespace Render::GL;

  RenderArchetypeBuilder builder("building_instance_forwarding");
  builder.add_mesh(fake_mesh(1), QMatrix4x4{}, QVector3D(1.0F, 0.0F, 0.0F));
  builder.add_mesh(fake_mesh(2), QMatrix4x4{}, QVector3D(0.0F, 1.0F, 0.0F));
  RenderArchetype archetype = std::move(builder).build();

  Engine::Core::StandaloneEntity entity_scratch(77);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 0.0F, 0.0F);
  ASSERT_NE(unit, nullptr);
  unit->health = 10;

  DrawContext ctx;
  ctx.entity = &entity;
  ctx.model.translate(3.0F, 0.0F, 0.0F);
  RecordingSubmitter submitter;
  submit_building_instance(submitter, ctx, archetype);

  ASSERT_EQ(submitter.meshes.size(), 2U);
  EXPECT_EQ(submitter.meshes[0].mesh, fake_mesh(1));
  EXPECT_EQ(submitter.meshes[1].mesh, fake_mesh(2));
  EXPECT_FLOAT_EQ(submitter.meshes[0].model(0, 3), 3.0F);
  EXPECT_EQ(submitter.meshes[0].material_id, 20);
}

TEST(BuildingRenderCommon, UpgradedHomesAddAStoreyAndKeepTheirOriginalArchitecture) {
  using namespace Render::GL;
  EntityRendererRegistry registry;
  register_building_renderer(
      registry, "roman", "home", [](const DrawContext&, ISubmitter&) {});
  register_building_renderer(
      registry, "carthage", "home", [](const DrawContext&, ISubmitter&) {});
  register_building_renderer(
      registry, "roman", "home_tenement", [](const DrawContext&, ISubmitter&) {});
  auto const draw = registry.get("troops/roman/home");
  ASSERT_TRUE(static_cast<bool>(draw));

  Engine::Core::StandaloneEntity house(103);
  auto* unit = house.entity().add_component<Engine::Core::UnitComponent>();
  unit->spawn_type = Game::Units::SpawnType::Home;
  DrawContext ctx;
  ctx.entity = &house.entity();
  ctx.distance_sq = 100.0F * 100.0F;
  ctx.model.rotate(73.0F, 0, 1, 0);
  ctx.model.scale(1.8F, 1.5F, 1.8F);
  RecordingSubmitter sink;
  draw(ctx, sink);
  EXPECT_TRUE(sink.meshes.empty());

  unit->building_upgraded = true;
  draw(ctx, sink);
  ASSERT_FALSE(sink.meshes.empty());
  // Two standards in the owner's colours, one across from the other.
  const QVector3D owner = Game::Visuals::team_colorForOwner(unit->owner_id);
  EXPECT_EQ(std::ranges::count_if(sink.meshes,
                                  [&](const auto& mesh) {
                                    return mesh.color == owner &&
                                           mesh.material_id % 10 ==
                                               k_building_material_cloth;
                                  }),
            2);
  const float roman_height = highest_point(sink);
  EXPECT_GT(roman_height, 4.2F);

  // Capture changes the owner while leaving the building's roof style intact.
  unit->nation_id = Game::Systems::NationID::RomanRepublic;
  sink.meshes.clear();
  registry.get("troops/carthage/home")(ctx, sink);
  EXPECT_GT(highest_point(sink), roman_height + 0.4F);
  sink.meshes.clear();
  registry.get("troops/roman/home_tenement")(ctx, sink);
  EXPECT_GT(highest_point(sink), roman_height + 0.8F);

  sink.meshes.clear();
  unit->health = unit->max_health / 2;
  draw(ctx, sink);
  ASSERT_FALSE(sink.meshes.empty());
  EXPECT_LT(highest_point(sink), roman_height);
  EXPECT_EQ(sink.meshes.front().material_id / 10, 1);

  sink.meshes.clear();
  unit->health = 0;
  draw(ctx, sink);
  EXPECT_TRUE(sink.meshes.empty());
}

TEST(BuildingRenderCommon, RoomsRiseBeforeTheRoofAndReducedMotionShowsTheResult) {
  using namespace Render::GL;
  namespace Motion = Game::Accessibility::MotionSettings;
  EntityRendererRegistry registry;
  register_building_renderer(
      registry, "roman", "home", [](const DrawContext&, ISubmitter&) {});
  const auto draw = registry.get("troops/roman/home");
  Engine::Core::StandaloneEntity house(104);
  auto* unit = house.entity().add_component<Engine::Core::UnitComponent>();
  unit->spawn_type = Game::Units::SpawnType::Home;
  unit->building_upgraded = true;
  auto* effect =
      house.entity().add_component<Engine::Core::ProductionCompletionComponent>();
  effect->style = Engine::Core::SpawnFlareStyle::Upgrade;
  DrawContext ctx;
  ctx.entity = &house.entity();
  const auto at = [&](float phase) {
    effect->remaining = effect->duration * (1.0F - phase);
    RecordingSubmitter sink;
    draw(ctx, sink);
    return highest_point(sink);
  };
  const bool reduced = Motion::reduced_motion();
  Motion::set_reduced_motion(false);
  EXPECT_FLOAT_EQ(at(0.0F), 0.0F);
  const float walls = at(0.35F);
  const float roofing = at(0.55F);
  const float complete = at(1.0F);
  EXPECT_GT(walls, 1.5F);
  EXPECT_LT(walls, roofing);
  EXPECT_LT(roofing, complete);
  Motion::set_reduced_motion(true);
  EXPECT_FLOAT_EQ(at(0.0F), complete);
  Motion::set_reduced_motion(reduced);
}

TEST(BuildingRenderCommon, TheGlowOfABuildingLiesOnTheHillsideItStandsOn) {
  Game::Map::TerrainFeature hill{};
  hill.type = Game::Map::TerrainType::Hill;
  hill.radius = 8.0F;
  hill.width = 16.0F;
  hill.depth = 16.0F;
  hill.height = 3.0F;
  Game::Map::MapDefinition map;
  map.grid.width = 28;
  map.grid.height = 28;
  map.grid.tile_size = 1.0F;
  map.biome.ground_irregularity_enabled = false;
  map.terrain.push_back(hill);
  Game::Session::SessionContext session;
  auto& terrain = session.terrain();
  terrain.initialize(map);
  QVector3D const site(6.0F, terrain.get_terrain_height(6.0F, 0.0F), 0.0F);
  ASSERT_GT(site.y(), 0.3F);
  ASSERT_LT(terrain.sample_ground_normal(site.x(), site.z()).y(), 0.98F);

  Render::GL::DrawContext ctx;
  ctx.world_view = Render::WorldView::of(session);
  ctx.model.translate(site);
  ctx.hovered = true;
  RecordingSubmitter sink;
  Render::GL::draw_building_selection_overlay(sink, ctx, {});

  // A flat glow cannot follow the round of a hill exactly.
  for (QVector3D const& rim : {QVector3D(0.4F, 0.0F, 0.0F),
                               QVector3D(-0.4F, 0.0F, 0.0F),
                               QVector3D(0.0F, 0.0F, 0.4F),
                               QVector3D(0.0F, 0.0F, -0.4F)}) {
    QVector3D const at = sink.glow.map(rim);
    EXPECT_NEAR(at.y(), terrain.get_terrain_height(at.x(), at.z()), 0.2F);
  }
}

TEST(BuildingRenderCommon, GateFramesAndGratesClearTheFullRoad) {
  using namespace Render::GL;
  using Engine::Core::GateComponent;
  constexpr auto& k_gate = Game::Systems::WallWalk::k_gatehouse;
  constexpr float k_tolerance = 0.001F;
  Engine::Core::StandaloneEntity entity(106);
  auto* unit = entity.entity().add_component<Engine::Core::UnitComponent>();
  unit->spawn_type = Game::Units::SpawnType::WallGate;
  unit->max_health = 100;
  auto* gate = entity.entity().add_component<GateComponent>();
  DrawContext ctx;
  ctx.entity = &entity.entity();
  ctx.model.scale(Game::Units::k_wall_gate_scale);
  EntityRendererRegistry registry;
  register_wall_renderer(registry);
  for (const auto* slug :
       {"roman", "carthage", "iberians", "roman_masonry", "carthage_masonry"}) {
    const auto render = registry.get(building_renderer_key(slug, "wall_gate"));
    ASSERT_TRUE(static_cast<bool>(render)) << slug;
    for (int health : {100, 50}) {
      unit->health = health;
      for (float open : {0.0F, GateComponent::k_passable_open_amount, 1.0F}) {
        gate->open_amount = open;
        RecordingSubmitter sink;
        render(ctx, sink);
        // A lintel can span the whole road with every corner outside it.
        float clearance = k_gate.tower_top;
        for (const auto& draw : sink.meshes) {
          auto bounds = empty_bounding_box();
          for (const auto& vertex : draw.mesh->get_vertices()) {
            const auto& p = vertex.position;
            bounds.expand(draw.model.map(QVector3D(p[0], p[1], p[2])));
          }
          if (bounds.min.x() < k_gate.passage_half - k_tolerance &&
              bounds.max.x() > -k_gate.passage_half + k_tolerance) {
            clearance = std::min(clearance, bounds.min.y());
          }
        }
        EXPECT_NEAR(clearance,
                    Game::Systems::WallWalk::portcullis_lift(k_gate, open),
                    k_tolerance)
            << slug << " health=" << health << " open=" << open;
      }
    }
  }
}

TEST(BuildingRenderCommon, ReinforcedGateTowersLeaveThePassageClear) {
  using namespace Render::GL;
  constexpr auto const& k_gate = Game::Systems::WallWalk::k_gatehouse;
  Engine::Core::StandaloneEntity gate(105);
  auto* unit = gate.entity().add_component<Engine::Core::UnitComponent>();
  unit->spawn_type = Game::Units::SpawnType::WallGate;
  unit->building_upgraded = true;
  DrawContext ctx;
  ctx.entity = &gate.entity();
  ctx.model.rotate(90.0F, 0, 1, 0);
  ctx.model.scale(Game::Units::k_wall_gate_scale);
  for (const auto* slug : {"roman", "carthage_masonry"}) {
    EntityRendererRegistry registry;
    register_building_renderer(
        registry, slug, "wall_gate", [](const DrawContext&, ISubmitter&) {});
    RecordingSubmitter sink;
    registry.get(building_renderer_key(slug, "wall_gate"))(ctx, sink);
    EXPECT_GT(highest_point(sink), 4.0F);
    for (const auto& draw : sink.meshes) {
      for (const auto& vertex : draw.mesh->get_vertices()) {
        const auto& p = vertex.position;
        const float z = draw.model.map(QVector3D(p[0], p[1], p[2])).z();
        const float y = draw.model.map(QVector3D(p[0], p[1], p[2])).y();
        // What hangs over the road hangs over an elephant and its flag.
        ASSERT_TRUE(std::abs(z) >= k_gate.passage_half || y >= k_gate.passage_top)
            << slug << " at " << z << ", " << y;
      }
    }
  }
}

TEST(BuildingRenderCommon, RegisterBuildingRendererUsesCanonicalKeyOnly) {
  using namespace Render::GL;

  EntityRendererRegistry registry;
  register_building_renderer(
      registry, "roman", "barracks", [](const DrawContext&, ISubmitter&) {});

  EXPECT_TRUE(static_cast<bool>(registry.get("troops/roman/barracks")));
  EXPECT_FALSE(static_cast<bool>(registry.get("barracks_roman")));
}

} // namespace

TEST(BuildingRenderCommon, SettledCollapseFragmentsRestOnTheirLowestCorner) {
  using namespace Render::GL;
  BuildingCollapse collapse;
  collapse.active = true;
  collapse.fall = 1.0F;
  collapse.elapsed = 10.0F;
  collapse.base = {2.0F, 0.3F, -4.0F};
  collapse.seed = 719U;
  RecordingSubmitter out;
  submit_building_collapse_rubble(out, collapse);
  ASSERT_FALSE(out.meshes.empty());
  for (auto const& draw : out.meshes) {
    float lowest = 1000.0F;
    for (auto const& vertex : draw.mesh->get_vertices()) {
      QVector3D const point = draw.model.map(
          QVector3D(vertex.position[0], vertex.position[1], vertex.position[2]));
      lowest = std::min(lowest, point.y());
    }
    EXPECT_NEAR(lowest, collapse.base.y(), 1.0e-5F);
  }
}
