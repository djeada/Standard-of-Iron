#include <algorithm>
#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <string>
#include <vector>

#include "core/component.h"
#include "core/entity.h"
#include "core/event_manager.h"
#include "core/world.h"
#include "game/command/command_queue.h"
#include "game/core/nav_profile.h"
#include "game/map/terrain_service.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/combat_system/attack_chase.h"
#include "game/systems/combat_system/attack_processor.h"
#include "game/systems/combat_system/combat_action_processor.h"
#include "game/systems/combat_system/combat_hit_resolver.h"
#include "game/systems/combat_system/combat_utils.h"
#include "game/systems/combat_system/iron_dragon_breath.h"
#include "game/systems/default_content.h"
#include "game/systems/formation_combat_geometry.h"
#include "game/systems/movement/command_service.h"
#include "game/systems/nation_registry.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/pathfinding.h"
#include "game/systems/owner_registry.h"
#include "game/systems/projectile_system.h"
#include "game/systems/runtime_system_registry.h"
#include "units/factory.h"
#include "units/iron_dragon_geometry.h"
#include "units/unit.h"

namespace {

using Engine::Core::AttackComponent;
using Engine::Core::CreaturePresentationComponent;
using Engine::Core::TransformComponent;
using Engine::Core::UnitComponent;

class MeleeEngagementTest : public ::testing::Test {
protected:
  Game::Command::ScopedImmediateDispatch immediate_orders;

  void SetUp() override {
    auto& owners = Game::Systems::OwnerRegistry::instance();
    owners.clear();
    owners.register_owner_with_id(1, Game::Systems::OwnerType::Player, "Player");
    owners.set_owner_team(1, 1);
    owners.register_owner_with_id(2, Game::Systems::OwnerType::AI, "Enemy");
    owners.set_owner_team(2, 2);
    owners.set_local_player_id(1);

    auto& nations = Game::Systems::NationRegistry::instance();
    nations.clear();
    Game::Systems::initialize_default_content(nations);

    Game::Map::MapDefinition map_definition;
    map_definition.grid.width = 48;
    map_definition.grid.height = 48;
    map_definition.grid.tile_size = 1.0F;
    map_definition.biome.procedural_boulders_enabled = false;
    map_definition.biome.procedural_iron_ore_enabled = false;
    map_definition.biome.procedural_trees_enabled = false;
    Game::Map::TerrainService::instance().initialize(map_definition);
    Game::Systems::NavGrid::initialize(48, 48);

    registry = std::make_shared<Game::Units::UnitFactoryRegistry>();
    Game::Units::register_built_in_units(*registry);
  }

  void TearDown() override {
    Game::Systems::BuildingCollisionRegistry::instance().clear();
    Game::Map::TerrainService::instance().clear();
    Game::Systems::NationRegistry::instance().clear();
    Game::Systems::OwnerRegistry::instance().clear();
  }

  auto spawn(Engine::Core::World& world,
             Game::Units::SpawnType type,
             int owner_id,
             const QVector3D& position,
             Game::Systems::NationID nation) -> Engine::Core::Entity* {
    Game::Units::SpawnParams params;
    params.position = position;
    params.player_id = owner_id;
    params.spawn_type = type;
    params.nation_id = nation;
    params.is_initial_spawn = true;
    auto unit = registry->create(type, world, params);
    if (!unit) {
      return nullptr;
    }
    auto* entity = world.get_entity(unit->id());
    if (entity != nullptr) {
      if (auto* unit_comp = entity->get_component<UnitComponent>()) {

        unit_comp->render_individuals_per_unit_override = 1;
      }
    }
    return entity;
  }

  auto spawn_formation(Engine::Core::World& world,
                       Game::Units::SpawnType type,
                       int owner_id,
                       const QVector3D& position,
                       Game::Systems::NationID nation) -> Engine::Core::Entity* {
    Game::Units::SpawnParams params;
    params.position = position;
    params.player_id = owner_id;
    params.spawn_type = type;
    params.nation_id = nation;
    params.is_initial_spawn = true;
    auto unit = registry->create(type, world, params);
    if (!unit) {
      return nullptr;
    }
    return world.get_entity(unit->id());
  }

  static void order_attack(Engine::Core::Entity& attacker,
                           const Engine::Core::Entity& target) {
    auto* attack_target = attacker.add_component<Engine::Core::AttackTargetComponent>();
    attack_target->target_id = target.get_id();
    attack_target->should_chase = true;
  }

  static auto separation(const Engine::Core::Entity& first,
                         const Engine::Core::Entity& second) -> float {
    const auto* from = first.get_component<TransformComponent>();
    const auto* to = second.get_component<TransformComponent>();
    if (from == nullptr || to == nullptr) {
      return 0.0F;
    }
    return std::hypot(to->position.x - from->position.x,
                      to->position.z - from->position.z);
  }

  static auto strike_distance(const Engine::Core::Entity& attacker,
                              const Engine::Core::Entity& target) -> float {
    auto const geometry =
        Game::Systems::FormationCombat::contact_geometry(attacker, target);
    return Game::Systems::FormationCombat::single_combat_strike_distance(
        attacker, target, geometry);
  }

  std::shared_ptr<Game::Units::UnitFactoryRegistry> registry;
};

struct DuelCase {
  Game::Units::SpawnType attacker;
  Game::Units::SpawnType defender;
  const char* name;
};

class MeleeDuelDistanceTest : public MeleeEngagementTest,
                              public ::testing::WithParamInterface<DuelCase> {};

struct MixedMeleeCase {
  Game::Units::SpawnType opponent;
  bool formation;
  bool reciprocal_order;
  const char* name;
};

class MixedMeleeEngagementTest : public MeleeEngagementTest,
                                 public ::testing::WithParamInterface<MixedMeleeCase> {
};

struct BareHandedCase {
  Game::Units::SpawnType defender;
  const char* name;
};

class BareHandedMeleeTest : public MeleeEngagementTest,
                            public ::testing::WithParamInterface<BareHandedCase> {};

auto sanitized_case_name(const char* name) -> std::string {
  std::string sanitized(name);
  for (char& character : sanitized) {
    if (character == ' ') {
      character = '_';
    }
  }
  return sanitized;
}

} // namespace

TEST_P(MixedMeleeEngagementTest, BothSidesKeepFightingAfterClosing) {
  Engine::Core::World world;
  Game::Systems::register_runtime_systems(world);
  auto* swordsmen = GetParam().formation
                        ? spawn_formation(world,
                                          Game::Units::SpawnType::Swordsman,
                                          1,
                                          {-6.0F, 0.0F, 0.0F},
                                          Game::Systems::NationID::RomanRepublic)
                        : spawn(world,
                                Game::Units::SpawnType::Swordsman,
                                1,
                                {-6.0F, 0.0F, 0.0F},
                                Game::Systems::NationID::RomanRepublic);
  auto* opponent = spawn(world,
                         GetParam().opponent,
                         2,
                         {6.0F, 0.0F, 0.0F},
                         Game::Systems::NationID::Carthage);
  ASSERT_NE(swordsmen, nullptr);
  ASSERT_NE(opponent, nullptr);
  for (auto* fighter : {swordsmen, opponent}) {
    auto* unit = fighter->get_component<UnitComponent>();
    unit->health = unit->max_health = 100000;
  }
  order_attack(*swordsmen, *opponent);
  if (GetParam().reciprocal_order) {
    order_attack(*opponent, *swordsmen);
  }

  for (int tick = 0; tick < 200; ++tick) {
    world.update(0.05F);
  }
  // Ten seconds a window. A commander ringed by a squad lands a blow every few
  // seconds, not every second: measured over sixty five-second windows he went
  // without one in three to six of them, so a five-second window passed or
  // failed on which three the run happened to sample.
  for (int window = 0; window < 3; ++window) {
    // Promotion can raise a fighter's HP while it is taking hits.
    bool swordsmen_hit = false;
    bool opponent_hit = false;
    const Engine::Core::ScopedEventSubscription<Engine::Core::CombatHitEvent> hits(
        [&](const Engine::Core::CombatHitEvent& event) {
          swordsmen_hit |= event.target_id == swordsmen->get_id() && event.damage > 0;
          opponent_hit |= event.target_id == opponent->get_id() && event.damage > 0;
        });
    bool swordsmen_attacked = false;
    bool opponent_attacked = false;
    for (int tick = 0; tick < 200; ++tick) {
      world.update(0.05F);
      auto const* swordsmen_pose =
          swordsmen->get_component<CreaturePresentationComponent>();
      auto const* opponent_pose =
          opponent->get_component<CreaturePresentationComponent>();
      swordsmen_attacked |= swordsmen_pose != nullptr && swordsmen_pose->is_attacking;
      opponent_attacked |= opponent_pose != nullptr && opponent_pose->is_attacking;
    }
    SCOPED_TRACE(::testing::Message() << "window " << window << ", separation "
                                      << separation(*swordsmen, *opponent));
    EXPECT_TRUE(swordsmen_hit);
    EXPECT_TRUE(opponent_hit);
    EXPECT_TRUE(swordsmen_attacked);
    EXPECT_TRUE(opponent_attacked);
  }
}

