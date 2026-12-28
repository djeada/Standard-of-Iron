#include <algorithm>
#include <gtest/gtest.h>
#include <vector>

#include "core/component_combat.h"
#include "core/component_core.h"
#include "core/component_gameplay.h"
#include "core/world.h"
#include "game/map/map_definition.h"
#include "game/map/terrain_service.h"
#include "game/systems/default_content.h"
#include "game/systems/movement/dark_portal_system.h"
#include "game/systems/movement/route_follow_system_gate.h"
#include "game/systems/nation_registry.h"
#include "game/systems/navigation/nav_grid.h"

namespace {

using namespace Engine::Core;
using Game::Systems::DarkPortalSystem;
using Game::Systems::march_in_through_portals;

constexpr float k_tick = 0.05F;

class DarkPortalSystemTest : public ::testing::Test {
protected:
  void SetUp() override {
    Game::Systems::initialize_default_content(
        Game::Systems::NationRegistry::instance());
    Game::Map::MapDefinition map;
    map.grid.width = 96;
    map.grid.height = 96;
    map.grid.tile_size = 1.0F;
    Game::Map::TerrainService::instance().initialize(map);
    Game::Systems::NavGrid::initialize(96, 96);
  }
  void TearDown() override { Game::Map::TerrainService::instance().clear(); }

  auto raise(Game::Units::SpawnType type) -> EntityID {
    auto* entity = world.create_entity();
    entity->add_component<TransformComponent>();
    entity->add_component<MovementComponent>();
    auto* unit = entity->add_component<UnitComponent>();
    unit->spawn_type = type;
    unit->owner_id = 2;
    unit->nation_id = Game::Systems::NationID::IronSepulcher;
    return entity->get_id();
  }
  auto raise(int count) -> std::vector<EntityID> {
    std::vector<EntityID> companies;
    for (int i = 0; i < count; ++i) {
      companies.push_back(raise(Game::Units::SpawnType::SkeletonSwordsman));
    }
    return companies;
  }
  auto place(EntityID id) -> QVector3D {
    auto const& at = world.try_get<TransformComponent>(id)->position;
    return {at.x, at.y, at.z};
  }
  void run(float seconds) {
    for (float t = 0.0F; t < seconds; t += k_tick) {
      system.update(&world, k_tick);
    }
  }
  auto portals() -> int {
    int count = 0;
    for (auto [id, portal] : world.view<DarkPortalComponent>()) {
      count += world.has<PendingRemovalComponent>(id) ? 0 : 1;
    }
    return count;
  }

