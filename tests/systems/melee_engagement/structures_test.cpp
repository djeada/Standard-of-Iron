#include <algorithm>
#include <array>
#include <string>
#include <vector>

#include "core/event_manager.h"
#include "game/core/nav_profile.h"
#include "game/systems/combat_system/attack_chase.h"
#include "game/systems/combat_system/attack_processor.h"
#include "game/systems/combat_system/combat_action_processor.h"
#include "game/systems/combat_system/combat_hit_resolver.h"
#include "game/systems/combat_system/combat_utils.h"
#include "game/systems/movement/command_service.h"
#include "game/systems/navigation/pathfinding.h"
#include "game/systems/projectile_system.h"
#include "game/systems/runtime_system_registry.h"
#include "tests/systems/melee_engagement/fixture.h"

namespace TestSupport::Melee {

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

} // namespace TestSupport::Melee