INSTANTIATE_TEST_SUITE_P(
    Matchups,
    MixedMeleeEngagementTest,
    ::testing::Values(
        MixedMeleeCase{Game::Units::SpawnType::Elephant,
                       false,
                       false,
                       "swordsman_attacks_elephant"},
        MixedMeleeCase{
            Game::Units::SpawnType::Elephant, false, true, "swordsman_duels_elephant"},
        MixedMeleeCase{
            Game::Units::SpawnType::Elephant, true, false, "squad_attacks_elephant"},
        MixedMeleeCase{
            Game::Units::SpawnType::Elephant, true, true, "squad_duels_elephant"},
        MixedMeleeCase{Game::Units::SpawnType::CarthageSwordCommander,
                       false,
                       false,
                       "swordsman_attacks_commander"},
        MixedMeleeCase{Game::Units::SpawnType::CarthageSwordCommander,
                       false,
                       true,
                       "swordsman_duels_commander"},
        MixedMeleeCase{Game::Units::SpawnType::CarthageSwordCommander,
                       true,
                       false,
                       "squad_attacks_commander"},
        MixedMeleeCase{Game::Units::SpawnType::CarthageSwordCommander,
                       true,
                       true,
                       "squad_duels_commander"}),
    [](const testing::TestParamInfo<MixedMeleeCase>& info) { return info.param.name; });

TEST_F(MeleeEngagementTest, IronDragonReleasesFireFromItsJawsAndBurnsEnemyRanks) {
  using namespace Game::Systems;
  namespace Dragon = Game::Units::IronDragonGeometry;
  Engine::Core::World world;
  world.add_system(std::make_unique<ProjectileSystem>());
  auto* dragon = spawn(world,
                       Game::Units::SpawnType::IronDragon,
                       1,
                       {0.0F, 0.0F, 0.0F},
                       NationID::IronSepulcher);
  ASSERT_NE(dragon, nullptr);
  EXPECT_TRUE(world.has<Engine::Core::UndeadComponent>(dragon->get_id()));
  auto const* attack = world.try_get<AttackComponent>(dragon->get_id());
  ASSERT_NE(attack, nullptr);
  EXPECT_FALSE(attack->can_melee);
  auto const soldier = [&](float x, int owner) {
    auto* entity = world.create_entity();
    world.emplace<TransformComponent>(entity->get_id(), x, 0.0F, 6.0F);
    auto* unit = world.emplace<UnitComponent>(entity->get_id(), 200, 200, 1.0F, 12.0F);
    unit->owner_id = owner;
    unit->render_individuals_per_unit_override = 1;
    return entity;
  };
  auto* front = soldier(0.0F, 2);
  auto* flank = soldier(1.5F, 2);
  auto* ally = soldier(-1.0F, 1);
  auto const query = Combat::build_combat_query_context(&world);
  Combat::process_attacks(&world, query, 0.05F);
  auto* projectiles = world.get_system<ProjectileSystem>();
  ASSERT_NE(projectiles, nullptr);
  EXPECT_TRUE(projectiles->projectiles().empty());
  auto* state = world.try_get<Engine::Core::CombatStateComponent>(dragon->get_id());
  auto const* action =
      world.try_get<Engine::Core::RpgCommanderActionComponent>(dragon->get_id());
  ASSERT_NE(action, nullptr);
  float const windup = action->action_duration * Dragon::k_breath_release;
  EXPECT_GT(windup, 1.F);
  Combat::process_authored_combat_action(&world, *dragon, state, windup - .01F);
  EXPECT_TRUE(projectiles->projectiles().empty());
  Combat::process_authored_combat_action(&world, *dragon, state, .02F);
  ASSERT_EQ(projectiles->projectiles().size(), 1U);
  auto const& shot = projectiles->projectiles().front();
  EXPECT_EQ(shot->get_kind(), ProjectileKind::Fireball);
  EXPECT_EQ(shot->get_target_id(), front->get_id());
  auto const* breath =
      world.try_get<Engine::Core::SpecialAttackComponent>(dragon->get_id());
  ASSERT_NE(breath, nullptr);
  EXPECT_FLOAT_EQ(shot->get_scale(), breath->splash_radius);
  EXPECT_FLOAT_EQ(shot->get_start().y(), Dragon::k_mouth_height);
  EXPECT_FLOAT_EQ(shot->get_start().z(), Dragon::k_mouth_forward);
  EXPECT_EQ(world.try_get<UnitComponent>(front->get_id())->health, 200);
  projectiles->update(&world, 1.0F);
  EXPECT_LT(world.try_get<UnitComponent>(front->get_id())->health, 200);
  EXPECT_LT(world.try_get<UnitComponent>(flank->get_id())->health, 200);
  EXPECT_TRUE(world.has<Engine::Core::BurningStatusComponent>(flank->get_id()));
  EXPECT_EQ(world.try_get<UnitComponent>(ally->get_id())->health, 200);
  EXPECT_FALSE(world.has<Engine::Core::BurningStatusComponent>(ally->get_id()));
  EXPECT_EQ(world.entities_with<Engine::Core::FirePatchComponent>().size(), 1U);
}

TEST_F(MeleeEngagementTest, ScatteringLeavesTheDragonBurningEmptyGround) {
  using namespace Game::Systems;
  using namespace Engine::Core;
  World world;
  world.add_system(std::make_unique<ProjectileSystem>());
  auto* dragon = spawn(
      world, Game::Units::SpawnType::IronDragon, 2, {0, 0, 0}, NationID::IronSepulcher);
  ASSERT_NE(dragon, nullptr);
  auto const enemy = world.create_entity()->get_id();
  world.emplace<TransformComponent>(enemy, 0.F, 0.F, 6.F);
  auto* unit = world.emplace<UnitComponent>(enemy, 200, 200, 1.F, 12.F);
  unit->owner_id = 1;
  unit->render_individuals_per_unit_override = 1;
  auto const query = Combat::build_combat_query_context(&world);
  Combat::process_attacks(&world, query, .05F);
  auto const* fire = world.try_get<SpecialAttackComponent>(dragon->get_id());
  ASSERT_NE(fire, nullptr);
  ASSERT_TRUE(fire->breath_target);
  EXPECT_EQ(*fire->breath_target, QVector3D(0, 0, 6));

  // Escape both the marked ground and the dragon's range during the wind-up.
  world.try_get<TransformComponent>(enemy)->position.x = 8.F;
  Combat::process_attacks(&world, query, .3F);
  auto* state = world.try_get<CombatStateComponent>(dragon->get_id());
  Combat::process_authored_combat_action(&world, *dragon, state, 1.15F);
  auto* projectiles = world.get_system<ProjectileSystem>();
  ASSERT_NE(projectiles, nullptr);
  ASSERT_EQ(projectiles->projectiles().size(), 1U);
  auto const& shot = projectiles->projectiles().front();
  EXPECT_FLOAT_EQ(shot->get_end().x(), 0.F);
  EXPECT_FLOAT_EQ(shot->get_end().z(), 6.F);
  projectiles->update(&world, 1.F);
  EXPECT_EQ(world.try_get<UnitComponent>(enemy)->health, 200);
  EXPECT_FALSE(world.has<BurningStatusComponent>(enemy));
  EXPECT_EQ(world.entities_with<FirePatchComponent>().size(), 1U);
}

TEST_F(MeleeEngagementTest, DragonChoosesVisibleGroupsButRespectsExplicitOrders) {
  using namespace Game::Systems;
  using namespace Engine::Core;
  World world;
  auto make_unit = [&](int owner, float x, float z) {
    auto* entity = world.create_entity();
    world.emplace<TransformComponent>(entity->get_id(), x, 0.F, z);
    auto* unit = world.emplace<UnitComponent>(entity->get_id(), 200, 200, 1.F, 12.F);
    unit->owner_id = owner;
    unit->render_individuals_per_unit_override = 1;
    return entity;
  };
  auto* dragon = make_unit(1, 0.F, 0.F);
  auto const id = dragon->get_id();
  world.try_get<UnitComponent>(id)->spawn_type = Game::Units::SpawnType::IronDragon;
  world.emplace<SpecialAttackComponent>(id)->splash_radius = 2.8F;
  world.emplace<AttackComponent>(id, 7.5F, 60, 2.8F);
  auto* scout = make_unit(2, 0.F, 1.F);
  make_unit(1, 0.F, 1.2F);
  auto* hidden = make_unit(2, 0.F, 1.5F);
  world.emplace<ForestCoverComponent>(hidden->get_id())->concealed = true;
  auto* centre = make_unit(2, 0.F, 6.F);
  make_unit(2, 1.5F, 6.F);
  auto const query = Combat::build_combat_query_context(&world);
  EXPECT_EQ(Combat::dragon_breath_target(query, *dragon, *scout, 7.5F), centre);

  auto* order = world.emplace<AttackTargetComponent>(id);
  order->target_id = scout->get_id();
  order->is_player_command = true;
  EXPECT_EQ(Combat::dragon_breath_target(query, *dragon, *scout, 7.5F), scout);
}