  World world;
  DarkPortalSystem system;
};

// The gate stands at the middle of the map and the march goes south.
constexpr Game::Systems::PortalSite k_south{.position = {0.0F, 0.0F, 0.0F},
                                            .towards = {0.0F, 0.0F, 30.0F}};

TEST_F(DarkPortalSystemTest, ACompanyWaitsUnseenThenMarchesOutAndTheGateCloses) {
  auto const company = raise(1);
  auto const id = company.front();
  world.try_get<UnitComponent>(id)->formation_files_override = 7;
  march_in_through_portals(world, k_south, company);

  ASSERT_TRUE(world.has<PortalArrivalComponent>(id));
  EXPECT_LT(place(id).z(), 0.0F) << "it starts behind the sill";
  EXPECT_TRUE(world.try_get<ForestCoverComponent>(id)->hidden_from(1));
  EXPECT_EQ(Game::Systems::classify_movement_gate(*world.get_entity(id)),
            Game::Systems::MovementGate::InPortal);
  EXPECT_EQ(portals(), 1);

  float furthest = place(id).z();
  for (int i = 0; i < 400 && world.has<PortalArrivalComponent>(id); ++i) {
    system.update(&world, k_tick);
    EXPECT_GE(place(id).z(), furthest) << "it never steps back";
    EXPECT_LT(place(id).z() - furthest, 0.2F) << "it walks, it does not jump";
    furthest = place(id).z();
  }
  EXPECT_FALSE(world.has<PortalArrivalComponent>(id));
  EXPECT_GT(furthest, 0.0F);
  EXPECT_EQ(world.try_get<UnitComponent>(id)->formation_files_override, 7)
      << "outside it forms up as it did before";

  run(DarkPortalComponent::k_closing_seconds + 3.0F);
  EXPECT_EQ(portals(), 0) << "the gate closes behind the last man";
}

TEST_F(DarkPortalSystemTest, CompaniesComeOutOneAfterAnother) {
  auto const companies = raise(static_cast<int>(Game::Systems::k_companies_per_gate));
  march_in_through_portals(world, k_south, companies);
  EXPECT_EQ(portals(), 1);

  std::vector<EntityID> order;
  for (int i = 0; i < 1200 && order.size() < companies.size(); ++i) {
    system.update(&world, k_tick);
    int crossing = 0;
    for (EntityID const id : companies) {
      auto const* arrival = world.try_get<PortalArrivalComponent>(id);
      if (arrival == nullptr) {
        if (std::ranges::find(order, id) == order.end()) {
          order.push_back(id);
        }
      } else if (!arrival->is_beyond()) {
        ++crossing;
      }
    }
    EXPECT_LE(crossing, 1) << "two companies never share the sill";
  }
  EXPECT_EQ(order, companies);
}

TEST_F(DarkPortalSystemTest, ABigWaveOpensGatesSideBySideAndTheDragonGetsItsOwn) {
  auto companies = raise(static_cast<int>(Game::Systems::k_companies_per_gate) * 2 + 1);
  auto const dragon = raise(Game::Units::SpawnType::IronDragon);
  companies.push_back(dragon);
  march_in_through_portals(world, k_south, companies);
  EXPECT_EQ(portals(), 4);

  std::vector<std::pair<float, float>> spans;
  for (auto [id, portal, at] : world.view<DarkPortalComponent, TransformComponent>()) {
    spans.emplace_back(at.position.x - portal.half_width,
                       at.position.x + portal.half_width);
  }
  std::ranges::sort(spans);
  for (std::size_t i = 1; i < spans.size(); ++i) {
    EXPECT_GE(spans[i].first, spans[i - 1].second) << "gates " << i - 1 << " and " << i;
  }
  EXPECT_FLOAT_EQ(world.try_get<PortalArrivalComponent>(dragon)->share_out(), 0.0F);
}

TEST_F(DarkPortalSystemTest, OnlyMenOverTheSillAreOnThisSide) {
  PortalArrivalComponent arrival;
  arrival.sill_x = 4.0F;
  arrival.sill_z = -2.0F;
  arrival.facing = 90.0F;
  EXPECT_TRUE(arrival.is_over_the_sill(5.0F, -2.0F));
  EXPECT_TRUE(arrival.is_over_the_sill(4.5F, 9.0F));
  EXPECT_FALSE(arrival.is_over_the_sill(3.0F, -2.0F));
}

TEST_F(DarkPortalSystemTest, TheGateOpensStaysAndCloses) {
  DarkPortalComponent portal;
  portal.closes_at = 10.0F;
  EXPECT_FLOAT_EQ(portal.openness(), 0.0F);
  portal.age = DarkPortalComponent::k_opening_seconds;
  EXPECT_FLOAT_EQ(portal.openness(), 1.0F);
  portal.age = 10.0F;
  EXPECT_FLOAT_EQ(portal.openness(), 1.0F);
  portal.age = 10.0F + DarkPortalComponent::k_closing_seconds * 0.5F;
  EXPECT_NEAR(portal.openness(), 0.5F, 1e-4F);
  EXPECT_FALSE(portal.is_gone());
  portal.age = 10.0F + DarkPortalComponent::k_closing_seconds;
  EXPECT_TRUE(portal.is_gone());
}

TEST_F(DarkPortalSystemTest, ACompanyCutDownOnTheSillIsLetGo) {
  auto const company = raise(1);
  march_in_through_portals(world, k_south, company);
  run(2.0F);
  world.try_get<UnitComponent>(company.front())->health = 0;
  run(k_tick);
  EXPECT_FALSE(world.has<PortalArrivalComponent>(company.front()));
}

} // namespace
