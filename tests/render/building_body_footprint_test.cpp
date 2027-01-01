#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <limits>
#include <string>
#include <vector>

#include "game/core/component_core.h"
#include "game/core/entity.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/default_content.h"
#include "game/systems/nation_registry.h"
#include "game/units/building_body.h"
#include "game/units/building_spawn_setup.h"
#include "game/visuals/building_asset_key.h"
#include "render/entity/building_archetype_catalog.h"
#include "render/entity/building_drawn_reach.h"
#include "render/entity/home_renderer_common.h"
#include "render/entity/registry.h"
#include "render/frame/submitter.h"
#include "render/geom/mesh.h"

namespace {

struct PlanarBounds {
  float min_x{std::numeric_limits<float>::max()};
  float max_x{std::numeric_limits<float>::lowest()};
  float min_z{std::numeric_limits<float>::max()};
  float max_z{std::numeric_limits<float>::lowest()};

  void include(const QVector3D& point) {
    min_x = std::min(min_x, point.x());
    max_x = std::max(max_x, point.x());
    min_z = std::min(min_z, point.z());
    max_z = std::max(max_z, point.z());
  }

  [[nodiscard]] auto valid() const -> bool { return max_x >= min_x; }
  [[nodiscard]] auto span_x() const -> float { return max_x - min_x; }
  [[nodiscard]] auto span_z() const -> float { return max_z - min_z; }
  [[nodiscard]] auto center_x() const -> float { return (min_x + max_x) * 0.5F; }
  [[nodiscard]] auto center_z() const -> float { return (min_z + max_z) * 0.5F; }
};

class BoundsSubmitter final : public Render::GL::ISubmitter {
public:
  PlanarBounds bounds;
  QVector3D scale{1.0F, 1.0F, 1.0F};
  float reach_squared{0.0F};
  bool skip_yard{false};
  static constexpr float k_knee_height = 0.32F;
  static constexpr float k_plinth_reach = 1.19F;

  static auto outside_structure(const QVector3D& point) -> bool {
    return std::abs(point.x()) > k_plinth_reach || std::abs(point.z()) > k_plinth_reach;
  }

  void mesh(Render::GL::Mesh* mesh,
            const QMatrix4x4& model,
            const QVector3D&,
            Render::GL::Texture*,
            float,
            int) override {
    if (mesh == nullptr) {
      return;
    }
    // Commit the mesh only after we know whether it belongs to the yard.
    auto next_bounds = bounds;
    float max_squared = reach_squared;
    float top = std::numeric_limits<float>::lowest();
    bool outside = false;
    for (const auto& vertex : mesh->get_vertices()) {
      const auto point = model.map(
          QVector3D(vertex.position[0], vertex.position[1], vertex.position[2]));
      if (skip_yard) {
        top = std::max(top, point.y());
        outside = outside || outside_structure(point);
      }
      next_bounds.include(point);
      max_squared = std::max(max_squared, (point * scale).lengthSquared());
    }
    if (skip_yard && top < k_knee_height && outside) {
      return;
    }
    bounds = next_bounds;
    reach_squared = max_squared;
  }

  void cylinder(const QVector3D& from,
                const QVector3D& to,
                float,
                const QVector3D&,
                float) override {
    if (skip_yard && std::max(from.y(), to.y()) < k_knee_height &&
        (outside_structure(from) || outside_structure(to))) {
      return;
    }
    bounds.include(from);
    bounds.include(to);
  }

  void ground_marker(const Render::GL::GroundMarkerCmd&) override {}
  void grid(const QMatrix4x4&, const QVector3D&, float, float, float) override {}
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

class BuildingBodyFootprintTest : public ::testing::Test {
protected:
  void SetUp() override {
    auto& nations = Game::Systems::NationRegistry::instance();
    nations.clear();
    Game::Systems::initialize_default_content(nations);
    Render::GL::register_built_in_entity_renderers(registry);
  }

  [[nodiscard]] auto measure(const std::string& nation,
                             const std::string& renderer_key,
                             std::uint32_t entity_id = 1,
                             QVector3D placed_at = {}) -> PlanarBounds {
    BoundsSubmitter submitter;
    submitter.skip_yard = renderer_key == "home";
    return measure(submitter, nation, renderer_key, entity_id, placed_at);
  }

