#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <vector>

#include "core/component_combat.h"
#include "core/component_commander.h"
#include "core/component_presentation.h"
#include "core/world.h"
#include "systems/combat_actions/combat_action_definition.h"
#include "systems/combat_rules.h"
#include "systems/movement/movement_system.h"
#include "systems/movement/movement_system_heading.h"
#include "systems/owner_registry.h"
#include "systems/rpg_combat_system/rpg_combat_processor.h"
#include "util/planar_math.h"

using namespace Engine::Core;

namespace {

auto create_unit(World& world, float x, float z, int owner_id) -> Entity* {
  auto* entity = world.create_entity();
  entity->add_component<TransformComponent>(x, 0.0F, z);
  auto* unit = entity->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  unit->owner_id = owner_id;
  return entity;
}

} // namespace

class RpgEngagementSystemTest : public ::testing::Test {
protected:
  void SetUp() override {
    Game::Systems::OwnerRegistry::instance().clear();
    Game::Systems::OwnerRegistry::instance().register_owner_with_id(
        1, Game::Systems::OwnerType::Player, "Player");
    Game::Systems::OwnerRegistry::instance().register_owner_with_id(
        2, Game::Systems::OwnerType::AI, "Enemy");
  }

  World world;
};

TEST_F(RpgEngagementSystemTest, PressureIsLimitedByRoomNotByNamedRoles) {
  auto* commander = create_unit(world, 0.0F, 0.0F, 1);
  auto* commander_transform = commander->get_component<TransformComponent>();
  ASSERT_NE(commander_transform, nullptr);
  commander_transform->rotation.y = 0.0F;

  create_unit(world, 0.0F, 2.0F, 2);
  create_unit(world, -1.8F, 1.4F, 2);
  create_unit(world, 1.8F, 1.4F, 2);
  create_unit(world, -0.8F, 2.4F, 2);
  create_unit(world, 0.8F, 2.4F, 2);
  create_unit(world, 0.0F, 4.0F, 2);

  Game::Systems::RpgCombat::refresh_commander_engagement(&world, commander->get_id());

  auto* engagement = commander->get_component<RpgEngagementComponent>();
  ASSERT_NE(engagement, nullptr);
  ASSERT_EQ(engagement->engagement_slots.size(), 6U);

  int pressing = 0;
  for (auto const& slot : engagement->engagement_slots) {
    if (slot.pressing) {
      ++pressing;
      EXPECT_FALSE(slot.obstructed)
          << "a fighter with a friendly in the way cannot press";
    }
  }
  EXPECT_EQ(pressing, engagement->pressing_count());
  EXPECT_GT(pressing, 0);
  EXPECT_LE(pressing, 4) << "the crowd limits itself; it does not queue behind "
                            "a fixed cast of attackers";
  EXPECT_LT(pressing, static_cast<int>(engagement->engagement_slots.size()));
}

TEST_F(RpgEngagementSystemTest, AFighterBehindAFriendDoesNotPress) {
  auto* commander = create_unit(world, 0.0F, 0.0F, 1);
  commander->get_component<TransformComponent>()->rotation.y = 0.0F;

  create_unit(world, 0.0F, 1.8F, 2);
  auto* screened = create_unit(world, 0.0F, 3.2F, 2);

  Game::Systems::RpgCombat::refresh_commander_engagement(&world, commander->get_id());

  auto* engagement = commander->get_component<RpgEngagementComponent>();
  ASSERT_NE(engagement, nullptr);
  for (auto const& slot : engagement->engagement_slots) {
    if (slot.entity_id == screened->get_id()) {
      EXPECT_TRUE(slot.obstructed);
      EXPECT_FALSE(slot.pressing);
    }
  }
}