TEST_F(MeleeEngagementTest, DragonBanksOnceAfterReleaseAndNeverWhileHolding) {
  using namespace Game::Systems;
  using namespace Engine::Core;
  World world;
  auto* dragon = world.create_entity();
  auto const id = dragon->get_id();
  auto* unit = world.emplace<UnitComponent>(id, 1100, 1100, 4.5F, 18.F);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::IronDragon;
  world.emplace<AIControlledComponent>(id);
  world.emplace<AttackComponent>(id, 7.5F, 60, 2.8F);
  world.emplace<TransformComponent>(id, 0.F, 0.F, 0.F);
  world.emplace<SpecialAttackComponent>(id);
  auto* target = world.create_entity();
  auto const foe = target->get_id();
  auto* enemy = world.emplace<UnitComponent>(foe, 200, 200, 1.F, 12.F);
  enemy->owner_id = 2;
  enemy->render_individuals_per_unit_override = 1;
  world.emplace<TransformComponent>(foe, 0.F, 0.F, 6.F);
  world.emplace<AttackTargetComponent>(id)->target_id = foe;
  auto* action = world.emplace<RpgCommanderActionComponent>(id);
  action->active_target_id = foe;
  action->action_running = true;
  Combat::commit_dragon_breath(world, *dragon, *target);
  std::vector<CommandService::MoveIntent> intents;
  EXPECT_TRUE(Combat::continue_dragon_pass(world, *dragon, false, intents));
  EXPECT_TRUE(intents.empty());
  action->action_running = false;
  action->action_completed = true;
  action->last_hit_target_id = foe;
  EXPECT_TRUE(Combat::continue_dragon_pass(world, *dragon, false, intents));
  EXPECT_TRUE(Combat::continue_dragon_pass(world, *dragon, false, intents));
  ASSERT_EQ(intents.size(), 1U);
  EXPECT_GT(std::abs(intents.front().target.x()), 2.F);
  EXPECT_LT((intents.front().target - QVector3D(0, 0, 6)).length(), 7.5F);
  EXPECT_FALSE(Combat::continue_dragon_pass(world, *dragon, true, intents));

  action->action_running = true;
  Combat::commit_dragon_breath(world, *dragon, *target);
  action->action_running = false;
  world.emplace<HoldModeComponent>(id)->active = true;
  EXPECT_FALSE(Combat::continue_dragon_pass(world, *dragon, false, intents));
  EXPECT_EQ(intents.size(), 1U);
}

TEST(IronDragonPassTest, FirePatchHonoursTheMarkedRadiusAndExcludesFlyers) {
  using namespace Engine::Core;
  World world;
  auto* embers = world.create_entity();
  auto const id = embers->get_id();
  world.emplace<TransformComponent>(id, 0.F, 0.F, 0.F);
  auto* fire = world.emplace<FirePatchComponent>(id);
  fire->centre_only = true;
  fire->radius = 2.1F;
  fire->attacker_owner_id = 1;
  auto* target = world.create_entity();
  auto* unit = world.emplace<UnitComponent>(target->get_id(), 200, 200, 1.F, 12.F);
  unit->owner_id = 2;
  auto* at = world.emplace<TransformComponent>(target->get_id(), 2.11F, 0.F, 0.F);
  auto const burns = [&] {
    return Game::Systems::Combat::apply_fire_patch_contact_effect(
        &world, *embers, *target);
  };
  EXPECT_FALSE(burns());
  at->position.x = 2.09F;
  unit->spawn_type = Game::Units::SpawnType::IronDragon;
  EXPECT_FALSE(burns());
  unit->spawn_type = Game::Units::SpawnType::Archer;
  EXPECT_TRUE(burns());
  EXPECT_TRUE(world.has<BurningStatusComponent>(target->get_id()));
}

TEST(IronDragonPassTest, MissileAimFollowsTheAttackClockAndReturnsToCruise) {
  namespace Dragon = Game::Units::IronDragonGeometry;
  using Game::Systems::Combat::missile_target_height;
  Engine::Core::StandaloneEntity dragon(1);
  auto* unit = dragon->add_component<UnitComponent>();
  unit->spawn_type = Game::Units::SpawnType::IronDragon;
  auto height = [&] {
    return missile_target_height(&dragon.entity(), .85F);
  };
  EXPECT_FLOAT_EQ(height(), Dragon::k_flight_height);
  auto* action = dragon->add_component<Engine::Core::RpgCommanderActionComponent>();
  action->action_running = true;
  action->normalized_action_time = Dragon::k_breath_release;
  EXPECT_FLOAT_EQ(height(), Dragon::flight_height(Dragon::k_breath_release));
  EXPECT_LT(height(), Dragon::k_flight_height - 2.F);
  action->action_running = false;
  EXPECT_FLOAT_EQ(height(), Dragon::k_flight_height);
  unit->spawn_type = Game::Units::SpawnType::Archer;
  EXPECT_FLOAT_EQ(height(), .85F);
}

TEST_F(MeleeEngagementTest, IronDragonEscapesMeleeButArchersCanShootItDown) {
  using namespace Game::Systems;
  using Game::Units::SpawnType;
  Engine::Core::World world;
  world.add_system(std::make_unique<ProjectileSystem>());
  auto* dragon =
      spawn(world, SpawnType::IronDragon, 2, {0, 0, 0}, NationID::IronSepulcher);
  auto* sword =
      spawn(world, SpawnType::Swordsman, 1, {0, 0, 0.1F}, NationID::RomanRepublic);
  auto* archer =
      spawn(world, SpawnType::Archer, 1, {0, 0, -5}, NationID::RomanRepublic);
  ASSERT_NE(dragon, nullptr);
  ASSERT_NE(sword, nullptr);
  ASSERT_NE(archer, nullptr);
  order_attack(*sword, *dragon);
  order_attack(*archer, *dragon);
  auto* bow = world.try_get<AttackComponent>(archer->get_id());
  ASSERT_NE(bow, nullptr);
  bow->time_since_last = bow->cooldown;
  auto const query = Combat::build_combat_query_context(&world);
  Combat::process_attacks(&world, query, 0.05F);
  EXPECT_FALSE(world.try_get<AttackComponent>(sword->get_id())->in_melee_lock);
  EXPECT_FALSE(world.has<Engine::Core::AttackTargetComponent>(sword->get_id()));
  EXPECT_FALSE(Combat::is_in_range(sword, dragon, 1.5F));
  EXPECT_TRUE(Combat::is_ranged_mode(world.try_get<AttackComponent>(dragon->get_id())));

  auto* state = world.try_get<Engine::Core::CombatStateComponent>(archer->get_id());
  Combat::process_authored_combat_action(&world, *archer, state, 0.5F);
  auto* projectiles = world.get_system<ProjectileSystem>();
  ASSERT_NE(projectiles, nullptr);
  ASSERT_FALSE(projectiles->projectiles().empty());
  for (auto const& arrow : projectiles->projectiles()) {
    EXPECT_EQ(arrow->get_target_id(), dragon->get_id());
    EXPECT_GT(arrow->get_end().y(), 2.0F);
  }
  auto const* health = world.try_get<UnitComponent>(dragon->get_id());
  int const before = health->health;
  projectiles->update(&world, 1.0F);
  EXPECT_LT(health->health, before);
}

TEST_F(MeleeEngagementTest, SwordsmanReachesAnElephantWithoutWaitingForItsAttack) {
  Engine::Core::World world;
  Game::Systems::register_runtime_systems(world);
  auto* swordsman = spawn(world,
                          Game::Units::SpawnType::Swordsman,
                          1,
                          {-6.0F, 0.0F, 0.0F},
                          Game::Systems::NationID::RomanRepublic);
  auto* elephant = spawn(world,
                         Game::Units::SpawnType::Elephant,
                         2,
                         {6.0F, 0.0F, 0.0F},
                         Game::Systems::NationID::Carthage);
  ASSERT_NE(swordsman, nullptr);
  ASSERT_NE(elephant, nullptr);
  elephant->add_component<Engine::Core::HoldModeComponent>()->active = true;
  auto* elephant_attack = elephant->get_component<AttackComponent>();
  elephant_attack->melee_cooldown = 10000.0F;
  elephant_attack->time_since_last = 0.0F;
  auto* elephant_unit = elephant->get_component<UnitComponent>();
  elephant_unit->health = elephant_unit->max_health = 100000;
  order_attack(*swordsman, *elephant);
  for (int tick = 0; tick < 300; ++tick) {
    world.update(0.05F);
  }
  EXPECT_LT(elephant_unit->health, elephant_unit->max_health)
      << "the swordsman stopped " << separation(*swordsman, *elephant)
      << " metres away and waited for the elephant to initiate contact";
}

