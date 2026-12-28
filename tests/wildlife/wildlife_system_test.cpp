#include <QJsonObject>
#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <set>
#include <string>
#include <vector>

#include "core/component_economy.h"
#include "core/component_structures.h"
#include "core/entity.h"
#include "core/event_manager.h"
#include "core/ownership_constants.h"
#include "core/world.h"
#include "game/map/map_definition.h"
#include "game/map/map_loader.h"
#include "game/map/terrain_service.h"
#include "game/map/visibility_service.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/combat_system/attack_processor.h"
#include "game/systems/combat_system/combat_action_processor.h"
#include "game/systems/combat_system/combat_utils.h"
#include "game/systems/combat_system/damage_application.h"
#include "game/systems/default_content.h"
#include "game/systems/movement/movement_pipeline.h"
#include "game/systems/nation_registry.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/walkability.h"
#include "game/systems/owner_registry.h"
#include "game/units/factory.h"
#include "game/wildlife/bird_flock.h"
#include "game/wildlife/wildlife_config.h"
#include "game/wildlife/wildlife_placement.h"
#include "game/wildlife/wildlife_system.h"

namespace {

auto animal_can_stand(float world_x, float world_z) -> bool {
  Game::Systems::BodyProfile profile;
  profile.radius = 0.0F;
  return Game::Systems::Walkability::can_stand(QVector3D(world_x, 0.0F, world_z),
                                               profile);
}

using Engine::Core::Entity;
using Engine::Core::World;
using Game::Wildlife::Behavior;
using Game::Wildlife::Species;
using Game::Wildlife::WildlifeSettings;
using Game::Wildlife::WildlifeSystem;

auto make_map(int size = 64) -> Game::Map::MapDefinition {
  Game::Map::MapDefinition map_definition;
  map_definition.grid.width = size;
  map_definition.grid.height = size;
  map_definition.grid.tile_size = 1.0F;
  return map_definition;
}

auto make_settings() -> WildlifeSettings {
  WildlifeSettings settings = Game::Wildlife::default_settings();
  settings.enabled = true;
  settings.seed = 4242U;

  settings.sheep.enabled = true;
  settings.sheep.group_count = 1;
  settings.sheep.group_size_min = 4;
  settings.sheep.group_size_max = 4;
  settings.sheep.roam_radius = 8.0F;
  settings.sheep.alert_radius = 9.0F;
  settings.sheep.spawn_areas = {{0.0F, 0.0F, 2.0F}};

  settings.wolves.enabled = false;
  settings.wolves.group_count = 0;
  settings.wolves.spawn_areas = {{18.0F, 0.0F, 2.0F}};

  settings.birds.enabled = false;
  settings.birds.group_count = 0;

  return settings;
}

auto lone_wolf_settings() -> WildlifeSettings {
  WildlifeSettings settings = make_settings();
  settings.sheep.enabled = false;
  settings.sheep.group_count = 0;
  settings.wolves.enabled = true;
  settings.wolves.group_count = 1;
  settings.wolves.group_size_min = 1;
  settings.wolves.group_size_max = 1;
  settings.wolves.aggression = 1.0F;
  settings.wolves.roam_radius = 12.0F;
  settings.wolves.spawn_areas = {{4.0F, 0.0F, 1.0F}};
  return settings;
}

auto monkey_settings() -> WildlifeSettings {
  WildlifeSettings settings = make_settings();
  settings.sheep.enabled = false;
  settings.monkeys.enabled = true;
  settings.monkeys.group_size_min = 6;
  settings.monkeys.group_size_max = 6;
  settings.monkeys.respawn = false;
  settings.monkeys.spawn_areas = {{0.0F, 0.0F, 2.0F}};
  return settings;
}

auto in_front(Entity* entity, float distance) -> QVector3D {
  const auto* transform = entity->get_component<Engine::Core::TransformComponent>();

  float const yaw = transform->rotation.y * 3.14159265F / 180.0F;
  return {transform->position.x + std::sin(yaw) * distance,
          0.0F,
          transform->position.z + std::cos(yaw) * distance};
}

auto count_species(World& world, Species species) -> int {
  int count = 0;
  for (auto* entity : world.collect_entities_with<Engine::Core::WildlifeComponent>()) {
    const auto* wildlife = entity->get_component<Engine::Core::WildlifeComponent>();
    const auto* unit = entity->get_component<Engine::Core::UnitComponent>();
    if (wildlife != nullptr && unit != nullptr && wildlife->species == species &&
        unit->health > 0) {
      ++count;
    }
  }
  return count;
}

auto collect_species(World& world, Species species) -> std::vector<Entity*> {
  std::vector<Entity*> result;
  for (auto* entity : world.collect_entities_with<Engine::Core::WildlifeComponent>()) {
    const auto* wildlife = entity->get_component<Engine::Core::WildlifeComponent>();
    if (wildlife != nullptr && wildlife->species == species) {
      result.push_back(entity);
    }
  }
  return result;
}

auto add_troop(World& world,
               const QVector3D& position,
               Game::Units::SpawnType type = Game::Units::SpawnType::Swordsman)
    -> Entity* {
  auto* entity = world.create_entity();
  auto* transform = entity->add_component<Engine::Core::TransformComponent>();
  auto* unit = entity->add_component<Engine::Core::UnitComponent>();
  transform->position = {position.x(), position.y(), position.z()};
  unit->owner_id = 1;
  unit->spawn_type = type;
  unit->health = 100;
  unit->max_health = 100;
  return entity;
}

auto add_armed_troop(World& world, const QVector3D& position) -> Entity* {
  auto* entity = add_troop(world, position);
  auto* attack = entity->add_component<Engine::Core::AttackComponent>();
  attack->range = 1.6F;
  attack->damage = 12;
  attack->cooldown = 0.6F;
  attack->melee_range = 1.6F;
  attack->melee_damage = 12;
  attack->melee_cooldown = 0.6F;
  attack->can_melee = true;
  attack->can_ranged = false;
  attack->preferred_mode = Engine::Core::AttackComponent::CombatMode::Melee;
  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;
  return entity;
}

void advance(WildlifeSystem& system, World& world, float seconds, float step = 0.1F) {
  for (float elapsed = 0.0F; elapsed < seconds; elapsed += step) {
    system.update(&world, step);
  }
}

class WildlifeSystemTest : public ::testing::Test {
protected:
  void SetUp() override {
    auto& owners = Game::Systems::OwnerRegistry::instance();
    owners.clear();
    owners.register_owner_with_id(1, Game::Systems::OwnerType::Player, "Player");
    owners.set_owner_team(1, 1);
    owners.set_local_player_id(1);

    auto& nations = Game::Systems::NationRegistry::instance();
    nations.clear();
    Game::Systems::initialize_default_content(nations);
    nations.set_player_nation(1, Game::Systems::NationID::RomanRepublic);

    Game::Systems::BuildingCollisionRegistry::instance().clear();

    const auto map_definition = make_map();
    Game::Map::TerrainService::instance().initialize(map_definition);
    Game::Systems::NavGrid::initialize(map_definition.grid.width,
                                       map_definition.grid.height);
  }