  [[nodiscard]] auto measure(BoundsSubmitter& submitter,
                             const std::string& nation,
                             const std::string& renderer_key,
                             std::uint32_t entity_id,
                             QVector3D placed_at) -> PlanarBounds {
    Render::GL::RenderFunc const func =
        registry.get("troops/" + nation + "/" + renderer_key);
    if (!func) {
      return {};
    }

    Engine::Core::StandaloneEntity entity_scratch(entity_id);
    Engine::Core::Entity& entity = entity_scratch.entity();
    entity.add_component<Engine::Core::RenderableComponent>();
    auto* transform = entity.add_component<Engine::Core::TransformComponent>();
    transform->position.x = placed_at.x();
    transform->position.z = placed_at.z();
    auto* unit = entity.add_component<Engine::Core::UnitComponent>();
    if (unit != nullptr) {
      unit->owner_id = 1;
      unit->health = unit->max_health;
      unit->nation_id = (nation == "carthage") ? Game::Systems::NationID::Carthage
                                               : Game::Systems::NationID::RomanRepublic;
    }

    Render::GL::DrawContext ctx;
    ctx.entity = &entity;
    ctx.resources = nullptr;
    ctx.model = QMatrix4x4{};

    func(ctx, submitter);
    return to_world_metres(submitter.bounds, renderer_key);
  }

  [[nodiscard]] static auto
  to_world_metres(PlanarBounds bounds,
                  const std::string& building_type) -> PlanarBounds {
    if (!bounds.valid()) {
      return bounds;
    }
    const QVector3D scale = Game::Units::building_transform_scale(building_type);
    bounds.min_x *= scale.x();
    bounds.max_x *= scale.x();
    bounds.min_z *= scale.z();
    bounds.max_z *= scale.z();
    return bounds;
  }