TEST_P(MeleeDuelDistanceTest, DuellistsCloseToWeaponContactBeforeSwinging) {
  Engine::Core::World world;
  Game::Systems::register_runtime_systems(world);

  auto* attacker = spawn(world,
                         GetParam().attacker,
                         1,
                         QVector3D(-5.0F, 0.0F, 0.0F),
                         Game::Systems::NationID::RomanRepublic);
  auto* defender = spawn(world,
                         GetParam().defender,
                         2,
                         QVector3D(0.0F, 0.0F, 0.0F),
                         Game::Systems::NationID::Carthage);
  ASSERT_NE(attacker, nullptr);
  ASSERT_NE(defender, nullptr);

  auto* attacker_unit = attacker->get_component<UnitComponent>();
  auto* defender_unit = defender->get_component<UnitComponent>();
  ASSERT_NE(attacker_unit, nullptr);
  ASSERT_NE(defender_unit, nullptr);

  attacker_unit->health = attacker_unit->max_health = 100000;
  defender_unit->health = defender_unit->max_health = 100000;

  order_attack(*attacker, *defender);

  float closest = 1000.0F;
  bool struck = false;
  for (int tick = 0; tick < 300; ++tick) {
    world.update(0.05F);
    closest = std::min(closest, separation(*attacker, *defender));
    const auto* presentation = attacker->get_component<CreaturePresentationComponent>();
    struck = struck || (presentation != nullptr && presentation->is_attacking);
  }

  const float settled = separation(*attacker, *defender);
  const float allowed = strike_distance(*attacker, *defender);

  EXPECT_TRUE(struck) << GetParam().name << " never threw a blow (settled at "
                      << settled << ", reach " << allowed << ", closest " << closest
                      << ")";
  EXPECT_LE(settled, allowed + 0.15F) << GetParam().name << " stopped at " << settled
                                      << " but only reaches " << allowed;
  EXPECT_GE(closest, 0.4F) << GetParam().name << " walked through its enemy";
}

INSTANTIATE_TEST_SUITE_P(
    Matchups,
    MeleeDuelDistanceTest,
    ::testing::Values(DuelCase{Game::Units::SpawnType::Swordsman,
                               Game::Units::SpawnType::GravePriest,
                               "swordsman vs caster"},
                      DuelCase{Game::Units::SpawnType::Swordsman,
                               Game::Units::SpawnType::Swordsman,
                               "swordsman duel"},
                      DuelCase{Game::Units::SpawnType::Spearman,
                               Game::Units::SpawnType::Swordsman,
                               "spearman vs swordsman"},
                      DuelCase{Game::Units::SpawnType::RomanVeteranConsul,
                               Game::Units::SpawnType::CarthageSwordCommander,
                               "commander duel"},
                      DuelCase{Game::Units::SpawnType::CarthageSpearCommander,
                               Game::Units::SpawnType::RomanFieldCommander,
                               "spear commander vs bow commander"}),
    [](const testing::TestParamInfo<DuelCase>& info) {
      return sanitized_case_name(info.param.name);
    });

TEST_P(BareHandedMeleeTest, NonCombatantsFightOnceLockedInMelee) {
  Engine::Core::World world;
  Game::Systems::register_runtime_systems(world);

  auto* swordsman = spawn(world,
                          Game::Units::SpawnType::Swordsman,
                          1,
                          QVector3D(-2.0F, 0.0F, 0.0F),
                          Game::Systems::NationID::RomanRepublic);
  auto* defender = spawn(world,
                         GetParam().defender,
                         2,
                         QVector3D(0.0F, 0.0F, 0.0F),
                         Game::Systems::NationID::IronSepulcher);
  ASSERT_NE(swordsman, nullptr);
  ASSERT_NE(defender, nullptr);

  auto* swordsman_unit = swordsman->get_component<UnitComponent>();
  auto* defender_unit = defender->get_component<UnitComponent>();
  ASSERT_NE(swordsman_unit, nullptr);
  ASSERT_NE(defender_unit, nullptr);

  swordsman_unit->health = swordsman_unit->max_health = 100000;
  defender_unit->health = defender_unit->max_health = 100000;

  order_attack(*swordsman, *defender);

  bool locked = false;
  bool swung = false;
  bool channelled_while_locked = false;
  for (int tick = 0; tick < 400; ++tick) {
    world.update(0.05F);
    const auto* attack = defender->get_component<AttackComponent>();
    const auto* presentation = defender->get_component<CreaturePresentationComponent>();
    if (attack == nullptr || !attack->in_melee_lock) {
      continue;
    }
    locked = true;
    if (presentation != nullptr) {
      swung = swung || (presentation->is_attacking && presentation->is_melee);
      channelled_while_locked = channelled_while_locked || presentation->is_healing ||
                                presentation->is_constructing;
    }
  }

  EXPECT_TRUE(locked) << GetParam().name << " was never dragged into the melee";
  EXPECT_TRUE(swung) << GetParam().name
                     << " stood there instead of fighting bare-handed";
  EXPECT_FALSE(channelled_while_locked)
      << GetParam().name << " kept channelling while an enemy was on top of it";
  EXPECT_LT(swordsman_unit->health, swordsman_unit->max_health)
      << GetParam().name << " never landed a blow of its own";
}

INSTANTIATE_TEST_SUITE_P(
    Noncombatants,
    BareHandedMeleeTest,
    ::testing::Values(BareHandedCase{Game::Units::SpawnType::GravePriest, "caster"},
                      BareHandedCase{Game::Units::SpawnType::Archer, "archer"},
                      BareHandedCase{Game::Units::SpawnType::Healer, "healer"},
                      BareHandedCase{Game::Units::SpawnType::Civilian, "civilian"},
                      BareHandedCase{Game::Units::SpawnType::Builder, "builder"}),
    [](const testing::TestParamInfo<BareHandedCase>& info) {
      return sanitized_case_name(info.param.name);
    });

TEST_F(MeleeEngagementTest, SquadsOnOneCommanderSurroundHimInsteadOfStackingOnHim) {
  Engine::Core::World world;
  Game::Systems::register_runtime_systems(world);
  auto* commander = spawn(world,
                          Game::Units::SpawnType::CarthageSwordCommander,
                          1,
                          {0.0F, 0.0F, 0.0F},
                          Game::Systems::NationID::RomanRepublic);
  ASSERT_NE(commander, nullptr);
  commander->get_component<UnitComponent>()->health =
      commander->get_component<UnitComponent>()->max_health = 1000000;
  std::vector<Engine::Core::Entity*> squads;
  for (float x : {-2.5F, 0.0F, 2.5F}) {
    auto* squad = spawn_formation(world,
                                  Game::Units::SpawnType::Swordsman,
                                  2,
                                  {x, 0.0F, -9.0F},
                                  Game::Systems::NationID::Carthage);
    ASSERT_NE(squad, nullptr);
    squad->get_component<UnitComponent>()->health =
        squad->get_component<UnitComponent>()->max_health = 1000000;
    order_attack(*squad, *commander);
    squads.push_back(squad);
  }

  for (int tick = 0; tick < 300; ++tick) {
    world.update(0.05F);
  }

  auto const* centre = commander->get_component<TransformComponent>();
  float const commander_radius =
      Game::Systems::FormationCombat::resolve_layout(*commander).body_radius;
  int inside = 0;
  int near = 0;
  std::array<int, 4> quadrants{};
  std::string seen;
  for (auto* squad : squads) {
    float const soldier_radius =
        Game::Systems::FormationCombat::resolve_layout(*squad).body_radius;
    auto const* presentation =
        squad->get_component<Engine::Core::FormationPresentationComponent>();
    ASSERT_NE(presentation, nullptr);
    for (auto const& soldier : presentation->soldiers) {
      if (!soldier.alive || !soldier.world_motion_valid) {
        continue;
      }
      float const dx = soldier.world_x - centre->position.x;
      float const dz = soldier.world_z - centre->position.z;
      float const distance = std::hypot(dx, dz);
      seen += " (" + std::to_string(dx) + "," + std::to_string(dz) + ")";
      if (distance < commander_radius + soldier_radius - 0.15F) {
        ++inside;
      }
      if (distance < 4.5F) {
        ++near;
        quadrants[(dx >= 0.0F ? 1U : 0U) + (dz >= 0.0F ? 2U : 0U)] += 1;
      }
    }
  }
  EXPECT_EQ(inside, 0) << "soldiers stood inside the commander they were fighting:"
                       << seen;
  EXPECT_GT(near, 12) << "the squads never closed on the commander:" << seen;
  int const sides = static_cast<int>(
      std::count_if(quadrants.begin(), quadrants.end(), [](int n) { return n > 0; }));
  EXPECT_GE(sides, 3) << "three squads arriving from one side should wrap round a "
                         "lone commander, not pile up in front of him:"
                      << seen;
}