TEST_F(RpgEngagementSystemTest, WaitingFightersDoNotShareOneRadius) {
  auto* commander = create_unit(world, 0.0F, 0.0F, 1);
  commander->get_component<TransformComponent>()->rotation.y = 0.0F;

  std::vector<Entity*> crowd;
  for (int i = 0; i < 6; ++i) {
    float const angle = static_cast<float>(i) * 1.05F;
    crowd.push_back(
        create_unit(world,
                    std::sin(angle) * (2.6F + (0.25F * static_cast<float>(i))),
                    std::cos(angle) * (2.6F + (0.25F * static_cast<float>(i))),
                    2));
    crowd.back()->get_component<UnitComponent>()->render_individuals_per_unit_override =
        1;
  }

  for (int tick = 0; tick < 40; ++tick) {
    Game::Systems::RpgCombat::tick_rpg_combat(&world, commander->get_id(), 0.05F);
  }

  std::vector<float> distances;
  for (auto* fighter : crowd) {
    auto const* transform = fighter->get_component<TransformComponent>();
    distances.push_back(std::hypot(transform->position.x, transform->position.z));
  }
  auto const [min_it, max_it] = std::minmax_element(distances.begin(), distances.end());
  EXPECT_GT(*max_it - *min_it, 0.35F)
      << "every fighter settled on the same radius, which is a visible circle";
}

TEST_F(RpgEngagementSystemTest, EnemiesTurnAtABodysRateNotInstantly) {
  auto* commander = create_unit(world, 0.0F, 0.0F, 1);
  auto* enemy = create_unit(world, 0.0F, 2.0F, 2);
  enemy->get_component<UnitComponent>()->render_individuals_per_unit_override = 1;

  auto* enemy_transform = enemy->get_component<TransformComponent>();
  enemy_transform->rotation.y = 0.0F;
  enemy_transform->desired_yaw = 0.0F;
  enemy_transform->has_desired_yaw = true;

  Game::Systems::RpgCombat::tick_rpg_combat(&world, commander->get_id(), 0.016F);

  ASSERT_TRUE(enemy_transform->has_desired_yaw);
  float const turned =
      std::abs(std::fmod(enemy_transform->desired_yaw + 540.0F, 360.0F) - 180.0F);
  EXPECT_GT(turned, 0.0F) << "the body did not begin to come round at all";
  EXPECT_LT(turned, 10.0F)
      << "the body snapped a half turn in one frame instead of turning at a rate";
}

// The player walks round a rival who is throwing blow after blow. One who only
// turned between them stood with his back to the player and struck thin air.
TEST_F(RpgEngagementSystemTest, ARivalFacesHisManUntilTheWeaponIsOnItsWay) {
  namespace Actions = Game::Systems::CombatActions;
  constexpr float k_tick = 1.0F / 60.0F;
  auto* player = create_unit(world, 0.0F, 0.0F, 1);
  player->add_component<CommanderComponent>()->fpv_controlled = true;
  auto* rival = create_unit(world, 0.0F, 1.5F, 2);
  rival->get_component<UnitComponent>()->render_individuals_per_unit_override = 1;
  rival->add_component<MovementComponent>();
  auto* action = rival->add_component<RpgCommanderActionComponent>();
  action->combat_action_id =
      static_cast<std::uint8_t>(Actions::CombatActionId::RtsSwordStrike);
  action->active_target_id = player->get_id();
  action->action_running = true;
  auto const timing = Actions::action_timing(*Actions::running_blow(action));

  Game::Systems::MovementSystem movement;
  auto const turned_in_a_tick = [&](float phase) {
    auto* body = rival->get_component<TransformComponent>();
    body->rotation.y = 90.0F;
    body->has_desired_yaw = false;
    action->normalized_action_time = phase;
    Game::Systems::RpgCombat::tick_rpg_combat(&world, player->get_id(), k_tick);
    movement.update(&world, k_tick);
    return body->rotation.y - 90.0F;
  };

  EXPECT_GT(turned_in_a_tick(0.5F * timing.strike), 3.0F);
  EXPECT_FLOAT_EQ(turned_in_a_tick(0.5F * (timing.strike + timing.strike_end)), 0.0F)
      << "a weapon on its way lands where it was aimed";
  EXPECT_GT(turned_in_a_tick(0.5F * (timing.strike_end + 1.0F)), 3.0F);
}

