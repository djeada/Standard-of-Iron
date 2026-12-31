#include <cstdio>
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
    if (tick % 20 == 0) {
      for (auto* subject : {healer, bystander}) {
        const auto& position = subject->get_component<Engine::Core::TransformComponent>()->position;
        std::fprintf(stderr, "position %d %u %f %f\n", tick, static_cast<unsigned>(subject->get_id()), position.x, position.z);
      }
    }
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

} // namespace TestSupport::Melee