TEST_F(MeleeEngagementTest, AHealerNeverPicksItsOwnFight) {
  Engine::Core::World world;
  Game::Systems::register_runtime_systems(world);

  auto* healer = spawn(world,
                       Game::Units::SpawnType::Healer,
                       1,
                       QVector3D(0.0F, 0.0F, 0.0F),
                       Game::Systems::NationID::RomanRepublic);
  auto* bystander = spawn(world,
                          Game::Units::SpawnType::Civilian,
                          2,
                          QVector3D(4.0F, 0.0F, 0.0F),
                          Game::Systems::NationID::Carthage);
  ASSERT_NE(healer, nullptr);
  ASSERT_NE(bystander, nullptr);

  auto* bystander_unit = bystander->get_component<UnitComponent>();
  ASSERT_NE(bystander_unit, nullptr);
  const int bystander_health_before = bystander_unit->health;

  for (int tick = 0; tick < 200; ++tick) {
    world.update(0.05F);
    const auto* target = healer->get_component<Engine::Core::AttackTargetComponent>();
    ASSERT_TRUE(target == nullptr || target->target_id == 0)
        << "the healer went hunting on its own at tick " << tick;
  }

  EXPECT_EQ(bystander_unit->health, bystander_health_before)
      << "the healer attacked an enemy nobody told it to attack";
  EXPECT_GT(separation(*healer, *bystander), 3.0F)
      << "the healer closed on an enemy it was never ordered to fight";
}

TEST_F(MeleeEngagementTest, AHealerFallsQuicklyToASwordsmanEvenWithMutualHealing) {
  using Game::Systems::NationID;
  using Game::Units::SpawnType;
  for (const bool with_support : {false, true}) {
    SCOPED_TRACE(with_support);
    Engine::Core::World world;
    Game::Systems::register_runtime_systems(world);

    auto* healer =
        spawn(world, SpawnType::Healer, 1, {0, 0, 0}, NationID::RomanRepublic);
    ASSERT_NE(healer, nullptr);
    const auto healer_id = healer->get_id();
    if (with_support) {
      auto* partner =
          spawn(world, SpawnType::Healer, 1, {2, 0, 3}, NationID::RomanRepublic);
      ASSERT_NE(partner, nullptr);
      auto* partner_unit = partner->get_component<UnitComponent>();
      auto* healer_unit = healer->get_component<UnitComponent>();
      partner_unit->health -= 20;
      healer_unit->health -= 20;
      for (int tick = 0; tick < 40; ++tick) {
        world.update(0.05F);
      }
      EXPECT_GT(partner_unit->health, partner_unit->max_health - 20);
      EXPECT_GT(healer_unit->health, healer_unit->max_health - 20);
    }

    auto* swordsman =
        spawn(world, SpawnType::Swordsman, 2, {-4, 0, 0}, NationID::Carthage);
    ASSERT_NE(swordsman, nullptr);
    order_attack(*swordsman, *healer);
    bool fallen = false;
    for (int tick = 0; tick < 400 && !fallen; ++tick) {
      world.update(0.05F);
      const auto* unit = world.try_get<UnitComponent>(healer_id);
      fallen = unit == nullptr || unit->health <= 0;
    }
    EXPECT_TRUE(fallen) << "the healer survived 20 seconds of a swordsman's attack";
  }
}

TEST_F(MeleeEngagementTest, AHealerDoesNotRetaliateWhenStruck) {
  Engine::Core::World world;
  Game::Systems::register_runtime_systems(world);

  auto* healer = spawn(world,
                       Game::Units::SpawnType::Healer,
                       1,
                       QVector3D(0.0F, 0.0F, 0.0F),
                       Game::Systems::NationID::RomanRepublic);
  auto* archer = spawn(world,
                       Game::Units::SpawnType::Archer,
                       2,
                       QVector3D(6.0F, 0.0F, 0.0F),
                       Game::Systems::NationID::Carthage);
  ASSERT_NE(healer, nullptr);
  ASSERT_NE(archer, nullptr);

  auto* healer_unit = healer->get_component<UnitComponent>();
  ASSERT_NE(healer_unit, nullptr);
  healer_unit->health = healer_unit->max_health = 100000;

  order_attack(*archer, *healer);

  bool was_hit = false;
  for (int tick = 0; tick < 400; ++tick) {
    world.update(0.05F);
    was_hit = was_hit || healer_unit->health < healer_unit->max_health;
    const auto* target = healer->get_component<Engine::Core::AttackTargetComponent>();
    ASSERT_TRUE(target == nullptr || target->target_id == 0)
        << "the healer answered fire with fire at tick " << tick;
  }

  EXPECT_TRUE(was_hit) << "the archer never landed a shot, so nothing was proven";
}

TEST_F(MeleeEngagementTest, AHealerStopsFightingWhenTheMeleeLetsGo) {
  Engine::Core::World world;
  Game::Systems::register_runtime_systems(world);

  auto* healer = spawn(world,
                       Game::Units::SpawnType::Healer,
                       1,
                       QVector3D(0.0F, 0.0F, 0.0F),
                       Game::Systems::NationID::RomanRepublic);
  auto* swordsman = spawn(world,
                          Game::Units::SpawnType::Swordsman,
                          2,
                          QVector3D(-2.0F, 0.0F, 0.0F),
                          Game::Systems::NationID::Carthage);
  ASSERT_NE(healer, nullptr);
  ASSERT_NE(swordsman, nullptr);

  auto* healer_unit = healer->get_component<UnitComponent>();
  auto* swordsman_unit = swordsman->get_component<UnitComponent>();
  ASSERT_NE(healer_unit, nullptr);
  ASSERT_NE(swordsman_unit, nullptr);
  healer_unit->health = healer_unit->max_health = 100000;
  swordsman_unit->health = swordsman_unit->max_health = 100000;
  const int swordsman_health_before = swordsman_unit->health;

  order_attack(*swordsman, *healer);

  bool locked = false;
  for (int tick = 0; tick < 400; ++tick) {
    world.update(0.05F);
    const auto* attack = healer->get_component<AttackComponent>();
    locked = locked || ((attack != nullptr) && attack->in_melee_lock);
  }
  ASSERT_TRUE(locked) << "the healer was never dragged into the melee";
  EXPECT_LT(swordsman_unit->health, swordsman_health_before)
      << "the healer refused to defend itself in a melee it could not leave";

  swordsman->add_component<Engine::Core::PendingRemovalComponent>();
  for (int tick = 0; tick < 200; ++tick) {
    world.update(0.05F);
  }

  const auto* attack = healer->get_component<AttackComponent>();
  EXPECT_TRUE(attack == nullptr || !attack->in_melee_lock);
  const auto* target = healer->get_component<Engine::Core::AttackTargetComponent>();
  EXPECT_TRUE(target == nullptr || target->target_id == 0)
      << "the healer kept the target the melee left behind";
}

TEST_F(MeleeEngagementTest, SiegingUnitDropsTheWallForAnEnemySoldierInReach) {
  Engine::Core::World world;
  Game::Systems::register_runtime_systems(world);

  auto* besieger = spawn(world,
                         Game::Units::SpawnType::Spearman,
                         2,
                         QVector3D(0.0F, 0.0F, 0.0F),
                         Game::Systems::NationID::Carthage);
  ASSERT_NE(besieger, nullptr);
  (void)besieger->add_component<Engine::Core::AIControlledComponent>();

  auto* structure = world.create_entity();
  (void)structure->add_component<TransformComponent>(3.0F, 0.0F, 0.0F);
  auto* structure_unit =
      structure->add_component<UnitComponent>(100000, 100000, 0.0F, 12.0F);
  structure_unit->owner_id = 1;
  structure_unit->spawn_type = Game::Units::SpawnType::Barracks;
  (void)structure->add_component<Engine::Core::BuildingComponent>();

  order_attack(*besieger, *structure);

  bool locked_onto_structure = false;
  for (int tick = 0; tick < 200 && !locked_onto_structure; ++tick) {
    world.update(0.05F);
    const auto* attack = besieger->get_component<AttackComponent>();
    locked_onto_structure = attack != nullptr && attack->in_melee_lock &&
                            attack->melee_lock_target_id == structure->get_id();
  }
  ASSERT_TRUE(locked_onto_structure) << "besieger never engaged the structure";

  auto* soldier = spawn(world,
                        Game::Units::SpawnType::Swordsman,
                        1,
                        QVector3D(-1.2F, 0.0F, 0.0F),
                        Game::Systems::NationID::RomanRepublic);
  ASSERT_NE(soldier, nullptr);
  auto* soldier_unit = soldier->get_component<UnitComponent>();
  ASSERT_NE(soldier_unit, nullptr);
  soldier_unit->health = soldier_unit->max_health = 100000;

  bool switched_to_soldier = false;
  for (int tick = 0; tick < 120 && !switched_to_soldier; ++tick) {
    world.update(0.05F);
    const auto* attack_target =
        besieger->get_component<Engine::Core::AttackTargetComponent>();
    switched_to_soldier =
        attack_target != nullptr && attack_target->target_id == soldier->get_id();
  }

  EXPECT_TRUE(switched_to_soldier)
      << "besieger kept hitting the barracks with an enemy soldier on top of it";
}