// He used to look where he walked, and showed the player his flank on the way round.
TEST_F(RpgEngagementSystemTest, AManWhoCirclesTheCommanderKeepsHisEyesOnHim) {
  constexpr float k_tick = 1.0F / 60.0F;
  auto* player = create_unit(world, 0.0F, 0.0F, 1);
  auto* led = player->add_component<CommanderComponent>();
  led->fpv_controlled = true;
  auto* rival = create_unit(world, 0.0F, 3.0F, 2);
  rival->get_component<UnitComponent>()->render_individuals_per_unit_override = 1;
  rival->add_component<AttackComponent>()->current_mode =
      AttackComponent::CombatMode::Melee;
  auto* legs = rival->add_component<MovementComponent>();
  auto* body = rival->get_component<TransformComponent>();
  body->rotation.y = 180.0F;

  auto const looks_after_a_second_sideways = [&] {
    for (int tick = 0; tick < 60; ++tick) {
      Game::Systems::RpgCombat::tick_rpg_combat(&world, player->get_id(), k_tick);
      legs->set_manual_velocity(1.5F, 0.0F);
      (void)Game::Systems::MovementHeading::finalize_orientation(
          world, rival, body, legs, nullptr, k_tick);
    }
    return Game::Systems::signed_yaw_delta(0.0F, body->rotation.y);
  };
  EXPECT_NEAR(std::abs(looks_after_a_second_sideways()), 180.0F, 1.0F);

  led->fpv_controlled = false;
  EXPECT_NEAR(looks_after_a_second_sideways(), 90.0F, 1.0F)
      << "an army's man looks where he goes";
}

// On the edge of the ring he was in the fight and out of it with every pace, and the
// camera and the player's stance with him.
TEST_F(RpgEngagementSystemTest, AManOnTheEdgeOfTheRingIsInItUntilHeHasLeft) {
  auto* commander = create_unit(world, 0.0F, 0.0F, 1);
  auto* foe = create_unit(world, 0.0F, 5.2F, 2);
  auto const is_in_it_at = [&](float distance) {
    foe->get_component<TransformComponent>()->position.z = distance;
    Game::Systems::RpgCombat::refresh_commander_engagement(&world, commander->get_id());
    return commander->get_component<RpgEngagementComponent>()->slot_of(foe->get_id()) !=
           nullptr;
  };
  EXPECT_FALSE(is_in_it_at(5.2F));
  EXPECT_TRUE(is_in_it_at(4.8F));
  EXPECT_TRUE(is_in_it_at(5.2F));
  EXPECT_TRUE(is_in_it_at(6.4F));
  EXPECT_FALSE(is_in_it_at(6.6F));
  EXPECT_FALSE(is_in_it_at(5.2F));
}

TEST_F(RpgEngagementSystemTest, OnlyMenOnFootAndHandToHandFightInTheRing) {
  using Game::Systems::CombatRules::fights_in_the_ring;
  auto* player = create_unit(world, 0.0F, 0.0F, 1);
  auto* led = player->add_component<CommanderComponent>();
  player->add_component<AttackComponent>()->current_mode =
      AttackComponent::CombatMode::Melee;
  auto const joins_at = [&](float x) {
    auto* man = create_unit(world, x, 2.0F, 2);
    man->get_component<UnitComponent>()->spawn_type = Game::Units::SpawnType::Swordsman;
    man->add_component<AttackComponent>()->current_mode =
        AttackComponent::CombatMode::Melee;
    return man;
  };
  auto* swordsman = joins_at(0.0F);
  auto* rider = joins_at(1.0F);
  rider->get_component<UnitComponent>()->spawn_type =
      Game::Units::SpawnType::MountedSwordsman;
  auto* archer = joins_at(-1.0F);
  archer->get_component<AttackComponent>()->current_mode =
      AttackComponent::CombatMode::Ranged;
  auto* company = joins_at(2.0F);
  company->add_component<FormationPresentationComponent>();
  auto* far_off = joins_at(20.0F);
  Game::Systems::RpgCombat::refresh_commander_engagement(&world, player->get_id());

  EXPECT_FALSE(fights_in_the_ring(world, *player)) << "nobody drives him yet";
  EXPECT_FALSE(fights_in_the_ring(world, *swordsman));
  led->fpv_controlled = true;
  EXPECT_TRUE(fights_in_the_ring(world, *player));
  EXPECT_TRUE(fights_in_the_ring(world, *swordsman));
  EXPECT_FALSE(fights_in_the_ring(world, *rider)) << "a horse does not step sideways";
  EXPECT_FALSE(fights_in_the_ring(world, *archer));
  EXPECT_FALSE(fights_in_the_ring(world, *company)) << "it draws up its own men";
  EXPECT_FALSE(fights_in_the_ring(world, *far_off));
}