  Render::GL::EntityRendererRegistry registry;
};

struct BodyCase {
  const char* collision_type;
  const char* renderer_key;
};

TEST_F(BuildingBodyFootprintTest, RegisteredBodyCoversTheDrawnBuilding) {
  const std::vector<BodyCase> cases = {
      {"home", "home"},
      {"marketplace", "marketplace"},
      {"temple", "temple"},
      {"defense_tower", "defense_tower"},
  };

  for (const auto& entry : cases) {
    for (const char* nation : {"roman", "carthage"}) {
      const auto drawn = measure(nation, entry.renderer_key);
      if (!drawn.valid()) {
        continue;
      }

      const auto body = Game::Systems::BuildingCollisionRegistry::get_building_body(
          entry.collision_type);
      const float padding_limit =
          0.35F * Game::Units::building_transform_scale(entry.collision_type).x();

      EXPECT_GE(body.width + 0.02F, drawn.span_x())
          << nation << "/" << entry.collision_type << ": the commander's collider is "
          << body.width << " m wide but the building is drawn " << drawn.span_x()
          << " m wide, so he can walk into the wall";
      EXPECT_GE(body.depth + 0.02F, drawn.span_z())
          << nation << "/" << entry.collision_type << ": the commander's collider is "
          << body.depth << " m deep but the building is drawn " << drawn.span_z()
          << " m deep";

      EXPECT_LE(body.width, drawn.span_x() + padding_limit)
          << nation << "/" << entry.collision_type
          << ": the collider is padded well past the drawn wall; that padding "
             "belongs to the navigation footprint, not the body";
      EXPECT_LE(body.depth, drawn.span_z() + padding_limit)
          << nation << "/" << entry.collision_type
          << ": the collider is padded well past the drawn wall";

      EXPECT_NEAR(body.offset_x, drawn.center_x(), 0.20F)
          << nation << "/" << entry.collision_type
          << ": the collider is not centred on the building that is drawn";
      EXPECT_NEAR(body.offset_z, drawn.center_z(), 0.20F)
          << nation << "/" << entry.collision_type
          << ": the collider is not centred on the building that is drawn";
    }
  }
}

TEST_F(BuildingBodyFootprintTest, NoBuildingIsDrawnPastTheSphereThatCullsIt) {
  using Game::Units::SpawnType;
  struct Drawn {
    SpawnType type;
    const char* renderer_key;
  };
  constexpr std::array<Drawn, 15> k_drawn{
      {{SpawnType::Home, "home"},
       {SpawnType::Home, "home_tenement"},
       {SpawnType::Marketplace, "marketplace"},
       {SpawnType::Marketplace, "marketplace_portico"},
       {SpawnType::Marketplace, "marketplace_basilica"},
       {SpawnType::Marketplace, "marketplace_dock"},
       {SpawnType::Marketplace, "marketplace_stalls"},
       {SpawnType::Marketplace, "marketplace_fountain"},
       {SpawnType::Temple, "temple"},
       {SpawnType::Farm, "farm"},
       {SpawnType::DefenseTower, "defense_tower"},
       {SpawnType::WallSegment, "wall_segment"},
       {SpawnType::WallGate, "wall_gate"},
       {SpawnType::ElephantStables, "elephant_stables"},
       {SpawnType::MercenaryCamp, "mercenary_camp"}}};
  for (const char* nation : {"roman", "carthage"}) {
    for (const Drawn& drawn : k_drawn) {
      BoundsSubmitter submitter;
      submitter.scale = Game::Units::building_transform_scale(
          Game::Units::spawn_type_name(drawn.type));
      for (std::uint32_t lot = 1; lot <= 40; ++lot) {
        (void)measure(
            submitter,
            nation,
            drawn.renderer_key,
            lot,
            QVector3D(5.5F * static_cast<float>(lot), 0.0F, static_cast<float>(lot)));
      }
      const float reach = std::sqrt(submitter.reach_squared);
      ASSERT_GT(reach, 0.0F) << nation << " " << drawn.renderer_key;
      EXPECT_LE(reach, Render::GL::building_drawn_reach(drawn.type))
          << nation << " " << drawn.renderer_key
          << ": its far edge would vanish while still on screen";
    }
  }
}

TEST_F(BuildingBodyFootprintTest, CityLandmarkCullingCoversTheStyledMesh) {
  using Game::Systems::NationID;
  using Game::Units::SpawnType;
  struct Landmark {
    NationID nation;
    SpawnType type;
    const char* style;
  };
  constexpr std::array<Landmark, 12> k_landmarks{{
      {NationID::RomanRepublic, SpawnType::Marketplace, "curia_julia"},
      {NationID::RomanRepublic, SpawnType::Marketplace, "pantheon"},
      {NationID::RomanRepublic, SpawnType::Marketplace, "trajan_column"},
      {NationID::RomanRepublic, SpawnType::Marketplace, "triumphal_arch"},
      {NationID::RomanRepublic, SpawnType::Marketplace, "colosseum"},
      {NationID::RomanRepublic, SpawnType::Marketplace, "colosseum_left"},
      {NationID::RomanRepublic, SpawnType::Marketplace, "colosseum_right"},
      {NationID::RomanRepublic, SpawnType::Marketplace, "colosseum_turn"},
      {NationID::RomanRepublic, SpawnType::Marketplace, "colosseum_turn_left"},
      {NationID::RomanRepublic, SpawnType::Marketplace, "colosseum_turn_right"},
      {NationID::Carthage, SpawnType::Marketplace, "byrsa_palace"},
      {NationID::Carthage, SpawnType::Temple, "admiralty"},
  }};
  for (const auto& landmark : k_landmarks) {
    SCOPED_TRACE(landmark.style);
    const auto type = Game::Units::spawn_type_name(landmark.type);
    const auto key = Game::Visuals::styled_building_type(type, landmark.style);
    const auto renderer =
        Game::Visuals::styled_building_asset_key(landmark.nation, type, landmark.style);
    ASSERT_EQ(renderer, Game::Visuals::building_asset_key(landmark.nation, key));

    BoundsSubmitter submitter;
    submitter.scale = Game::Units::building_transform_scale(type);
    const std::string nation(Game::Visuals::nation_asset_slug(landmark.nation));
    ASSERT_TRUE(measure(submitter, nation, key, 1U, {}).valid());
    const float reach = std::sqrt(submitter.reach_squared);
    EXPECT_GT(reach, Render::GL::building_drawn_reach(landmark.type));
    EXPECT_LE(reach, Render::GL::building_drawn_reach(landmark.type, renderer));
  }
}

TEST_F(BuildingBodyFootprintTest, TheNavigationFootprintIsNotTheBody) {
  for (const char* type : {"home", "marketplace", "temple"}) {
    const auto nav = Game::Systems::BuildingCollisionRegistry::get_building_size(type);
    const auto body = Game::Systems::BuildingCollisionRegistry::get_building_body(type);

    EXPECT_LT(body.width, nav.width)
        << type
        << ": the navigation footprint keeps whole formations clear of a "
           "structure and is deliberately larger than the building. If these "
           "ever match, one of the two tables has been edited by mistake.";
    EXPECT_LT(body.depth, nav.depth) << type;
  }
}

TEST_F(BuildingBodyFootprintTest, HouseVariationKeepsTheExistingCollisionFootprint) {
  std::array<bool, Render::GL::k_home_visual_variant_count> seen{};
  const auto body = Game::Systems::BuildingCollisionRegistry::get_building_body("home");
  for (std::uint32_t id = 1; id <= 96; ++id) {
    const QVector3D placed_at(
        static_cast<float>(id) * 5.0F, 0.0F, static_cast<float>(id % 7) * 3.5F);
    const auto variant = Render::GL::home_visual_variant(
        Render::GL::home_placement_seed(placed_at.x(), placed_at.z(), id));
    ASSERT_GE(variant, 0);
    ASSERT_LT(variant, static_cast<int>(seen.size()));
    if (seen[variant]) {
      continue;
    }
    seen[variant] = true;
    for (const char* nation : {"roman", "carthage"}) {
      const auto drawn = measure(nation, "home", id, placed_at);
      ASSERT_TRUE(drawn.valid());
      EXPECT_LE(drawn.span_x(), body.width + 0.02F) << nation << " variant " << variant;
      EXPECT_LE(drawn.span_z(), body.depth + 0.02F) << nation << " variant " << variant;
      EXPECT_NEAR(drawn.center_x(), body.offset_x, 0.20F);
      EXPECT_NEAR(drawn.center_z(), body.offset_z, 0.20F);
    }
  }
  EXPECT_TRUE(std::all_of(seen.begin(), seen.end(), [](bool value) { return value; }));
}

TEST(HomeStreetVariation, NeighbouringHousesRarelyRepeatTheSameVariant) {
  for (const float pitch : {4.6F, 5.0F, 5.5F, 6.0F}) {
    int repeats = 0;
    int pairs = 0;
    std::array<int, Render::GL::k_home_visual_variant_count> used{};
    for (const float offset : {0.37F, 1.9F, 3.3F}) {
      for (const bool along_x : {true, false}) {
        int previous = -1;
        for (int lot = -15; lot <= 15; ++lot) {
          const float along = static_cast<float>(lot) * pitch + offset;
          const float x = along_x ? along : 6.0F + offset;
          const float z = along_x ? -3.5F + offset : along;
          const int variant = Render::GL::home_visual_variant(
              Render::GL::home_placement_seed(x, z, 1U));
          if (previous >= 0) {
            ++pairs;
            repeats += variant == previous ? 1 : 0;
          }
          previous = variant;
          ++used[static_cast<std::size_t>(variant)];
        }
      }
    }
    EXPECT_LE(repeats * 10, pairs)
        << repeats << " of " << pairs << " neighbouring houses " << pitch
        << " m apart drew the same variant";
    EXPECT_EQ(std::count_if(used.begin(), used.end(), [](int n) { return n > 0; }),
              Render::GL::k_home_visual_variant_count)
        << "a street should show the whole variant set";
  }
}

TEST(HomeStreetVariation, PlacementSeedIsStableForAPosition) {
  EXPECT_EQ(Render::GL::home_placement_seed(12.25F, -40.5F, 7U),
            Render::GL::home_placement_seed(12.25F, -40.5F, 99U));
}

auto standing_archetype_bounds(const std::string& catalog_name,
                               float head_height) -> PlanarBounds {
  PlanarBounds bounds;
  for (const auto& entry : Render::GL::building_archetype_catalog()) {
    if (entry.name != catalog_name) {
      continue;
    }
    const auto archetype = Render::GL::build_building_archetype(
        entry.build(Render::GL::BuildingState::Normal),
        Render::GL::BuildingState::Normal);
    for (const auto& draw :
         archetype.lods[static_cast<std::size_t>(Render::GL::RenderArchetypeLod::Full)]
             .draws) {
      if (draw.mesh == nullptr) {
        continue;
      }
      for (const auto& vertex : draw.mesh->get_vertices()) {
        const QVector3D point = draw.local_model.map(
            QVector3D(vertex.position[0], vertex.position[1], vertex.position[2]));
        if (point.y() <= head_height) {
          bounds.include(point);
        }
      }
    }
  }
  return bounds;
}

TEST_F(BuildingBodyFootprintTest, BarracksBodyIsTheKeepNotTheStockpileYard) {
  constexpr float k_head_height_m = 1.8F;
  const auto body = Game::Units::find_building_body_extent("barracks");
  ASSERT_TRUE(body.has_value());
  const float vertical = Game::Units::building_transform_scale("barracks").y();
  for (const char* nation : {"roman", "carthage"}) {
    const auto drawn = standing_archetype_bounds(std::string(nation) + "_barracks",
                                                 k_head_height_m / vertical);
    ASSERT_TRUE(drawn.valid()) << nation;
    EXPECT_GE(body->width + 0.02F, drawn.span_x()) << nation;
    EXPECT_GE(body->depth + 0.02F, drawn.span_z()) << nation;
    EXPECT_LE(body->width, drawn.span_x() + 0.20F)
        << nation << ": the walk-through stockpile yard is not part of the body";
    EXPECT_LE(body->depth, drawn.span_z() + 0.20F) << nation;
    EXPECT_NEAR(body->offset_x, drawn.center_x(), 0.10F) << nation;
    EXPECT_NEAR(body->offset_z, drawn.center_z(), 0.10F) << nation;
  }
}

TEST_F(BuildingBodyFootprintTest, BarracksFoundationIsTheGroundOfAllThatIsBuiltThere) {
  const auto foundation = Game::Units::find_building_foundation_extent("barracks");
  ASSERT_TRUE(foundation.has_value());
  const float scale = Game::Units::building_transform_scale("barracks").x();
  for (const std::string nation : {"roman", "carthage"}) {
    PlanarBounds drawn;
    // The stock yard is drawn in the units of the world, the rest in those of the hall.
    for (const auto& [part, size] : {std::pair{"_barracks", 1.0F},
                                     {"_barracks_grounds", 1.0F},
                                     {"_barracks_stock_yard", 1.0F / scale}}) {
      const auto bounds = standing_archetype_bounds(nation + part, 1.0e6F);
      ASSERT_TRUE(bounds.valid()) << nation << part;
      drawn.include(QVector3D(bounds.min_x, 0.0F, bounds.min_z) * size);
      drawn.include(QVector3D(bounds.max_x, 0.0F, bounds.max_z) * size);
    }
    constexpr float k_tolerance = 0.12F;
    EXPECT_NEAR(foundation->width, drawn.span_x(), k_tolerance) << nation;
    EXPECT_NEAR(foundation->depth, drawn.span_z(), k_tolerance) << nation;
    EXPECT_NEAR(foundation->offset_x, drawn.center_x(), k_tolerance) << nation;
    EXPECT_NEAR(foundation->offset_z, drawn.center_z(), k_tolerance) << nation;
  }
}

TEST_F(BuildingBodyFootprintTest, RegisteredBodyIsMeasuredInWorldMetres) {
  for (const auto& extent : Game::Units::k_building_body_extents) {
    const std::string type(extent.type);
    const QVector3D scale = Game::Units::building_transform_scale(type);
    const auto world =
        Game::Systems::BuildingCollisionRegistry::get_building_body(type);
    EXPECT_NEAR(world.width, extent.width * scale.x(), 1.0e-4F)
        << type
        << ": the building is drawn at its spawn scale, so its body must be too";
    EXPECT_NEAR(world.depth, extent.depth * scale.z(), 1.0e-4F) << type;
    EXPECT_NEAR(world.offset_x, extent.offset_x * scale.x(), 1.0e-4F) << type;
    EXPECT_NEAR(world.offset_z, extent.offset_z * scale.z(), 1.0e-4F) << type;
  }
}

} // namespace