TEST_F(MeleeEngagementTest, GuardMeleeClosesOnIntrudersButHoldsItsLeash) {
  Engine::Core::World world;
  Game::Systems::register_runtime_systems(world);

  auto* guard = spawn(world,
                      Game::Units::SpawnType::Spearman,
                      2,
                      QVector3D(0.0F, 0.0F, 0.0F),
                      Game::Systems::NationID::Carthage);
  ASSERT_NE(guard, nullptr);
  auto* guard_unit = guard->get_component<UnitComponent>();
  ASSERT_NE(guard_unit, nullptr);
  guard_unit->health = guard_unit->max_health = 100000;
  auto* guard_mode = guard->add_component<Engine::Core::GuardModeComponent>();
  guard_mode->active = true;
  guard_mode->has_guard_target = true;
  guard_mode->guard_position_x = 0.0F;
  guard_mode->guard_position_z = 0.0F;
  guard_mode->guard_radius = 8.0F;

  auto* far_intruder = spawn(world,
                             Game::Units::SpawnType::Swordsman,
                             1,
                             QVector3D(11.0F, 0.0F, 0.0F),
                             Game::Systems::NationID::RomanRepublic);
  ASSERT_NE(far_intruder, nullptr);
  auto* far_unit = far_intruder->get_component<UnitComponent>();
  ASSERT_NE(far_unit, nullptr);
  far_unit->health = far_unit->max_health = 100000;
  far_intruder->add_component<Engine::Core::HoldModeComponent>()->active = true;

  for (int tick = 0; tick < 60; ++tick) {
    world.update(0.05F);
  }
  EXPECT_LT(guard->get_component<TransformComponent>()->position.x, 1.0F)
      << "guard left its post for an enemy outside the guard radius";

  auto* near_intruder = spawn(world,
                              Game::Units::SpawnType::Swordsman,
                              1,
                              QVector3D(5.0F, 0.0F, 0.0F),
                              Game::Systems::NationID::RomanRepublic);
  ASSERT_NE(near_intruder, nullptr);
  auto* near_unit = near_intruder->get_component<UnitComponent>();
  ASSERT_NE(near_unit, nullptr);
  near_unit->health = near_unit->max_health = 100000;
  near_intruder->add_component<Engine::Core::HoldModeComponent>()->active = true;

  bool struck = false;
  for (int tick = 0; tick < 200 && !struck; ++tick) {
    world.update(0.05F);
    const auto* presentation = guard->get_component<CreaturePresentationComponent>();
    struck = struck || (presentation != nullptr && presentation->is_attacking);
  }
  EXPECT_TRUE(struck) << "guard never closed on an intruder inside its radius";
  EXPECT_GT(guard->get_component<TransformComponent>()->position.x, 1.0F);
}

TEST_F(MeleeEngagementTest, BesiegerShotOverTheWallKeepsBreachingInsteadOfChasing) {
  Engine::Core::World world;
  Game::Systems::register_runtime_systems(world);

  auto* besieger = spawn(world,
                         Game::Units::SpawnType::Spearman,
                         2,
                         QVector3D(0.0F, 0.0F, 0.0F),
                         Game::Systems::NationID::Carthage);
  ASSERT_NE(besieger, nullptr);
  auto* besieger_unit = besieger->get_component<UnitComponent>();
  ASSERT_NE(besieger_unit, nullptr);
  besieger_unit->health = besieger_unit->max_health = 100000;
  (void)besieger->add_component<Engine::Core::AIControlledComponent>();

  Engine::Core::Entity* wall = nullptr;
  for (float wall_z = -7.0F; wall_z <= 7.0F; wall_z += 2.0F) {
    auto* segment = spawn(world,
                          Game::Units::SpawnType::WallSegment,
                          1,
                          QVector3D(4.0F, 0.0F, wall_z),
                          Game::Systems::NationID::RomanRepublic);
    ASSERT_NE(segment, nullptr);
    auto* segment_unit = segment->get_component<UnitComponent>();
    ASSERT_NE(segment_unit, nullptr);
    segment_unit->health = segment_unit->max_health = 100000;
    if (std::abs(wall_z - 1.0F) < 0.01F) {
      wall = segment;
    }
  }
  ASSERT_NE(wall, nullptr);

  auto* archer = spawn(world,
                       Game::Units::SpawnType::Archer,
                       1,
                       QVector3D(9.0F, 0.0F, 0.0F),
                       Game::Systems::NationID::RomanRepublic);
  ASSERT_NE(archer, nullptr);
  archer->add_component<Engine::Core::HoldModeComponent>()->active = true;

  order_attack(*besieger, *wall);

  bool took_damage = false;
  for (int tick = 0; tick < 400; ++tick) {
    world.update(0.05F);
    took_damage = took_damage || besieger_unit->health < besieger_unit->max_health;
    const auto* attack_target =
        besieger->get_component<Engine::Core::AttackTargetComponent>();
    ASSERT_TRUE(attack_target == nullptr ||
                attack_target->target_id != archer->get_id())
        << "besieger dropped the wall to chase an archer it cannot reach at tick "
        << tick;
  }
  EXPECT_TRUE(took_damage) << "the archer never shot the besieger, test is vacuous";
  EXPECT_LT(besieger->get_component<TransformComponent>()->position.x, 4.0F);
}

TEST_F(MeleeEngagementTest, MeleeAttackerWalksAroundTheWallBeforeFighting) {
  Engine::Core::World world;
  Game::Systems::register_runtime_systems(world);

  for (float wall_z = -5.0F; wall_z <= 5.0F; wall_z += 2.0F) {
    auto* wall = spawn(world,
                       Game::Units::SpawnType::WallSegment,
                       1,
                       QVector3D(4.0F, 0.0F, wall_z),
                       Game::Systems::NationID::RomanRepublic);
    ASSERT_NE(wall, nullptr);
    auto* wall_unit = wall->get_component<UnitComponent>();
    ASSERT_NE(wall_unit, nullptr);
    wall_unit->health = wall_unit->max_health = 1000000;
  }

  auto* attacker = spawn(world,
                         Game::Units::SpawnType::Swordsman,
                         2,
                         QVector3D(0.0F, 0.0F, 0.0F),
                         Game::Systems::NationID::Carthage);
  auto* defender = spawn(world,
                         Game::Units::SpawnType::Swordsman,
                         1,
                         QVector3D(8.0F, 0.0F, 0.0F),
                         Game::Systems::NationID::RomanRepublic);
  ASSERT_NE(attacker, nullptr);
  ASSERT_NE(defender, nullptr);

  auto* attacker_unit = attacker->get_component<UnitComponent>();
  auto* defender_unit = defender->get_component<UnitComponent>();
  ASSERT_NE(attacker_unit, nullptr);
  ASSERT_NE(defender_unit, nullptr);
  attacker_unit->health = attacker_unit->max_health = 1000000;
  defender_unit->health = defender_unit->max_health = 1000000;

  order_attack(*attacker, *defender);

  const auto* attacker_transform = attacker->get_component<TransformComponent>();
  ASSERT_NE(attacker_transform, nullptr);

  bool crossed = false;
  bool struck_through_wall = false;
  float best_x = attacker_transform->position.x;
  for (int tick = 0; tick < 1200; ++tick) {
    world.update(0.05F);
    best_x = std::max(best_x, attacker_transform->position.x);
    crossed = crossed || attacker_transform->position.x > 5.5F;
    if (!crossed && defender_unit->health < defender_unit->max_health) {
      struck_through_wall = true;
    }
  }

  EXPECT_FALSE(struck_through_wall) << "the defender was hit through the wall";
  EXPECT_TRUE(crossed) << "the attacker never walked around the wall (reached x="
                       << best_x << ")";
  EXPECT_LT(defender_unit->health, defender_unit->max_health)
      << "the attacker never landed a blow after reaching the defender's side";
}