TEST_F(RpgEngagementSystemTest, IgnoresAlliesDeadUnitsAndUnitsOutsideRing) {
  auto* commander = create_unit(world, 0.0F, 0.0F, 1);
  auto* commander_transform = commander->get_component<TransformComponent>();
  ASSERT_NE(commander_transform, nullptr);
  commander_transform->rotation.y = 0.0F;

  auto* enemy = create_unit(world, 0.0F, 2.0F, 2);
  create_unit(world, 0.0F, 2.2F, 1);
  create_unit(world, 0.0F, 8.0F, 2);
  auto* dead_enemy = create_unit(world, 1.0F, 1.0F, 2);
  dead_enemy->get_component<UnitComponent>()->health = 0;

  Game::Systems::RpgCombat::refresh_commander_engagement(&world, commander->get_id());

  auto* engagement = commander->get_component<RpgEngagementComponent>();
  ASSERT_NE(engagement, nullptr);
  ASSERT_EQ(engagement->engagement_slots.size(), 1U);
  EXPECT_EQ(engagement->engagement_slots.front().entity_id, enemy->get_id());
  EXPECT_TRUE(engagement->engagement_slots.front().pressing);
  EXPECT_EQ(engagement->pressing_count(), 1);
}

// The ring used to pull every single body near the commander: a siege tower drove
// at him and a healer walked up to be cut down.
TEST_F(RpgEngagementSystemTest, EnginesAndPeacefulFolkAreNotDrawnToTheCommander) {
  auto* commander = create_unit(world, 0.0F, 0.0F, 1);
  using Game::Units::SpawnType;
  for (auto const type : {SpawnType::SiegeTower,
                          SpawnType::Ram,
                          SpawnType::Catapult,
                          SpawnType::Healer,
                          SpawnType::Philosopher}) {
    auto* other = create_unit(world, 0.0F, 3.0F, 2);
    other->get_component<UnitComponent>()->spawn_type = type;
    other->get_component<UnitComponent>()->render_individuals_per_unit_override = 1;
    other->get_component<TransformComponent>()->rotation.y = 90.0F;

    Game::Systems::RpgCombat::tick_rpg_combat(&world, commander->get_id(), 0.1F);

    auto const* engagement = commander->get_component<RpgEngagementComponent>();
    ASSERT_NE(engagement, nullptr);
    EXPECT_EQ(engagement->pressing_count(), 0) << static_cast<int>(type);
    auto const* movement = other->get_component<MovementComponent>();
    EXPECT_TRUE(movement == nullptr || !movement->get_has_target())
        << static_cast<int>(type);
    EXPECT_FALSE(other->get_component<TransformComponent>()->has_desired_yaw)
        << static_cast<int>(type);
    world.destroy_entity(other->get_id());
  }
}

TEST_F(RpgEngagementSystemTest, EmptyRingHasNoFightContext) {
  auto* commander = create_unit(world, 0.0F, 0.0F, 1);
  create_unit(world, 0.0F, 20.0F, 2);

  Game::Systems::RpgCombat::refresh_commander_engagement(&world, commander->get_id());

  auto* engagement = commander->get_component<RpgEngagementComponent>();
  ASSERT_NE(engagement, nullptr);
  EXPECT_EQ(engagement->fight_context, FightContext::None);
}

TEST_F(RpgEngagementSystemTest, SingleBodyOpponentsMakeADuel) {
  auto* commander = create_unit(world, 0.0F, 0.0F, 1);
  auto* champion = create_unit(world, 0.0F, 2.0F, 2);
  champion->get_component<UnitComponent>()->render_individuals_per_unit_override = 1;

  Game::Systems::RpgCombat::refresh_commander_engagement(&world, commander->get_id());

  auto* engagement = commander->get_component<RpgEngagementComponent>();
  ASSERT_NE(engagement, nullptr);
  EXPECT_EQ(engagement->fight_context, FightContext::Duel);
}