  void TearDown() override {
    Game::Wildlife::BirdFlockManager::instance().reset();
    Game::Map::TerrainService::instance().clear();
    Game::Systems::BuildingCollisionRegistry::instance().clear();
    Game::Systems::NationRegistry::instance().clear();
    Game::Systems::OwnerRegistry::instance().clear();
  }
};

TEST_F(WildlifeSystemTest, SpawnsConfiguredHerdAsNeutralEntities) {
  World world;
  WildlifeSystem system;
  system.configure(make_settings(), 1U);

  system.update(&world, 0.1F);

  EXPECT_EQ(count_species(world, Species::Sheep), 4);
  ASSERT_EQ(system.groups().size(), 1U);
  EXPECT_EQ(system.groups().front().species, Species::Sheep);

  for (auto* entity : collect_species(world, Species::Sheep)) {
    const auto* unit = entity->get_component<Engine::Core::UnitComponent>();
    const auto* wildlife = entity->get_component<Engine::Core::WildlifeComponent>();
    ASSERT_NE(unit, nullptr);
    ASSERT_NE(wildlife, nullptr);
    EXPECT_EQ(unit->owner_id, Game::Core::NEUTRAL_OWNER_ID);
    EXPECT_EQ(unit->spawn_type, Game::Units::SpawnType::Sheep);
    EXPECT_EQ(wildlife->group_id, system.groups().front().id);
    EXPECT_TRUE(wildlife->anchor_assigned);
  }
}

TEST_F(WildlifeSystemTest, DisabledSettingsSpawnNothing) {
  World world;
  WildlifeSystem system;
  WildlifeSettings settings = make_settings();
  settings.enabled = false;
  system.configure(settings, 1U);

  advance(system, world, 1.0F);

  EXPECT_EQ(count_species(world, Species::Sheep), 0);
  EXPECT_FALSE(system.is_enabled());
}

TEST_F(WildlifeSystemTest, HerdFleesFromApproachingTroops) {
  World world;
  WildlifeSystem system;
  system.configure(make_settings(), 1U);
  system.update(&world, 0.1F);

  add_troop(world, QVector3D(3.0F, 0.0F, 0.0F));
  advance(system, world, 1.5F);

  int fleeing = 0;
  for (auto* entity : collect_species(world, Species::Sheep)) {
    const auto* wildlife = entity->get_component<Engine::Core::WildlifeComponent>();
    const auto* transform = entity->get_component<Engine::Core::TransformComponent>();
    ASSERT_NE(wildlife, nullptr);
    ASSERT_NE(transform, nullptr);
    if (wildlife->behavior != Behavior::Flee) {
      continue;
    }
    ++fleeing;

    float const current =
        std::hypot(transform->position.x - 3.0F, transform->position.z - 0.0F);
    float const target = std::hypot(wildlife->target_x - 3.0F, wildlife->target_z);
    EXPECT_GT(target, current);
  }
  EXPECT_GT(fleeing, 0);
  EXPECT_GT(system.stats().flee_events, 0U);
}

TEST_F(WildlifeSystemTest, CiviliansDoNotStampedeTheHerd) {
  World world;
  WildlifeSystem system;
  system.configure(make_settings(), 1U);
  system.update(&world, 0.1F);

  add_troop(world, QVector3D(3.0F, 0.0F, 0.0F), Game::Units::SpawnType::Civilian);
  advance(system, world, 1.5F);

  for (auto* entity : collect_species(world, Species::Sheep)) {
    const auto* wildlife = entity->get_component<Engine::Core::WildlifeComponent>();
    ASSERT_NE(wildlife, nullptr);
    EXPECT_NE(wildlife->behavior, Behavior::Flee);
  }
}

TEST_F(WildlifeSystemTest, WolvesHuntNearbySheep) {
  World world;
  WildlifeSystem system;
  WildlifeSettings settings = make_settings();
  settings.wolves.enabled = true;
  settings.wolves.group_count = 1;
  settings.wolves.group_size_min = 1;
  settings.wolves.group_size_max = 1;
  settings.wolves.aggression = 1.0F;
  settings.wolves.roam_radius = 12.0F;
  settings.wolves.spawn_areas = {{4.0F, 0.0F, 1.0F}};
  system.configure(settings, 1U);
  system.update(&world, 0.1F);

  ASSERT_EQ(count_species(world, Species::Wolf), 1);
  const auto sheep_before = count_species(world, Species::Sheep);
  ASSERT_GT(sheep_before, 0);

  std::vector<std::string> cues;
  Engine::Core::ScopedEventSubscription<Engine::Core::AudioCueEvent> const listener(
      [&cues](const Engine::Core::AudioCueEvent& event) {
        cues.push_back(event.cue_id);
      });

  advance(system, world, 2.0F);

  auto wolves = collect_species(world, Species::Wolf);
  ASSERT_EQ(wolves.size(), 1U);
  const auto* wolf = wolves.front()->get_component<Engine::Core::WildlifeComponent>();
  ASSERT_NE(wolf, nullptr);
  EXPECT_EQ(wolf->behavior, Behavior::Stalk);
  EXPECT_GT(system.stats().hunt_events, 0U);
  EXPECT_NE(std::find(cues.begin(), cues.end(), std::string("wildlife.wolf_hunt")),
            cues.end())
      << "the pack started a hunt without asking for a sound";
}

namespace {

// How hard a flock of this size is on a soldier who walks into it.
auto butts_from_a_flock(int heads, float seconds) -> std::pair<unsigned, int> {
  World world;
  WildlifeSystem system;
  WildlifeSettings settings = make_settings();
  settings.sheep.group_size_min = heads;
  settings.sheep.group_size_max = heads;
  settings.sheep.respawn = false;
  system.configure(settings, 1U);
  system.update(&world, 0.1F);
  auto* soldier = add_troop(world, QVector3D(0.0F, 0.0F, 0.0F));
  auto* unit = soldier->get_component<Engine::Core::UnitComponent>();
  unit->health = 100000;
  unit->max_health = 100000;
  for (float elapsed = 0.0F; elapsed < seconds; elapsed += 0.1F) {
    Game::Systems::MovementPipeline().update(&world, 0.1F);
    system.update(&world, 0.1F);
  }
  return {static_cast<unsigned>(system.stats().bites), 100000 - unit->health};
}

} // namespace

TEST_F(WildlifeSystemTest, AFrightenedSheepHardlyEverHitsBackButAFlockDoes) {
  auto const [few, scratches] = butts_from_a_flock(4, 20.0F);
  auto const [many, bruises] = butts_from_a_flock(60, 20.0F);

  EXPECT_LE(few, 2U) << "a handful of sheep would rather run";
  EXPECT_GE(many, 10U);
  EXPECT_GT(bruises, 0);
  EXPECT_LE(bruises, static_cast<int>(many) * 3) << "a butt is a bruise, not a wound";
  EXPECT_LE(scratches, 6);
}

TEST_F(WildlifeSystemTest, WolvesBackOffFromLargeFormations) {
  World world;
  WildlifeSystem system;
  WildlifeSettings settings = make_settings();
  settings.wolves.enabled = true;
  settings.wolves.group_count = 1;
  settings.wolves.group_size_min = 1;
  settings.wolves.group_size_max = 1;
  settings.wolves.aggression = 1.0F;
  settings.wolves.alert_radius = 14.0F;
  settings.wolves.spawn_areas = {{4.0F, 0.0F, 1.0F}};
  system.configure(settings, 1U);
  system.update(&world, 0.1F);

  for (int index = 0; index < 8; ++index) {
    add_troop(world, QVector3D(5.0F + static_cast<float>(index) * 0.5F, 0.0F, 2.0F));
  }
  advance(system, world, 2.0F);

  auto wolves = collect_species(world, Species::Wolf);
  ASSERT_EQ(wolves.size(), 1U);
  const auto* wolf = wolves.front()->get_component<Engine::Core::WildlifeComponent>();
  ASSERT_NE(wolf, nullptr);
  EXPECT_EQ(wolf->behavior, Behavior::Flee);
}

TEST_F(WildlifeSystemTest, WolvesHuntIsolatedPeople) {
  World world;
  WildlifeSystem system;
  system.configure(lone_wolf_settings(), 1U);
  system.update(&world, 0.1F);

  auto wolves = collect_species(world, Species::Wolf);
  ASSERT_EQ(wolves.size(), 1U);
  auto* victim = add_troop(
      world, in_front(wolves.front(), 1.0F), Game::Units::SpawnType::Civilian);
  auto* victim_unit = victim->get_component<Engine::Core::UnitComponent>();
  ASSERT_NE(victim_unit, nullptr);

  advance(system, world, 4.0F);

  const auto* wolf = wolves.front()->get_component<Engine::Core::WildlifeComponent>();
  ASSERT_NE(wolf, nullptr);
  EXPECT_EQ(wolf->behavior, Behavior::Stalk);
  EXPECT_EQ(wolf->focus_id, victim->get_id());
  EXPECT_TRUE(wolf->is_hostile());
  EXPECT_GT(system.stats().bites, 0U);
  EXPECT_LT(victim_unit->health, victim_unit->max_health);
}

TEST_F(WildlifeSystemTest, CarthageCommanderCanSeeMonkeysFromTheQuay) {
  Game::Map::MapDefinition map;
  QString error;
  ASSERT_TRUE(Game::Map::MapLoader::load_from_json_file(
      QStringLiteral("assets/maps/map_carthage.json"), map, &error))
      << error.toStdString();
  // Use the spawner's flat ground fallback. The fixture's small grid would clamp
  // the real spawn coordinates, and building all of Carthage is costly here.
  Game::Map::TerrainService::instance().clear();

  // The campaign centers the view on the commander at the quay.
  const auto start =
      std::find_if(map.spawns.begin(), map.spawns.end(), [](const auto& spawn) {
        return spawn.id == QStringLiteral("p1_commander");
      });
  ASSERT_NE(start, map.spawns.end());
  World world;
  Game::Units::UnitFactoryRegistry factory;
  Game::Units::register_built_in_units(factory);
  Game::Units::SpawnParams params;
  params.position = QVector3D(start->x, 0.0F, start->z);
  params.player_id = start->player_id;
  params.spawn_type = start->type;
  params.nation_id = Game::Systems::NationID::Carthage;
  ASSERT_NE(factory.create(start->type, world, params), nullptr);

  WildlifeSystem system;
  system.configure(map);
  system.update(&world, 0.1F);
  Game::Map::VisibilityService visibility;
  visibility.initialize(map.grid.width, map.grid.height, map.grid.tile_size);
  visibility.compute_immediate(world, start->player_id);

  int visible = 0;
  for (auto* monkey : collect_species(world, Species::Monkey)) {
    const auto* renderable = monkey->get_component<Engine::Core::RenderableComponent>();
    ASSERT_NE(renderable, nullptr);
    EXPECT_TRUE(renderable->visible);
    EXPECT_EQ(renderable->renderer_id, "wildlife/monkey");
    const auto& position =
        monkey->get_component<Engine::Core::TransformComponent>()->position;
    if (visibility.is_visible_world(position.x, position.z)) {
      ++visible;
    }
  }
  EXPECT_GE(visible, map.wildlife.monkeys.group_size_min);
}

TEST_F(WildlifeSystemTest, MonkeysForageScamperAndRestWhenLeftAlone) {
  World world;
  WildlifeSystem system;
  system.configure(monkey_settings(), 1U);
  std::set<Behavior> seen;
  for (int tick = 0; tick < 3000; ++tick) {
    system.update(&world, 0.05F);
    for (auto* monkey : collect_species(world, Species::Monkey)) {
      seen.insert(monkey->get_component<Engine::Core::WildlifeComponent>()->behavior);
    }
  }
  EXPECT_EQ(count_species(world, Species::Monkey), 6);
  EXPECT_EQ(seen,
            (std::set<Behavior>{
                Behavior::Graze, Behavior::Roam, Behavior::Rest, Behavior::Call}));
}

TEST_F(WildlifeSystemTest, MonkeysBoltFromTroopsAndNeverFight) {
  World world;
  WildlifeSystem system;
  system.configure(monkey_settings(), 1U);
  system.update(&world, 0.05F);
  add_troop(world, {0.0F, 0.0F, 0.0F});
  bool fled = false;
  for (int tick = 0; tick < 100; ++tick) {
    system.update(&world, 0.05F);
    for (auto* monkey : collect_species(world, Species::Monkey)) {
      const auto* wildlife = monkey->get_component<Engine::Core::WildlifeComponent>();
      fled = fled || wildlife->behavior == Behavior::Flee;
      EXPECT_FALSE(wildlife->is_hostile());
      EXPECT_FALSE(monkey->has_component<Engine::Core::AttackComponent>());
    }
  }
  EXPECT_TRUE(fled);
}

TEST_F(WildlifeSystemTest, WolfBiteDamageLandsAtTheAnimatedContactFrame) {
  World world;
  WildlifeSystem system;
  system.configure(lone_wolf_settings(), 1U);
  system.update(&world, 0.1F);

  auto wolves = collect_species(world, Species::Wolf);
  ASSERT_EQ(wolves.size(), 1U);
  auto* wolf = wolves.front()->get_component<Engine::Core::WildlifeComponent>();
  ASSERT_NE(wolf, nullptr);
  auto* victim = add_troop(
      world, in_front(wolves.front(), 1.0F), Game::Units::SpawnType::Civilian);
  auto* victim_unit = victim->get_component<Engine::Core::UnitComponent>();
  ASSERT_NE(victim_unit, nullptr);
  int const starting_health = victim_unit->health;

  wolf->think_cooldown = 0.0F;
  wolf->state_timer = 0.0F;
  system.update(&world, 0.35F);

  EXPECT_GT(wolf->bite_timer, 0.0F);
  EXPECT_TRUE(wolf->bite_impact_pending);
  EXPECT_EQ(wolf->bite_target_id, victim->get_id());
  EXPECT_EQ(victim_unit->health, starting_health)
      << "damage must wait for the BPAT bite contact pose";

  constexpr float k_elapsed_to_contact =
      Engine::Core::WildlifeComponent::k_bite_animation_seconds *
      Engine::Core::WildlifeComponent::k_bite_impact_phase;

  system.update(&world, k_elapsed_to_contact * 0.5F);
  EXPECT_EQ(victim_unit->health, starting_health);
  system.update(&world, (k_elapsed_to_contact * 0.5F) + 0.02F);

  EXPECT_LT(victim_unit->health, starting_health);
  EXPECT_FALSE(wolf->bite_impact_pending);
  EXPECT_EQ(wolf->bite_target_id, 0U);
}

TEST_F(WildlifeSystemTest, WolfWaitsForFacingBeforeCommittingAndRejectsEscapedContact) {
  World world;
  WildlifeSystem system;
  system.configure(lone_wolf_settings(), 1U);
  system.update(&world, 0.1F);
  auto wolves = collect_species(world, Species::Wolf);
  ASSERT_EQ(wolves.size(), 1U);
  auto* entity = wolves.front();
  auto* wolf = entity->get_component<Engine::Core::WildlifeComponent>();
  auto* transform = entity->get_component<Engine::Core::TransformComponent>();
  auto* victim =
      add_troop(world, in_front(entity, 1.0F), Game::Units::SpawnType::Builder);
  auto* health = victim->get_component<Engine::Core::UnitComponent>();
  transform->rotation.y += 180.0F;
  wolf->focus_id = victim->get_id();
  wolf->state_timer = 0.0F;
  wolf->think_cooldown = 5.0F;
  system.update(&world, 0.1F);
  EXPECT_FLOAT_EQ(wolf->bite_timer, 0.0F);
  EXPECT_TRUE(transform->has_desired_yaw);

  transform->rotation.y = transform->desired_yaw;
  system.update(&world, 0.1F);
  ASSERT_TRUE(wolf->bite_impact_pending);
  auto* target_transform = victim->get_component<Engine::Core::TransformComponent>();
  target_transform->position.x += 5.0F;
  system.update(&world, 0.35F);
  EXPECT_EQ(health->health, health->max_health);
  EXPECT_FALSE(wolf->bite_impact_pending);
  EXPECT_GT(wolf->bite_timer, 0.0F) << "a miss still completes recovery";
}

TEST_F(WildlifeSystemTest, SheepReactAtDamageAndDoNotRestartForSimultaneousBites) {
  World world;
  WildlifeSystem system;
  system.configure(make_settings(), 1U);
  system.update(&world, 0.1F);
  auto sheep = collect_species(world, Species::Sheep);
  ASSERT_FALSE(sheep.empty());
  auto* target = sheep.front();
  auto* wildlife = target->get_component<Engine::Core::WildlifeComponent>();
  auto const first = Game::Systems::Combat::apply_unit_damage(&world, target, 1, 0);
  ASSERT_GT(first.applied_damage, 0);
  EXPECT_GT(wildlife->flinch_timer, 0.0F);
  EXPECT_GT(wildlife->held_timer, 0.0F);
  wildlife->flinch_timer -= 0.1F;
  float const remaining = wildlife->flinch_timer;
  (void)Game::Systems::Combat::apply_unit_damage(&world, target, 1, 0);
  EXPECT_FLOAT_EQ(wildlife->flinch_timer, remaining);
}

TEST_F(WildlifeSystemTest, SheepKeepTheirEscapeFacingWhileReactingAwayFromTheBite) {
  World world;
  WildlifeSystem system;
  system.configure(make_settings(), 1U);
  system.update(&world, 0.1F);
  auto sheep = collect_species(world, Species::Sheep);
  ASSERT_FALSE(sheep.empty());
  auto* target = sheep.front();
  auto* transform = target->get_component<Engine::Core::TransformComponent>();
  transform->desired_yaw = 15.0F;
  transform->has_desired_yaw = true;
  auto* attacker =
      add_troop(world,
                {transform->position.x + 1.0F, 0.0F, transform->position.z},
                Game::Units::SpawnType::Wolf);
  (void)Game::Systems::Combat::apply_unit_damage(&world, target, 1, attacker->get_id());
  EXPECT_FLOAT_EQ(transform->desired_yaw, 15.0F);
  auto const* feedback = target->get_component<Engine::Core::HitFeedbackComponent>();
  ASSERT_NE(feedback, nullptr);
  EXPECT_LT(feedback->hit_direction_x, -0.9F);
}

TEST_F(WildlifeSystemTest, AWolfCannotBiteThroughASolidProp) {

  auto map_definition = make_map();
  map_definition.world_props.push_back({.type = Game::Map::WorldProp::Type::Boulder,
                                        .x = 32.0F,
                                        .z = 32.0F,
                                        .scale = 1.0F});
  Game::Map::TerrainService::instance().initialize(map_definition);
  Game::Systems::NavGrid::initialize(map_definition.grid.width,
                                     map_definition.grid.height);

  const QVector3D rock =
      Game::Map::TerrainService::instance().world_prop_world_position(
          Game::Map::TerrainService::instance().world_props().front());

  World world;
  WildlifeSystem system;
  system.configure(lone_wolf_settings(), 1U);
  system.update(&world, 0.1F);

  auto wolves = collect_species(world, Species::Wolf);
  ASSERT_EQ(wolves.size(), 1U);
  auto* wolf_entity = wolves.front();
  auto* wolf = wolf_entity->get_component<Engine::Core::WildlifeComponent>();
  auto* wolf_transform = wolf_entity->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(wolf, nullptr);
  ASSERT_NE(wolf_transform, nullptr);

  constexpr float k_straddle = 0.8F;
  wolf_transform->position.x = rock.x() - k_straddle;
  wolf_transform->position.z = rock.z();

  QVector3D const far_side(rock.x() + k_straddle, 0.0F, rock.z());
  ASSERT_TRUE(Game::Systems::Combat::structure_separates_positions(
      QVector3D(wolf_transform->position.x, 0.0F, wolf_transform->position.z),
      far_side))
      << "the boulder must actually stand between the wolf and its prey";

  auto* victim = add_troop(world, far_side, Game::Units::SpawnType::Civilian);
  auto* victim_unit = victim->get_component<Engine::Core::UnitComponent>();
  ASSERT_NE(victim_unit, nullptr);
  int const starting_health = victim_unit->health;

  wolf->think_cooldown = 0.0F;
  wolf->state_timer = 0.0F;

  constexpr float k_step = 0.05F;
  float const window =
      Engine::Core::WildlifeComponent::k_bite_animation_seconds + 0.10F;
  for (float elapsed = 0.0F; elapsed < window; elapsed += k_step) {

    wolf_transform->position.x = rock.x() - k_straddle;
    wolf_transform->position.z = rock.z();
    system.update(&world, k_step);
  }

  EXPECT_EQ(victim_unit->health, starting_health)
      << "a wolf must not bite through a solid prop it cannot reach around";
}

TEST_F(WildlifeSystemTest, BittenAnimalsFlinchSoTheHitIsVisible) {
  World world;
  WildlifeSystem system;
  WildlifeSettings settings = make_settings();
  settings.wolves.enabled = true;
  settings.wolves.group_count = 1;
  settings.wolves.group_size_min = 1;
  settings.wolves.group_size_max = 1;
  settings.wolves.aggression = 1.0F;
  settings.wolves.roam_radius = 12.0F;
  settings.wolves.spawn_areas = {{0.0F, 0.0F, 1.5F}};
  system.configure(settings, 1U);
  system.update(&world, 0.1F);

  bool flinched = false;
  Game::Systems::MovementPipeline movement;
  for (int step = 0; step < 600 && !flinched; ++step) {
    system.update(&world, 0.05F);
    movement.update(&world, 0.05F);
    for (const auto* animal : collect_species(world, Species::Sheep)) {
      const auto* wildlife = animal->get_component<Engine::Core::WildlifeComponent>();
      if (wildlife != nullptr && wildlife->flinch_timer > 0.0F) {
        flinched = true;
        break;
      }
    }
  }

  EXPECT_GT(system.stats().bites, 0U) << "the wolf never reached the herd";
  EXPECT_TRUE(flinched) << "a bitten sheep never reacted to the hit";
}

TEST_F(WildlifeSystemTest, APackGangsUpOnOneAnimalInsteadOfSpreadingOut) {
  World world;
  WildlifeSystem system;
  WildlifeSettings settings = make_settings();
  settings.sheep.group_size_min = 6;
  settings.sheep.group_size_max = 6;
  settings.wolves.enabled = true;
  settings.wolves.group_count = 1;
  settings.wolves.group_size_min = 3;
  settings.wolves.group_size_max = 3;
  settings.wolves.aggression = 1.0F;
  settings.wolves.roam_radius = 14.0F;
  settings.wolves.spawn_areas = {{5.0F, 0.0F, 1.0F}};
  system.configure(settings, 7U);
  system.update(&world, 0.1F);

  ASSERT_EQ(count_species(world, Species::Wolf), 3);

  int most_shared = 0;
  for (int step = 0; step < 120; ++step) {
    system.update(&world, 0.1F);

    std::vector<Engine::Core::EntityID> focus;
    for (const auto* wolf : collect_species(world, Species::Wolf)) {
      const auto* wildlife = wolf->get_component<Engine::Core::WildlifeComponent>();
      if (wildlife != nullptr && wildlife->focus_id != 0) {
        focus.push_back(wildlife->focus_id);
      }
    }
    for (const auto id : focus) {
      most_shared = std::max(
          most_shared, static_cast<int>(std::count(focus.begin(), focus.end(), id)));
    }
  }

  EXPECT_GE(most_shared, 2)
      << "wolves each picked their own sheep, so a kill never looks like a pack";
}

TEST_F(WildlifeSystemTest, WolvesLeaveEscortedPeopleAlone) {
  World world;
  WildlifeSystem system;
  system.configure(lone_wolf_settings(), 1U);
  system.update(&world, 0.1F);

  auto wolves = collect_species(world, Species::Wolf);
  ASSERT_EQ(wolves.size(), 1U);
  const QVector3D victim_position = in_front(wolves.front(), 1.0F);
  auto* victim = add_troop(world, victim_position, Game::Units::SpawnType::Civilian);
  auto* victim_unit = victim->get_component<Engine::Core::UnitComponent>();
  ASSERT_NE(victim_unit, nullptr);
  for (int index = 0; index < 6; ++index) {
    add_troop(world,
              QVector3D(victim_position.x() + 1.0F + static_cast<float>(index) * 0.4F,
                        0.0F,
                        victim_position.z() + 1.0F));
  }

  advance(system, world, 4.0F);

  const auto* wolf = wolves.front()->get_component<Engine::Core::WildlifeComponent>();
  ASSERT_NE(wolf, nullptr);
  EXPECT_FALSE(wolf->is_hostile());
  EXPECT_EQ(system.stats().bites, 0U);
  EXPECT_EQ(victim_unit->health, victim_unit->max_health);
}

TEST_F(WildlifeSystemTest, WoundedWolvesTurnOnTheirAttacker) {
  World world;
  WildlifeSystem system;
  system.configure(lone_wolf_settings(), 1U);
  system.update(&world, 0.1F);

  auto wolves = collect_species(world, Species::Wolf);
  ASSERT_EQ(wolves.size(), 1U);
  auto* wolf_entity = wolves.front();
  auto* hunter = add_troop(world, in_front(wolf_entity, 1.0F));
  auto* hunter_unit = hunter->get_component<Engine::Core::UnitComponent>();
  ASSERT_NE(hunter_unit, nullptr);
  hunter_unit->render_individuals_per_unit_override = 1;

  Game::Systems::Combat::apply_unit_damage(&world, wolf_entity, 5, hunter->get_id());

  const auto* wolf = wolf_entity->get_component<Engine::Core::WildlifeComponent>();
  ASSERT_NE(wolf, nullptr);
  EXPECT_TRUE(wolf->is_hostile());
  EXPECT_EQ(wolf->aggressor_id, hunter->get_id());
  EXPECT_EQ(wolf_entity->get_component<Engine::Core::AttackTargetComponent>(), nullptr);

  advance(system, world, 3.0F);

  EXPECT_EQ(wolf->behavior, Behavior::Stalk);
  EXPECT_GT(system.stats().bites, 0U);
  EXPECT_LT(hunter_unit->health, hunter_unit->max_health);
}

TEST_F(WildlifeSystemTest, TroopsAnswerAWolfThatBitesThem) {
  World world;
  WildlifeSystem system;
  system.configure(lone_wolf_settings(), 1U);
  system.update(&world, 0.1F);

  auto wolves = collect_species(world, Species::Wolf);
  ASSERT_EQ(wolves.size(), 1U);
  auto* wolf_entity = wolves.front();
  auto* wolf_unit = wolf_entity->get_component<Engine::Core::UnitComponent>();
  ASSERT_NE(wolf_unit, nullptr);
  auto* soldier = add_armed_troop(world, in_front(wolf_entity, 1.2F));
  soldier->get_component<Engine::Core::UnitComponent>()
      ->render_individuals_per_unit_override = 1;
  wolf_unit->render_individuals_per_unit_override = 1;

  advance(system, world, 3.0F);

  ASSERT_GT(system.stats().bites, 0U);
  const auto* order = soldier->get_component<Engine::Core::AttackTargetComponent>();
  ASSERT_NE(order, nullptr);
  EXPECT_EQ(order->target_id, wolf_entity->get_id());

  auto* soldier_transform = soldier->get_component<Engine::Core::TransformComponent>();
  soldier_transform->rotation.y =
      wolf_entity->get_component<Engine::Core::TransformComponent>()->rotation.y +
      180.0F;
  auto* soldier_attack = soldier->get_component<Engine::Core::AttackComponent>();
  soldier_attack->time_since_last = soldier_attack->melee_cooldown;

  Game::Systems::Combat::process_attacks(
      &world, Game::Systems::Combat::build_combat_query_context(&world), 0.016F);

  EXPECT_TRUE(soldier_attack->in_melee_lock);
  EXPECT_EQ(soldier_attack->melee_lock_target_id, wolf_entity->get_id());

  auto* state = soldier->get_component<Engine::Core::CombatStateComponent>();
  Game::Systems::Combat::process_authored_combat_action(&world, *soldier, state, 0.39F);
  Game::Systems::Combat::process_authored_combat_action(&world, *soldier, state, 0.02F);

  EXPECT_LT(wolf_unit->health, wolf_unit->max_health);
}

TEST_F(WildlifeSystemTest, LostHerdMembersRespawnAfterTheConfiguredDelay) {
  World world;
  WildlifeSystem system;
  WildlifeSettings settings = make_settings();
  settings.sheep.respawn = true;
  settings.sheep.respawn_delay = 2.0F;
  system.configure(settings, 1U);
  system.update(&world, 0.1F);
  ASSERT_EQ(count_species(world, Species::Sheep), 4);

  auto sheep = collect_species(world, Species::Sheep);
  ASSERT_FALSE(sheep.empty());
  sheep.front()->get_component<Engine::Core::UnitComponent>()->health = 0;
  world.destroy_entity(sheep.front()->get_id());

  ASSERT_EQ(count_species(world, Species::Sheep), 3);
  advance(system, world, 1.0F);
  EXPECT_EQ(count_species(world, Species::Sheep), 3);

  advance(system, world, 2.0F);
  EXPECT_EQ(count_species(world, Species::Sheep), 4);
  EXPECT_GT(system.stats().respawns, 0U);
}

TEST_F(WildlifeSystemTest, RespawnCanBeDisabled) {
  World world;
  WildlifeSystem system;
  WildlifeSettings settings = make_settings();
  settings.sheep.respawn = false;
  system.configure(settings, 1U);
  system.update(&world, 0.1F);

  auto sheep = collect_species(world, Species::Sheep);
  ASSERT_FALSE(sheep.empty());
  world.destroy_entity(sheep.front()->get_id());

  advance(system, world, 5.0F);
  EXPECT_EQ(count_species(world, Species::Sheep), 3);
}

TEST_F(WildlifeSystemTest, AnimalsFarFromEveryArmyStopThinking) {
  World world;
  WildlifeSystem system;
  WildlifeSettings settings = make_settings();
  settings.near_simulation_radius = 12.0F;
  settings.far_simulation_radius = 24.0F;
  system.configure(settings, 1U);

  auto* outrider = add_troop(world, QVector3D(400.0F, 0.0F, 400.0F));
  system.update(&world, 0.1F);
  advance(system, world, 2.0F);

  EXPECT_GT(system.stats().dormant_skips, 0U);
  EXPECT_EQ(system.stats().near_thinks, 0U);

  auto* outrider_transform =
      outrider->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(outrider_transform, nullptr);
  outrider_transform->position = {0.0F, 0.0F, 0.0F};
  advance(system, world, 2.0F);
  EXPECT_GT(system.stats().near_thinks, 0U);
}

TEST_F(WildlifeSystemTest, AKeepKeepsItsWildlifeAwakeEvenWithNoGarrison) {
  World world;
  WildlifeSystem system;
  WildlifeSettings settings = make_settings();
  settings.near_simulation_radius = 12.0F;
  settings.far_simulation_radius = 24.0F;
  system.configure(settings, 1U);
  system.update(&world, 0.1F);

  auto* keep = add_troop(world, QVector3D(2.0F, 0.0F, 2.0F));
  keep->add_component<Engine::Core::BuildingComponent>();

  advance(system, world, 2.0F);

  EXPECT_GT(system.stats().near_thinks, 0U);
  EXPECT_EQ(system.stats().dormant_skips, 0U);
}

TEST_F(WildlifeSystemTest, WhereTheCameraLooksDoesNotChangeWhatTheAnimalsDo) {
  const auto run = [](float focus_x, float focus_z) {
    World world;
    WildlifeSystem system;
    WildlifeSettings settings = make_settings();
    settings.near_simulation_radius = 12.0F;
    settings.far_simulation_radius = 24.0F;
    system.configure(settings, 7U);
    system.update(&world, 0.1F);
    add_troop(world, QVector3D(4.0F, 0.0F, 4.0F));
    system.set_cosmetic_focus(focus_x, focus_z);
    advance(system, world, 4.0F);

    std::vector<float> trace;
    for (auto* entity : collect_species(world, Species::Sheep)) {
      const auto* transform = entity->get_component<Engine::Core::TransformComponent>();
      const auto* wildlife = entity->get_component<Engine::Core::WildlifeComponent>();
      trace.push_back(transform->position.x);
      trace.push_back(transform->position.z);
      trace.push_back(wildlife->target_x);
      trace.push_back(wildlife->target_z);
      trace.push_back(static_cast<float>(static_cast<int>(wildlife->behavior)));
    }
    trace.push_back(static_cast<float>(system.stats().near_thinks));
    trace.push_back(static_cast<float>(system.stats().far_thinks));
    trace.push_back(static_cast<float>(system.stats().dormant_skips));
    return trace;
  };

  const auto watching_the_herd = run(0.0F, 0.0F);
  const auto watching_the_far_hills = run(400.0F, 400.0F);

  ASSERT_FALSE(watching_the_herd.empty());
  EXPECT_EQ(watching_the_herd, watching_the_far_hills);
}

TEST_F(WildlifeSystemTest, MoveTargetsStayOnWalkableGround) {
  Game::Map::MapDefinition map_definition = make_map();
  Game::Map::Lake lake;
  lake.center = QVector3D(6.0F, 0.0F, 0.0F);
  lake.width = 14.0F;
  lake.depth = 14.0F;
  map_definition.lakes.push_back(lake);
  Game::Map::TerrainService::instance().initialize(map_definition);

  World world;
  WildlifeSystem system;
  WildlifeSettings settings = make_settings();
  settings.sheep.roam_radius = 12.0F;
  system.configure(settings, 1U);
  advance(system, world, 3.0F);

  const auto& terrain = Game::Map::TerrainService::instance();
  ASSERT_TRUE(terrain.is_forbidden_world(lake.center.x(), lake.center.z()));
  for (auto* entity : collect_species(world, Species::Sheep)) {
    const auto* wildlife = entity->get_component<Engine::Core::WildlifeComponent>();
    ASSERT_NE(wildlife, nullptr);
    EXPECT_TRUE(animal_can_stand(wildlife->target_x, wildlife->target_z));
  }
}

TEST_F(WildlifeSystemTest, GrazingSheepTurnAtAnAnimalsPaceNotAWeatherVanes) {
  World world;
  WildlifeSystem system;
  Game::Systems::MovementPipeline movement;
  system.configure(make_settings(), 1U);
  system.update(&world, 0.05F);

  auto sheep = collect_species(world, Species::Sheep);
  ASSERT_FALSE(sheep.empty());

  std::vector<std::pair<Engine::Core::TransformComponent*, float>> watched;
  watched.reserve(sheep.size());
  for (auto* animal : sheep) {
    auto* transform = animal->get_component<Engine::Core::TransformComponent>();
    ASSERT_NE(transform, nullptr);
    watched.emplace_back(transform, transform->rotation.y);
  }

  constexpr float k_step = 1.0F / 60.0F;
  constexpr float k_max_sheep_turn_degrees_per_second = 240.0F;
  float fastest = 0.0F;
  for (int tick = 0; tick < 60 * 60; ++tick) {
    system.update(&world, k_step);
    movement.update(&world, k_step);
    for (auto& [transform, previous] : watched) {
      float const turned = std::fabs(
          std::fmod((transform->rotation.y - previous + 540.0F), 360.0F) - 180.0F);
      fastest = std::max(fastest, turned / k_step);
      previous = transform->rotation.y;
    }
  }

  EXPECT_LT(fastest, k_max_sheep_turn_degrees_per_second)
      << "a sheep that snaps round faster than this reads as a glitch, not an animal";
}

TEST_F(WildlifeSystemTest, AWanderingSheepKeepsTheDestinationItPicked) {
  World world;
  WildlifeSystem system;
  Game::Systems::MovementPipeline movement;
  system.configure(make_settings(), 1U);
  system.update(&world, 0.05F);

  auto sheep = collect_species(world, Species::Sheep);
  ASSERT_FALSE(sheep.empty());

  struct Walk {
    bool had_target{false};
    float goal_x{0.0F};
    float goal_z{0.0F};
  };
  std::vector<Walk> walks(sheep.size());

  constexpr float k_step = 1.0F / 60.0F;
  int departures = 0;
  int goal_changes = 0;
  for (int tick = 0; tick < 60 * 60; ++tick) {
    system.update(&world, k_step);
    movement.update(&world, k_step);
    for (std::size_t index = 0; index < sheep.size(); ++index) {
      auto* walk = sheep[index]->get_component<Engine::Core::MovementComponent>();
      ASSERT_NE(walk, nullptr);
      Walk& previous = walks[index];
      if (!walk->get_has_target()) {
        previous.had_target = false;
        continue;
      }
      if (!previous.had_target) {
        ++departures;
      } else {
        float const dx = walk->get_goal_x() - previous.goal_x;
        float const dz = walk->get_goal_y() - previous.goal_z;
        if ((dx * dx) + (dz * dz) > 0.25F) {
          ++goal_changes;
        }
      }
      previous.had_target = true;
      previous.goal_x = walk->get_goal_x();
      previous.goal_z = walk->get_goal_y();
    }
  }

  ASSERT_GT(departures, 0);
  EXPECT_LE(goal_changes, departures / 4)
      << "a herd that re-rolls its destination mid-walk swings between headings: "
      << goal_changes << " changes across " << departures << " walks";
}

TEST_F(WildlifeSystemTest, SerializedStateRestoresGroupsAndFlocks) {
  World world;
  WildlifeSystem system;
  WildlifeSettings settings = make_settings();
  settings.birds.enabled = true;
  settings.birds.group_count = 1;
  settings.birds.group_size_min = 3;
  settings.birds.group_size_max = 3;
  settings.birds.spawn_areas = {{0.0F, 0.0F, 3.0F}};
  system.configure(settings, 1U);
  advance(system, world, 2.0F);

  const QJsonObject state = system.serialize_state();
  ASSERT_TRUE(state.contains("groups"));
  ASSERT_TRUE(state.contains("birds"));

  const auto expected_groups = system.groups();
  const auto expected_birds = Game::Wildlife::BirdFlockManager::instance().birds();

  WildlifeSystem restored;
  restored.configure(settings, 1U);
  restored.restore_state(state);

  ASSERT_EQ(restored.groups().size(), expected_groups.size());
  for (std::size_t index = 0; index < expected_groups.size(); ++index) {
    EXPECT_EQ(restored.groups()[index].id, expected_groups[index].id);
    EXPECT_EQ(restored.groups()[index].species, expected_groups[index].species);
    EXPECT_EQ(restored.groups()[index].desired_size,
              expected_groups[index].desired_size);
    EXPECT_FLOAT_EQ(restored.groups()[index].home_x, expected_groups[index].home_x);
  }

  const auto& restored_birds = Game::Wildlife::BirdFlockManager::instance().birds();
  ASSERT_EQ(restored_birds.size(), expected_birds.size());
  for (std::size_t index = 0; index < restored_birds.size(); ++index) {
    EXPECT_FLOAT_EQ(restored_birds[index].x, expected_birds[index].x);
    EXPECT_FLOAT_EQ(restored_birds[index].z, expected_birds[index].z);

    EXPECT_FLOAT_EQ(restored_birds[index].glide, expected_birds[index].glide);
    EXPECT_FLOAT_EQ(restored_birds[index].bank, expected_birds[index].bank);
  }
}

TEST_F(WildlifeSystemTest, RestoredSystemDoesNotDuplicateThePopulation) {
  World world;
  WildlifeSystem system;
  system.configure(make_settings(), 1U);
  advance(system, world, 1.0F);
  const QJsonObject state = system.serialize_state();

  WildlifeSystem restored;
  restored.configure(make_settings(), 1U);
  restored.restore_state(state);
  advance(restored, world, 1.0F);

  EXPECT_EQ(count_species(world, Species::Sheep), 4);
}

TEST_F(WildlifeSystemTest, AMapThatNeverAuthoredWildlifeStillGetsAPopulation) {
  Game::Map::MapDefinition map_definition;
  QString error;
  ASSERT_TRUE(Game::Map::MapLoader::load_from_json_file(
      QStringLiteral("assets/maps/map_rivers.json"), map_definition, &error))
      << error.toStdString();
  ASSERT_TRUE(map_definition.wildlife.enabled);

  Game::Map::TerrainService::instance().initialize(map_definition);
  Game::Systems::NavGrid::initialize(map_definition.grid.width,
                                     map_definition.grid.height);

  World world;
  WildlifeSystem system;
  system.configure(map_definition);
  advance(system, world, 1.0F);

  EXPECT_GT(count_species(world, Species::Sheep), 0)
      << "derived spawn areas landed on ground the spawner refuses";
  EXPECT_GT(count_species(world, Species::Wolf), 0);

  for (auto* entity : world.collect_entities_with<Engine::Core::WildlifeComponent>()) {
    const auto* transform = entity->get_component<Engine::Core::TransformComponent>();
    ASSERT_NE(transform, nullptr);
    EXPECT_TRUE(animal_can_stand(transform->position.x, transform->position.z));
  }
}

TEST_F(WildlifeSystemTest, ShippedForestMapPopulatesEverySpeciesItEnables) {
  Game::Map::MapDefinition map_definition;
  QString error;
  ASSERT_TRUE(Game::Map::MapLoader::load_from_json_file(
      QStringLiteral("assets/maps/map_forest.json"), map_definition, &error))
      << error.toStdString();
  ASSERT_TRUE(map_definition.wildlife.enabled);

  Game::Map::TerrainService::instance().initialize(map_definition);
  Game::Systems::NavGrid::initialize(map_definition.grid.width,
                                     map_definition.grid.height);

  World world;
  WildlifeSystem system;
  system.configure(map_definition);
  advance(system, world, 1.0F);

  EXPECT_GT(count_species(world, Species::Sheep), 0);
  EXPECT_GT(count_species(world, Species::Wolf), 0);

  bool birds_seen = false;
  for (int slice = 0; slice < 60 && !birds_seen; ++slice) {
    advance(system, world, 2.0F);
    birds_seen = !Game::Wildlife::BirdFlockManager::instance().birds().empty();
  }
  EXPECT_TRUE(birds_seen) << "no flyover crossed the map in two minutes";

  for (auto* entity : world.collect_entities_with<Engine::Core::WildlifeComponent>()) {
    const auto* transform = entity->get_component<Engine::Core::TransformComponent>();
    ASSERT_NE(transform, nullptr);
    EXPECT_TRUE(animal_can_stand(transform->position.x, transform->position.z));
  }
}

TEST_F(WildlifeSystemTest, WolfPacksArriveOnScheduleRatherThanAtMissionStart) {
  World world;
  WildlifeSystem system;

  WildlifeSettings settings = make_settings();
  settings.wolves.enabled = true;
  settings.wolves.group_count = 0;
  settings.wolves.roam_radius = 10.0F;
  settings.wolves.waves = {
      {.timing = 5.0F,
       .pack_size = 3,
       .area = {14.0F, 0.0F, 3.0F},
       .label = "First pack"},
      {.timing = 12.0F, .pack_size = 2, .area = {-14.0F, 0.0F, 3.0F}, .label = ""},
  };
  Game::Wildlife::sanitize(settings);
  system.configure(settings, 7U);

  advance(system, world, 1.0F);
  EXPECT_EQ(count_species(world, Species::Wolf), 0)
      << "a scheduled pack must not be on the field at mission start";

  advance(system, world, 6.0F);
  EXPECT_EQ(count_species(world, Species::Wolf), 3);

  advance(system, world, 7.0F);
  EXPECT_EQ(count_species(world, Species::Wolf), 5)
      << "the second pack joins the first";

  const float long_ago = 30.0F;
  advance(system, world, long_ago);
  EXPECT_EQ(count_species(world, Species::Wolf), 5)
      << "each wave releases exactly once";
}

TEST_F(WildlifeSystemTest, ReleasedWolfWavesSurviveASaveLoadRoundTrip) {
  World world;
  WildlifeSystem system;

  WildlifeSettings settings = make_settings();
  settings.wolves.enabled = true;
  settings.wolves.group_count = 0;
  settings.wolves.waves = {
      {.timing = 2.0F, .pack_size = 3, .area = {14.0F, 0.0F, 3.0F}, .label = ""}};
  Game::Wildlife::sanitize(settings);
  system.configure(settings, 7U);

  advance(system, world, 4.0F);
  ASSERT_EQ(count_species(world, Species::Wolf), 3);

  const auto state = system.serialize_state();

  WildlifeSystem restored;
  restored.configure(settings, 7U);
  restored.restore_state(state);
  advance(restored, world, 10.0F);

  EXPECT_EQ(count_species(world, Species::Wolf), 3)
      << "a restored mission must not release an already-spent pack again";
}

auto map_with_one_start(Game::Units::SpawnType type) -> Game::Map::MapDefinition {
  Game::Map::MapDefinition map;
  map.grid.width = 240;
  map.grid.height = 240;
  map.grid.tile_size = 1.0F;
  map.coordSystem = Game::Map::CoordSystem::Grid;
  Game::Map::UnitSpawn spawn;
  spawn.type = type;
  spawn.player_id = 1;
  spawn.x = 61.9F;
  spawn.z = 54.83F;
  map.spawns.push_back(spawn);
  return map;
}

auto wolves_denned_beside_the_start() -> WildlifeSettings {
  WildlifeSettings settings = Game::Wildlife::default_settings();
  settings.enabled = true;
  settings.wolves.enabled = true;
  settings.wolves.group_count = 1;
  settings.wolves.roam_radius = 26.0F;
  settings.wolves.aggression = 0.45F;
  settings.wolves.spawn_areas = {{60.0F - 119.5F, 44.0F - 119.5F, 18.0F}};
  return settings;
}

TEST(WildlifePlacementTest,
     AWolfDenAuthoredOnAStartingWorkPartyMovesOutOfHuntingRange) {
  const auto map = map_with_one_start(Game::Units::SpawnType::Builder);
  WildlifeSettings settings = wolves_denned_beside_the_start();

  Game::Wildlife::populate_missing_spawn_areas(map, settings);

  ASSERT_EQ(settings.wolves.spawn_areas.size(), 1U);
  const auto& den = settings.wolves.spawn_areas.front();
  const float start_x = map.spawns.front().x - 119.5F;
  const float start_z = map.spawns.front().z - 119.5F;
  const float hunting_reach =
      settings.wolves.roam_radius * (1.0F + Game::Wildlife::k_wolf_detect_multiplier);
  EXPECT_GE(std::hypot(den.x - start_x, den.z - start_z) - den.radius, hunting_reach)
      << "a pack anchored anywhere in its den must not sense the builders standing at "
         "their start";
}

TEST(WildlifePlacementTest, AWolfDenBesideAStartingArmyStaysWhereItWasAuthored) {
  const auto map = map_with_one_start(Game::Units::SpawnType::Spearman);
  WildlifeSettings settings = wolves_denned_beside_the_start();
  const auto authored = settings.wolves.spawn_areas.front();

  Game::Wildlife::populate_missing_spawn_areas(map, settings);

  ASSERT_EQ(settings.wolves.spawn_areas.size(), 1U);
  EXPECT_FLOAT_EQ(settings.wolves.spawn_areas.front().x, authored.x);
  EXPECT_FLOAT_EQ(settings.wolves.spawn_areas.front().z, authored.z);
  EXPECT_FLOAT_EQ(settings.wolves.spawn_areas.front().radius, authored.radius);
}

} // namespace