TEST_F(MeleeEngagementTest, SquadOrderedThroughAWallMarchesAroundItBeforeFighting) {
  Engine::Core::World world;
  Game::Systems::register_runtime_systems(world);

  for (float wall_z = -7.0F; wall_z <= 7.0F; wall_z += 2.0F) {
    auto* wall = spawn(world,
                       Game::Units::SpawnType::WallSegment,
                       1,
                       QVector3D(4.0F, 0.0F, wall_z),
                       Game::Systems::NationID::RomanRepublic);
    ASSERT_NE(wall, nullptr);
    auto* wall_unit = wall->get_component<UnitComponent>();
    ASSERT_NE(wall_unit, nullptr);
    wall_unit->health = wall_unit->max_health = 1000000;
  }

  auto* attacker = spawn_formation(world,
                                   Game::Units::SpawnType::Swordsman,
                                   2,
                                   QVector3D(0.0F, 0.0F, 0.0F),
                                   Game::Systems::NationID::Carthage);
  auto* defender = spawn_formation(world,
                                   Game::Units::SpawnType::Swordsman,
                                   1,
                                   QVector3D(11.0F, 0.0F, 0.0F),
                                   Game::Systems::NationID::RomanRepublic);
  ASSERT_NE(attacker, nullptr);
  ASSERT_NE(defender, nullptr);

  auto* attacker_unit = attacker->get_component<UnitComponent>();
  auto* defender_unit = defender->get_component<UnitComponent>();
  ASSERT_NE(attacker_unit, nullptr);
  ASSERT_NE(defender_unit, nullptr);
  attacker_unit->health = attacker_unit->max_health = 1000000;
  defender_unit->health = defender_unit->max_health = 1000000;

  order_attack(*attacker, *defender);

  const auto* attacker_transform = attacker->get_component<TransformComponent>();
  ASSERT_NE(attacker_transform, nullptr);

  bool reached_defender_side = false;
  float furthest_x = attacker_transform->position.x;
  for (int tick = 0; tick < 2400; ++tick) {
    world.update(0.05F);
    furthest_x = std::max(furthest_x, attacker_transform->position.x);

    const bool separated =
        Game::Systems::Combat::structure_separates_combatants(attacker, defender);
    if (separated) {
      ASSERT_EQ(defender_unit->health, defender_unit->max_health)
          << "the defender was struck through the wall at tick " << tick;
      const auto* contact =
          attacker->get_component<Engine::Core::FormationContactComponent>();
      ASSERT_FALSE(contact != nullptr && contact->in_contact &&
                   contact->target_id == defender->get_id())
          << "the attacker formed a melee front through the wall at tick " << tick;
    }
    reached_defender_side =
        reached_defender_side || (!separated && attacker_transform->position.x > 5.0F);
    if (reached_defender_side && defender_unit->health < defender_unit->max_health) {
      break;
    }
  }

  EXPECT_TRUE(reached_defender_side)
      << "the attacker never marched around the wall (furthest x=" << furthest_x << ")";
  EXPECT_LT(defender_unit->health, defender_unit->max_health)
      << "the attacker reached the defender's side but never struck";
}

TEST_F(MeleeEngagementTest, RidersWhoPassThroughTheRanksTurnAndKeepLandingBlows) {
  for (auto const foe :
       {Game::Units::SpawnType::SkeletonSwordsman, Game::Units::SpawnType::Spearman}) {
    Engine::Core::World world;
    Game::Systems::register_runtime_systems(world);
    auto* riders = spawn_formation(world,
                                   Game::Units::SpawnType::HorseSpearman,
                                   1,
                                   QVector3D(0.0F, 0.0F, 0.0F),
                                   Game::Systems::NationID::RomanRepublic);
    auto* ranks = spawn_formation(
        world, foe, 2, QVector3D(0.0F, 0.0F, 7.0F), Game::Systems::NationID::Carthage);
    ASSERT_NE(riders, nullptr);
    ASSERT_NE(ranks, nullptr);
    ranks->get_component<TransformComponent>()->rotation.y = 180.0F;
    order_attack(*riders, *ranks);
    order_attack(*ranks, *riders);
    auto* body = ranks->get_component<UnitComponent>();

    int landed = 0;
    int health = body->health;
    for (int tick = 0; tick < 60 * 20; ++tick) {
      world.update(1.0F / 60.0F);
      landed += body->health < health ? 1 : 0;
      health = body->health;
    }
    EXPECT_GE(landed, 10) << "most of the riders' blows hit nothing";
  }
}

TEST_F(MeleeEngagementTest, APhilosopherAnswersABlowWithLightningButOpensNoFight) {
  Engine::Core::World world;
  auto* scholar = spawn(world,
                        Game::Units::SpawnType::Philosopher,
                        1,
                        QVector3D(0.0F, 0.0F, 0.0F),
                        Game::Systems::NationID::RomanRepublic);
  auto* raider = spawn(world,
                       Game::Units::SpawnType::Swordsman,
                       2,
                       QVector3D(2.0F, 0.0F, 0.0F),
                       Game::Systems::NationID::Carthage);
  ASSERT_NE(scholar, nullptr);
  ASSERT_NE(raider, nullptr);

  auto const* attack = scholar->get_component<Engine::Core::AttackComponent>();
  auto const* spell = scholar->get_component<Engine::Core::SpecialAttackComponent>();
  ASSERT_NE(attack, nullptr);
  ASSERT_NE(spell, nullptr);
  EXPECT_TRUE(attack->can_ranged);
  EXPECT_FALSE(attack->can_melee);
  EXPECT_EQ(spell->projectile_kind, Game::Systems::ProjectileKind::Thunderbolt);
  EXPECT_FALSE(spell->friendly_fire);

  using Game::Systems::Combat::EngagementTrigger;
  EXPECT_FALSE(Game::Systems::Combat::may_engage(
      scholar, raider, EngagementTrigger::Opportunity));
  EXPECT_TRUE(Game::Systems::Combat::may_engage(
      scholar, raider, EngagementTrigger::Retaliation));
}

TEST_F(MeleeEngagementTest, AnOrderedPhilosopherStrikesFromAfarAndNumbsTheTarget) {
  Engine::Core::World world;
  Game::Systems::register_runtime_systems(world);
  auto* scholar = spawn(world,
                        Game::Units::SpawnType::Philosopher,
                        1,
                        QVector3D(0.0F, 0.0F, 0.0F),
                        Game::Systems::NationID::RomanRepublic);
  auto* raider = spawn(world,
                       Game::Units::SpawnType::Swordsman,
                       2,
                       QVector3D(6.0F, 0.0F, 0.0F),
                       Game::Systems::NationID::Carthage);
  ASSERT_NE(scholar, nullptr);
  ASSERT_NE(raider, nullptr);
  auto* body = raider->get_component<UnitComponent>();
  body->health = body->max_health = 5000;
  raider->remove_component<Engine::Core::AttackComponent>();
  auto const start =
      scholar->get_component<Engine::Core::TransformComponent>()->position.x;
  order_attack(*scholar, *raider);

  bool numbed = false;
  for (int tick = 0; tick < 60 * 8; ++tick) {
    world.update(1.0F / 60.0F);
    numbed = numbed || raider->has_component<Engine::Core::ChilledStatusComponent>();
  }
  EXPECT_LT(body->health, body->max_health) << "no bolt ever landed";
  EXPECT_TRUE(numbed);
  EXPECT_NEAR(scholar->get_component<Engine::Core::TransformComponent>()->position.x,
              start,
              0.5F)
      << "he was in range and walked up to the enemy anyway";
}

TEST_F(MeleeEngagementTest, MovingTroopsOnlyPlanDetoursWhenTheyCanAnswer) {
  Engine::Core::World world;
  ASSERT_NE(spawn(world,
                  Game::Units::SpawnType::WallSegment,
                  1,
                  QVector3D(4.0F, 0.0F, 0.0F),
                  Game::Systems::NationID::RomanRepublic),
            nullptr);
  auto* attacker = spawn(world,
                         Game::Units::SpawnType::Swordsman,
                         2,
                         QVector3D(0.0F, 0.0F, 0.0F),
                         Game::Systems::NationID::Carthage);
  auto* defender = spawn(world,
                         Game::Units::SpawnType::Swordsman,
                         1,
                         QVector3D(11.0F, 0.0F, 0.0F),
                         Game::Systems::NationID::RomanRepublic);
  ASSERT_NE(attacker, nullptr);
  ASSERT_NE(defender, nullptr);
  ASSERT_TRUE(
      Game::Systems::Combat::structure_separates_combatants(attacker, defender));

  Game::Systems::CommandService::move_unit(
      world, attacker->get_id(), QVector3D(-10.0F, 0.0F, 0.0F));
  ASSERT_TRUE(
      attacker->get_component<Engine::Core::MovementComponent>()->get_has_target());

  auto& profile = Engine::Core::nav_profile();
  profile.clear();
  profile.set_enabled(true);
  bool opportunity = false;
  {
    Engine::Core::NavTickScope const tick;
    opportunity = Game::Systems::Combat::may_engage(
        attacker, defender, Game::Systems::Combat::EngagementTrigger::Opportunity);
  }
  auto const opportunity_routes =
      profile.total(Engine::Core::NavCounter::IndividualRoutes);
  bool retaliation = false;
  {
    Engine::Core::NavTickScope const tick;
    retaliation = Game::Systems::Combat::may_engage(
        attacker, defender, Game::Systems::Combat::EngagementTrigger::Retaliation);
  }
  auto const retaliation_routes =
      profile.last_tick(Engine::Core::NavCounter::IndividualRoutes);
  profile.set_enabled(false);
  profile.clear();

  EXPECT_FALSE(opportunity);
  EXPECT_EQ(opportunity_routes, 0U)
      << "a moving troop searched for a detour before refusing the opportunity";
  EXPECT_TRUE(retaliation);
  EXPECT_GT(retaliation_routes, 0U)
      << "answering fire still needs to check the route around the wall";
}