TEST_F(RpgEngagementSystemTest, FormationOpponentInRingMakesASkirmish) {
  auto* commander = create_unit(world, 0.0F, 0.0F, 1);
  create_unit(world, 0.0F, 2.0F, 2);
  auto* formation = create_unit(world, 1.5F, 2.0F, 2);
  formation->get_component<UnitComponent>()->render_individuals_per_unit_override = 9;

  Game::Systems::RpgCombat::refresh_commander_engagement(&world, commander->get_id());

  auto* engagement = commander->get_component<RpgEngagementComponent>();
  ASSERT_NE(engagement, nullptr);
  EXPECT_EQ(engagement->fight_context, FightContext::Skirmish);
}

TEST_F(RpgEngagementSystemTest, AFighterAlreadyPressingKeepsTheFront) {
  auto* commander = create_unit(world, 0.0F, 0.0F, 1);
  commander->get_component<TransformComponent>()->rotation.y = 0.0F;
  auto* incumbent = create_unit(world, 0.0F, 2.0F, 2);

  Game::Systems::RpgCombat::refresh_commander_engagement(&world, commander->get_id());
  auto* engagement = commander->get_component<RpgEngagementComponent>();
  ASSERT_NE(engagement, nullptr);
  ASSERT_TRUE(engagement->is_pressing(incumbent->get_id()));

  create_unit(world, 0.4F, 1.2F, 2);
  Game::Systems::RpgCombat::refresh_commander_engagement(&world, commander->get_id());

  EXPECT_TRUE(engagement->is_pressing(incumbent->get_id()))
      << "pressure that changes hands every frame reads as flicker, not as a fight";
}

TEST_F(RpgEngagementSystemTest, FormationOpponentsAreNeverDraggedByTheRing) {
  auto* commander = create_unit(world, 0.0F, 0.0F, 1);
  commander->get_component<TransformComponent>()->rotation.y = 0.0F;

  auto* formation = create_unit(world, -2.0F, 1.0F, 2);
  formation->get_component<UnitComponent>()->render_individuals_per_unit_override = 9;
  auto* formation_tf = formation->get_component<TransformComponent>();
  formation_tf->rotation.y = 123.0F;

  auto* single = create_unit(world, 0.0F, 2.0F, 2);
  single->get_component<UnitComponent>()->render_individuals_per_unit_override = 1;
  float const engage_distance =
      Game::Systems::RpgCombat::ideal_engage_distance(*single, *commander);
  single->get_component<TransformComponent>()->position.z = engage_distance;

  Game::Systems::RpgCombat::tick_rpg_combat(&world, commander->get_id(), 0.016F);

  EXPECT_FLOAT_EQ(formation_tf->rotation.y, 123.0F);
  EXPECT_FALSE(formation_tf->has_desired_yaw);
  auto* formation_movement = formation->get_component<MovementComponent>();
  EXPECT_TRUE(formation_movement == nullptr || !formation_movement->get_has_target());

  auto* single_tf = single->get_component<TransformComponent>();
  EXPECT_TRUE(single_tf->has_desired_yaw);
}

TEST_F(RpgEngagementSystemTest, AtMostOnePresserComesFromBehindTheCommander) {
  auto* commander = create_unit(world, 0.0F, 0.0F, 1);
  auto* commander_transform = commander->get_component<TransformComponent>();
  ASSERT_NE(commander_transform, nullptr);
  commander_transform->rotation.y = 0.0F;

  for (int index = 0; index < 8; ++index) {
    float const angle = static_cast<float>(index) * 45.0F * 3.14159265F / 180.0F;
    create_unit(world, std::sin(angle) * 2.2F, std::cos(angle) * 2.2F, 2);
  }

  Game::Systems::RpgCombat::refresh_commander_engagement(&world, commander->get_id());
  auto* engagement = commander->get_component<RpgEngagementComponent>();
  ASSERT_NE(engagement, nullptr);

  int behind = 0;
  for (auto const& slot : engagement->engagement_slots) {
    if (slot.pressing && std::abs(slot.signed_angle_degrees) > 100.0F) {
      ++behind;
    }
  }
  EXPECT_LE(behind, 1)
      << "a crowd may not press from outside the arc the player can see";
  EXPECT_GT(engagement->pressing_count(), 0);
}