TEST_F(MeleeEngagementTest, BypassDestinationStandsOnTheTargetSideOfTheWall) {
  Engine::Core::World world;
  Game::Systems::register_runtime_systems(world);

  for (float wall_z = -7.0F; wall_z <= 7.0F; wall_z += 2.0F) {
    ASSERT_NE(spawn(world,
                    Game::Units::SpawnType::WallSegment,
                    1,
                    QVector3D(4.0F, 0.0F, wall_z),
                    Game::Systems::NationID::RomanRepublic),
              nullptr);
  }

  const QVector3D attacker_position(0.0F, 0.0F, 0.0F);
  const QVector3D target_position(11.0F, 0.0F, 0.0F);
  const auto bypass = Game::Systems::Combat::melee_bypass_destination(
      attacker_position, target_position, 4.0F, 1.0F);

  ASSERT_TRUE(bypass.has_value());
  EXPECT_GT(bypass->x(), 5.0F) << "the bypass stayed on the attacker's side";
  EXPECT_FALSE(
      Game::Systems::Combat::structure_separates_positions(*bypass, target_position))
      << "the bypass cannot reach the target from where it stands";
  EXPECT_TRUE(Game::Systems::Combat::structure_separates_positions(attacker_position,
                                                                   target_position))
      << "the wall did not separate the pair, the case is vacuous";
}

TEST_F(MeleeEngagementTest, BypassDestinationIsRefusedWhenNoStandingSpotClears) {
  Engine::Core::World world;
  Game::Systems::register_runtime_systems(world);

  for (float wall_x = 8.0F; wall_x <= 12.0F; wall_x += 2.0F) {
    for (float wall_z = -2.0F; wall_z <= 2.0F; wall_z += 2.0F) {
      ASSERT_NE(spawn(world,
                      Game::Units::SpawnType::WallSegment,
                      1,
                      QVector3D(wall_x, 0.0F, wall_z),
                      Game::Systems::NationID::RomanRepublic),
                nullptr);
    }
  }

  const auto bypass = Game::Systems::Combat::melee_bypass_destination(
      QVector3D(0.0F, 0.0F, 0.0F), QVector3D(10.0F, 0.0F, 0.0F), 4.0F, 1.75F);
  EXPECT_FALSE(bypass.has_value());
}

TEST_F(MeleeEngagementTest, ChaseEntersABreachWhenNoStandoffFitsBehindTheWall) {
  Engine::Core::World world;
  auto* attacker = spawn_formation(world,
                                   Game::Units::SpawnType::Swordsman,
                                   1,
                                   QVector3D(-12.0F, 0.0F, -12.0F),
                                   Game::Systems::NationID::Carthage);
  auto* defender = spawn(world,
                         Game::Units::SpawnType::RomanLegionOrganizer,
                         2,
                         QVector3D(0.0F, 0.0F, 0.0F),
                         Game::Systems::NationID::RomanRepublic);
  ASSERT_NE(attacker, nullptr);
  ASSERT_NE(defender, nullptr);
  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();

  for (int x = -8; x <= 8; ++x) {
    for (int z = -8; z <= 8; ++z) {
      bool const corridor = (x == 0 && z == 0) || (x >= 0 && z == 1);
      auto const cell = pathfinder->world_to_grid(float(x), float(z));
      pathfinder->set_obstacle(cell.x, cell.y, !corridor);
    }
  }
  auto* from = attacker->get_component<TransformComponent>();
  auto* to = defender->get_component<TransformComponent>();
  QVector3D const start(from->position.x, 0.0F, from->position.z);
  QVector3D const target(to->position.x, 0.0F, to->position.z);
  ASSERT_TRUE(pathfinder->can_reach(pathfinder->world_to_grid(start.x(), start.z()),
                                    pathfinder->world_to_grid(target.x(), target.z())));
  auto const geometry =
      Game::Systems::FormationCombat::contact_geometry(*attacker, *defender);
  ASSERT_FALSE(Game::Systems::Combat::melee_bypass_destination(
                   start, target, geometry.contact_center_distance, 1.75F)
                   .has_value());
  std::vector<Game::Systems::CommandService::MoveIntent> moves;
  Game::Systems::Combat::steer_toward_target({.attacker = attacker,
                                              .attacker_transform = from,
                                              .target = defender,
                                              .target_transform = to,
                                              .range = 2.0F,
                                              .ranged_unit = false,
                                              .delta_time = 1.0F / 60.0F},
                                             moves);
  ASSERT_EQ(moves.size(), 1U);
  EXPECT_LT((moves.front().target - target).length(), 0.01F)
      << "the troop stopped outside the wall instead of routing through the breach";
}

TEST_F(MeleeEngagementTest, GridOnlyObstaclePreventsMeleeThroughIt) {
  Engine::Core::World world;
  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();
  Game::Systems::Point const obstacle{24, 24};
  pathfinder->set_obstacle(obstacle.x, obstacle.y, true);

  QVector3D const attacker_position =
      Game::Systems::NavGrid::grid_to_world({obstacle.x - 1, obstacle.y});
  QVector3D const defender_position =
      Game::Systems::NavGrid::grid_to_world({obstacle.x + 1, obstacle.y});
  auto* attacker = spawn(world,
                         Game::Units::SpawnType::Swordsman,
                         1,
                         attacker_position,
                         Game::Systems::NationID::Carthage);
  auto* defender = spawn(world,
                         Game::Units::SpawnType::Swordsman,
                         2,
                         defender_position,
                         Game::Systems::NationID::RomanRepublic);
  ASSERT_NE(attacker, nullptr);
  ASSERT_NE(defender, nullptr);
  auto* attack = attacker->get_component<AttackComponent>();
  ASSERT_NE(attack, nullptr);
  attack->current_mode = AttackComponent::CombatMode::Melee;

  EXPECT_FALSE(Game::Systems::BuildingCollisionRegistry::instance()
                   .segment_crosses_blocking_building(attacker_position.x(),
                                                      attacker_position.z(),
                                                      defender_position.x(),
                                                      defender_position.z()));
  EXPECT_TRUE(Game::Systems::Combat::structure_separates_positions(attacker_position,
                                                                   defender_position));
  EXPECT_FALSE(Game::Systems::Combat::is_in_range(attacker, defender, 100.0F));
}

namespace {

struct StructureCase {
  Game::Units::SpawnType type;
  const char* name;
};

class MeleeAgainstStructureTest : public MeleeEngagementTest,
                                  public ::testing::WithParamInterface<StructureCase> {
};

} // namespace

TEST_P(MeleeAgainstStructureTest, SwordsmenLandBlowsOnEveryStructureTheyAreSentAt) {
  Engine::Core::World world;
  Game::Systems::register_runtime_systems(world);

  auto* structure = spawn(world,
                          GetParam().type,
                          2,
                          QVector3D(0.0F, 0.0F, 0.0F),
                          Game::Systems::NationID::Carthage);
  ASSERT_NE(structure, nullptr) << GetParam().name << " could not be spawned";
  auto* attacker = spawn(world,
                         Game::Units::SpawnType::Swordsman,
                         1,
                         QVector3D(-6.0F, 0.0F, 0.0F),
                         Game::Systems::NationID::RomanRepublic);
  ASSERT_NE(attacker, nullptr);

  auto* structure_unit = structure->get_component<UnitComponent>();
  ASSERT_NE(structure_unit, nullptr);
  int const start_health = structure_unit->health;

  order_attack(*attacker, *structure);
  for (int tick = 0; tick < 400; ++tick) {
    world.update(0.05F);
  }

  EXPECT_LT(structure_unit->health, start_health)
      << GetParam().name
      << " never took a blow; the men swing at it forever and the player sees no "
         "damage numbers";

  auto const* attacker_transform = attacker->get_component<TransformComponent>();
  auto const* structure_transform = structure->get_component<TransformComponent>();
  ASSERT_NE(attacker_transform, nullptr);
  ASSERT_NE(structure_transform, nullptr);
  float const dx = structure_transform->position.x - attacker_transform->position.x;
  float const dz = structure_transform->position.z - attacker_transform->position.z;
  float const distance = std::max(0.0001F, std::hypot(dx, dz));
  float const yaw = attacker_transform->rotation.y * 3.14159265F / 180.0F;
  float const facing = ((std::sin(yaw) * dx) + (std::cos(yaw) * dz)) / distance;
  EXPECT_GT(facing, std::cos(80.0F * 3.14159265F / 180.0F))
      << GetParam().name << ": the attacker stands with its back to what it is hitting";
}

INSTANTIATE_TEST_SUITE_P(
    Structures,
    MeleeAgainstStructureTest,
    ::testing::Values(StructureCase{Game::Units::SpawnType::Barracks, "Barracks"},
                      StructureCase{Game::Units::SpawnType::Home, "Home"},
                      StructureCase{Game::Units::SpawnType::Farm, "Farm"},
                      StructureCase{Game::Units::SpawnType::Temple, "Temple"},
                      StructureCase{Game::Units::SpawnType::Marketplace, "Marketplace"},
                      StructureCase{Game::Units::SpawnType::WallSegment, "WallSegment"},
                      StructureCase{Game::Units::SpawnType::WallGate, "WallGate"},
                      StructureCase{Game::Units::SpawnType::DefenseTower,
                                    "DefenseTower"}),
    [](const testing::TestParamInfo<StructureCase>& info) {
      return std::string(info.param.name);
    });