TEST_F(RpgEngagementSystemTest, TheAttackerBudgetIsDeterministic) {
  auto build = [](World& target) {
    auto* commander = create_unit(target, 0.0F, 0.0F, 1);
    commander->get_component<TransformComponent>()->rotation.y = 0.0F;
    for (int index = 0; index < 9; ++index) {
      float const angle = static_cast<float>(index) * 40.0F * 3.14159265F / 180.0F;
      create_unit(target, std::sin(angle) * 2.4F, std::cos(angle) * 2.4F, 2);
    }
    return commander->get_id();
  };

  World first;
  World second;
  auto const first_id = build(first);
  auto const second_id = build(second);

  Game::Systems::RpgCombat::refresh_commander_engagement(&first, first_id);
  Game::Systems::RpgCombat::refresh_commander_engagement(&second, second_id);

  auto pressers = [](World& target, EntityID commander_id) {
    std::vector<EntityID> ids;
    auto const* engagement =
        target.get_entity(commander_id)->get_component<RpgEngagementComponent>();
    for (auto const& slot : engagement->engagement_slots) {
      if (slot.pressing) {
        ids.push_back(slot.entity_id);
      }
    }
    std::sort(ids.begin(), ids.end());
    return ids;
  };

  EXPECT_EQ(pressers(first, first_id), pressers(second, second_id))
      << "the same ring must choose the same attackers in two identical worlds";
}

TEST_F(RpgEngagementSystemTest, ACrowdCannotHoldEveryBearingForever) {
  auto* commander = create_unit(world, 0.0F, 0.0F, 1);
  commander->get_component<TransformComponent>()->rotation.y = 0.0F;
  for (int index = 0; index < 10; ++index) {
    float const angle = static_cast<float>(index) * 36.0F * 3.14159265F / 180.0F;
    create_unit(world, std::sin(angle) * 2.3F, std::cos(angle) * 2.3F, 2);
  }

  auto* engagement =
      Engine::Core::get_or_add_component<RpgEngagementComponent>(commander);
  ASSERT_NE(engagement, nullptr);

  int const crowd = 10;
  int const capacity = std::clamp(1 + (crowd / 3), 1, 4);
  std::vector<EntityID> ever_pressed;

  constexpr float k_dt = 1.0F / 60.0F;
  for (int tick = 0; tick < 600; ++tick) {
    engagement->pressure_clock += k_dt;
    Game::Systems::RpgCombat::refresh_commander_engagement(&world, commander->get_id());
    EXPECT_LE(engagement->pressing_count(), capacity)
        << "the ring exceeded its budget at tick " << tick;
    for (auto const& slot : engagement->engagement_slots) {
      if (slot.pressing &&
          std::find(ever_pressed.begin(), ever_pressed.end(), slot.entity_id) ==
              ever_pressed.end()) {
        ever_pressed.push_back(slot.entity_id);
      }
    }
  }

  EXPECT_GT(ever_pressed.size(), static_cast<std::size_t>(capacity))
      << "ten seconds of pressure must rotate through the crowd, not pin the same "
         "attackers on the commander forever";
}

TEST_F(RpgEngagementSystemTest, IdealEngageDistanceScalesWithWeaponReach) {
  auto* commander = create_unit(world, 0.0F, 0.0F, 1);

  auto* swordsman = create_unit(world, 0.0F, 3.0F, 2);
  auto* sword_attack = swordsman->add_component<AttackComponent>();
  sword_attack->current_mode = AttackComponent::CombatMode::Melee;
  sword_attack->melee_range = 1.6F;

  auto* spearman = create_unit(world, 1.0F, 3.0F, 2);
  auto* spear_attack = spearman->add_component<AttackComponent>();
  spear_attack->current_mode = AttackComponent::CombatMode::Melee;
  spear_attack->melee_range = 2.5F;

  float const sword_distance =
      Game::Systems::RpgCombat::ideal_engage_distance(*swordsman, *commander);
  float const spear_distance =
      Game::Systems::RpgCombat::ideal_engage_distance(*spearman, *commander);

  EXPECT_GT(spear_distance, sword_distance);
  EXPECT_GT(spear_distance - sword_distance, 0.8F);

  float const commander_radius = 0.5F;
  EXPECT_LE(sword_distance, sword_attack->melee_range + commander_radius);
  EXPECT_LE(spear_distance, spear_attack->melee_range + commander_radius);
}
