#include <algorithm>
#include <cmath>
#include <limits>

#include "game/formation/army_formation_service.h"
#include "game/map/map_definition.h"
#include "game/systems/formation_combat_geometry.h"
#include "game/systems/movement/local_avoidance_system.h"
#include "game/systems/movement/route_follow_system.h"
#include "game/systems/navigation/pathfinding.h"
#include "game/units/troop_config.h"
#include "tests/support/movement_test_access.h"
#include "tests/systems/command_service/fixture.h"

namespace TestSupport::Movement {

TEST_F(CommandServiceTest, PlannedMoveExpandsSharedDestinationIntoFormationSlots) {
  Engine::Core::World world;

  auto* left = create_unit(world, -10.0F, -2.0F, Game::Units::SpawnType::Archer);
  auto* center = create_unit(world, -10.0F, 0.0F, Game::Units::SpawnType::Archer);
  auto* right = create_unit(world, -10.0F, 2.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(left, nullptr);
  ASSERT_NE(center, nullptr);
  ASSERT_NE(right, nullptr);

  auto* left_movement = left->get_component<Engine::Core::MovementComponent>();
  auto* center_movement = center->get_component<Engine::Core::MovementComponent>();
  auto* right_movement = right->get_component<Engine::Core::MovementComponent>();
  auto* left_transform = left->get_component<Engine::Core::TransformComponent>();
  auto* center_transform = center->get_component<Engine::Core::TransformComponent>();
  auto* right_transform = right->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(left_movement, nullptr);
  ASSERT_NE(center_movement, nullptr);
  ASSERT_NE(right_movement, nullptr);
  ASSERT_NE(left_transform, nullptr);
  ASSERT_NE(center_transform, nullptr);
  ASSERT_NE(right_transform, nullptr);

  QVector3D const shared_target(10.0F, 0.0F, 0.0F);
  std::vector<Engine::Core::EntityID> const selected_units = {
      left->get_id(), center->get_id(), right->get_id()};
  auto const plan = Game::Systems::CommandService::plan_ground_move(
      world, selected_units, shared_target);
  Game::Systems::CommandService::issue_ground_move(world, selected_units, plan);

  auto const distinct_goal_count = [=]() {
    std::vector<std::pair<float, float>> goals = {
        {left_movement->get_goal_x(), left_movement->get_goal_y()},
        {center_movement->get_goal_x(), center_movement->get_goal_y()},
        {right_movement->get_goal_x(), right_movement->get_goal_y()}};
    std::sort(goals.begin(), goals.end());
    goals.erase(std::unique(goals.begin(), goals.end()), goals.end());
    return goals.size();
  }();

  EXPECT_EQ(distinct_goal_count, 3U);
}

TEST_F(CommandServiceTest, GroupSlotAssignmentIsStableAcrossSelectionOrder) {
  Engine::Core::World world;
  auto* left = create_unit(world, -10.0F, -3.0F, Game::Units::SpawnType::Archer);
  auto* center = create_unit(world, -10.0F, 0.0F, Game::Units::SpawnType::Archer);
  auto* right = create_unit(world, -10.0F, 3.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(left, nullptr);
  ASSERT_NE(center, nullptr);
  ASSERT_NE(right, nullptr);

  QVector3D const target(10.0F, 0.0F, 0.0F);
  auto const slots_at = [&](const std::vector<Engine::Core::EntityID>& units,
                            const QVector3D& spot) {
    return Game::Systems::CommandService::plan_ground_move(world, units, spot)
        .member_slots;
  };
  auto const forward =
      slots_at({left->get_id(), center->get_id(), right->get_id()}, target);
  auto const reversed =
      slots_at({right->get_id(), center->get_id(), left->get_id()}, target);
  ASSERT_EQ(forward.size(), 3U);
  ASSERT_EQ(reversed.size(), 3U);

  auto position_for = [](auto const& resolved_slots, Engine::Core::EntityID member) {
    auto const it =
        std::find_if(resolved_slots.begin(),
                     resolved_slots.end(),
                     [&](auto const& slot) { return slot.member == member; });
    EXPECT_NE(it, resolved_slots.end());
    return it != resolved_slots.end() ? it->position : QVector3D{};
  };
  for (auto const member : {left->get_id(), center->get_id(), right->get_id()}) {
    QVector3D const lhs = position_for(forward, member);
    QVector3D const rhs = position_for(reversed, member);
    EXPECT_NEAR(lhs.x(), rhs.x(), 0.001F);
    EXPECT_NEAR(lhs.z(), rhs.z(), 0.001F);
  }
  for (auto const& slot : forward) {
    EXPECT_NEAR(slot.facing_angle, 90.0F, 0.001F);
  }
  for (auto const& slot : reversed) {
    EXPECT_NEAR(slot.facing_angle, 90.0F, 0.001F);
  }

  EXPECT_LT(position_for(forward, left->get_id()).z(),
            position_for(forward, center->get_id()).z());
  EXPECT_LT(position_for(forward, center->get_id()).z(),
            position_for(forward, right->get_id()).z());

  auto const edited = slots_at({left->get_id(), center->get_id(), right->get_id()},
                               target + QVector3D(0.2F, 0.0F, 0.1F));
  ASSERT_EQ(edited.size(), forward.size());
  for (std::size_t index = 0; index < forward.size(); ++index) {
    EXPECT_EQ(edited[index].stable_slot_id, forward[index].stable_slot_id);
  }
}

TEST_F(CommandServiceTest, GroupMovePreservesExistingArmyFormationSlotIdentity) {
  Engine::Core::World world;
  auto* first = create_unit(world, -8.0F, -3.0F, Game::Units::SpawnType::Spearman);
  auto* second = create_unit(world, -8.0F, 0.0F, Game::Units::SpawnType::Spearman);
  auto* third = create_unit(world, -8.0F, 3.0F, Game::Units::SpawnType::Spearman);
  ASSERT_NE(first, nullptr);
  ASSERT_NE(second, nullptr);
  ASSERT_NE(third, nullptr);

  std::vector<Engine::Core::EntityID> const units = {
      first->get_id(), second->get_id(), third->get_id()};
  Game::Formation::ArmyFormationRequest request;
  request.members = units;
  request.anchor = QVector3D(-8.0F, 0.0F, 0.0F);
  request.facing = 90.0F;
  auto const committed = Game::Formation::ArmyFormationService::commit(world, request);
  ASSERT_TRUE(committed.valid);
  ASSERT_NE(committed.group_id, Game::Formation::k_invalid_group);

  auto const first_plan = Game::Systems::CommandService::plan_ground_move(
      world, units, QVector3D(10.0F, 0.0F, 0.0F));
  auto const edited_plan = Game::Systems::CommandService::plan_ground_move(
      world, units, QVector3D(10.2F, 0.0F, 0.1F));
  ASSERT_EQ(first_plan.member_slots.size(), units.size());
  ASSERT_EQ(edited_plan.member_slots.size(), units.size());

  for (std::size_t index = 0; index < units.size(); ++index) {
    EXPECT_EQ(first_plan.member_slots[index].stable_slot_id,
              committed.stable_slot_ids[index]);
    EXPECT_EQ(edited_plan.member_slots[index].stable_slot_id,
              committed.stable_slot_ids[index]);
  }
}

TEST_F(CommandServiceTest, BlockedGroupSlotsAreDeclaredAndNotIssuedAsSharedGoals) {
  Engine::Core::World world;
  auto* first = create_unit(world, -10.0F, -2.0F, Game::Units::SpawnType::Archer);
  auto* second = create_unit(world, -10.0F, 2.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(first, nullptr);
  ASSERT_NE(second, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();
  for (int z = 0; z < 32; ++z) {
    for (int x = 0; x < 32; ++x) {
      pathfinder->set_obstacle(x, z, true);
    }
  }

  std::vector<Engine::Core::EntityID> const units = {first->get_id(), second->get_id()};
  auto const plan = Game::Systems::CommandService::plan_ground_move(
      world, units, QVector3D(10.0F, 0.0F, 0.0F));
  ASSERT_EQ(plan.member_slots.size(), units.size());
  EXPECT_TRUE(std::all_of(
      plan.member_slots.begin(), plan.member_slots.end(), [](auto const& slot) {
        return slot.placement == Game::Systems::CommandService::SlotPlacement::Blocked;
      }));
  EXPECT_EQ(plan.member_slots[0].position, QVector3D(-10.0F, 0.0F, -2.0F));
  EXPECT_EQ(plan.member_slots[1].position, QVector3D(-10.0F, 0.0F, 2.0F));

  Game::Systems::CommandService::issue_ground_move(world, units, plan);
  EXPECT_FALSE(
      first->get_component<Engine::Core::MovementComponent>()->get_has_target());
  EXPECT_FALSE(
      second->get_component<Engine::Core::MovementComponent>()->get_has_target());
}

TEST_F(CommandServiceTest, GroupSlotsMustBeReachableNotMerelyWalkable) {
  Engine::Core::World world;
  auto* first = create_unit(world, -10.0F, -2.0F, Game::Units::SpawnType::Archer);
  auto* second = create_unit(world, -10.0F, 2.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(first, nullptr);
  ASSERT_NE(second, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();
  for (int z = 0; z < 32; ++z) {
    pathfinder->set_obstacle(16, z, true);
  }

  std::vector<Engine::Core::EntityID> const units = {first->get_id(), second->get_id()};
  QVector3D const requested(10.0F, 0.0F, 0.0F);
  auto const plan =
      Game::Systems::CommandService::plan_ground_move(world, units, requested);
  ASSERT_EQ(plan.member_slots.size(), units.size());

  for (auto const& slot : plan.member_slots) {
    EXPECT_LT(slot.position.x(), 16.0F)
        << "a member was sent to a slot on the far side of the wall";
    if (slot.placement != Game::Systems::CommandService::SlotPlacement::Blocked) {
      auto* entity = world.get_entity(slot.member);
      ASSERT_NE(entity, nullptr);
      auto const* transform = entity->get_component<Engine::Core::TransformComponent>();
      ASSERT_NE(transform, nullptr);
      auto const route = pathfinder->find_path(
          Game::Systems::NavGrid::world_to_grid(transform->position.x,
                                                transform->position.z),
          Game::Systems::NavGrid::world_to_grid(slot.position.x(), slot.position.z()));
      ASSERT_FALSE(route.empty());
      EXPECT_TRUE(route.back() == Game::Systems::NavGrid::world_to_grid(
                                      slot.position.x(), slot.position.z()))
          << "an issued slot was not actually reachable";
    }
  }
}

TEST_F(CommandServiceTest, FormationMovePreservesCurrentRelativeShape) {
  Engine::Core::World world;
  auto* first = create_unit(world, -8.0F, -3.0F, Game::Units::SpawnType::Spearman);
  auto* second = create_unit(world, -5.0F, -3.0F, Game::Units::SpawnType::Spearman);
  auto* third = create_unit(world, -2.0F, -3.0F, Game::Units::SpawnType::Spearman);
  ASSERT_NE(first, nullptr);
  ASSERT_NE(second, nullptr);
  ASSERT_NE(third, nullptr);

  std::vector<Engine::Core::EntityID> const units = {
      first->get_id(), second->get_id(), third->get_id()};
  auto const plan = Game::Systems::CommandService::plan_ground_move(
      world,
      units,
      QVector3D(8.0F, 0.0F, 4.0F),
      Game::Systems::CommandService::Standing::AsTheyStand);

  ASSERT_EQ(plan.member_slots.size(), 3U);
  EXPECT_TRUE(plan.preserve_formation_mode);
  EXPECT_LT(plan.member_slots[0].position.x(), plan.member_slots[1].position.x());
  EXPECT_LT(plan.member_slots[1].position.x(), plan.member_slots[2].position.x());
  EXPECT_NEAR(plan.member_slots[1].position.x() - plan.member_slots[0].position.x(),
              3.0F,
              0.01F);
  EXPECT_NEAR(plan.member_slots[2].position.x() - plan.member_slots[1].position.x(),
              3.0F,
              0.01F);
  float const facing = plan.member_slots.front().facing_angle;
  EXPECT_NE(facing, 0.0F);
  for (auto const& slot : plan.member_slots) {
    EXPECT_FLOAT_EQ(slot.facing_angle, facing);
  }
}

TEST_F(CommandServiceTest, PlannedMoveUsesLargeUnitFootprintForSharedDestination) {
  Engine::Core::World world;

  std::vector<Engine::Core::Entity*> units = {
      create_unit(world, -10.0F, -2.0F, Game::Units::SpawnType::Elephant),
      create_unit(world, -10.0F, 0.0F, Game::Units::SpawnType::Spearman),
      create_unit(world, -10.0F, 2.0F, Game::Units::SpawnType::Elephant),
      create_unit(world, -12.0F, -1.0F, Game::Units::SpawnType::Spearman)};
  for (auto* unit : units) {
    ASSERT_NE(unit, nullptr);
  }

  QVector3D const shared_target(10.0F, 0.0F, 0.0F);
  std::vector<Engine::Core::EntityID> const selected_units = {
      units[0]->get_id(), units[1]->get_id(), units[2]->get_id(), units[3]->get_id()};
  auto const plan = Game::Systems::CommandService::plan_ground_move(
      world, selected_units, shared_target);
  Game::Systems::CommandService::issue_ground_move(world, selected_units, plan);

  float min_distance_sq = std::numeric_limits<float>::max();
  for (std::size_t i = 0; i < units.size(); ++i) {
    auto* lhs = units[i]->get_component<Engine::Core::MovementComponent>();
    ASSERT_NE(lhs, nullptr);
    for (std::size_t j = i + 1; j < units.size(); ++j) {
      auto* rhs = units[j]->get_component<Engine::Core::MovementComponent>();
      ASSERT_NE(rhs, nullptr);
      float const dx = lhs->get_goal_x() - rhs->get_goal_x();
      float const dz = lhs->get_goal_y() - rhs->get_goal_y();
      min_distance_sq = std::min(min_distance_sq, dx * dx + dz * dz);
    }
  }

  EXPECT_GT(min_distance_sq, 3.0F);
}

TEST_F(CommandServiceTest, AttackTargetDefersApproachGeometryToCombatSystem) {
  Engine::Core::World world;

  auto* target = create_unit(world, 10.0F, 0.0F, Game::Units::SpawnType::Swordsman);
  ASSERT_NE(target, nullptr);
  auto* target_unit = target->get_component<Engine::Core::UnitComponent>();
  ASSERT_NE(target_unit, nullptr);
  target_unit->owner_id = 2;

  std::vector<Engine::Core::Entity*> attackers = {
      create_unit(world, 0.0F, -1.0F, Game::Units::SpawnType::Spearman),
      create_unit(world, 0.0F, 0.0F, Game::Units::SpawnType::Spearman),
      create_unit(world, 0.0F, 1.0F, Game::Units::SpawnType::Spearman)};
  for (auto* attacker : attackers) {
    ASSERT_NE(attacker, nullptr);
    auto* unit = attacker->get_component<Engine::Core::UnitComponent>();
    ASSERT_NE(unit, nullptr);
    unit->owner_id = 1;
    auto* attack = attacker->add_component<Engine::Core::AttackComponent>();
    ASSERT_NE(attack, nullptr);
    attack->can_melee = true;
    attack->can_ranged = false;
    attack->preferred_mode = Engine::Core::AttackComponent::CombatMode::Melee;
  }

  Game::Systems::CommandService::attack_target(
      world,
      {attackers[0]->get_id(), attackers[1]->get_id(), attackers[2]->get_id()},
      target->get_id(),
      true);

  for (auto* attacker : attackers) {
    auto* movement = attacker->get_component<Engine::Core::MovementComponent>();
    auto* attack_target =
        attacker->get_component<Engine::Core::AttackTargetComponent>();
    ASSERT_NE(movement, nullptr);
    ASSERT_NE(attack_target, nullptr);
    EXPECT_FALSE(movement->get_has_target());
    EXPECT_EQ(attack_target->target_id, target->get_id());
    EXPECT_TRUE(attack_target->should_chase);
  }
}

TEST_F(CommandServiceTest, AttackTargetCannotReplaceALivingMeleeLock) {
  Engine::Core::World world;

  auto* old_target = create_unit(world, 1.0F, 0.0F, Game::Units::SpawnType::Swordsman);
  auto* new_target = create_unit(world, 12.0F, 0.0F, Game::Units::SpawnType::Swordsman);
  auto* attacker = create_unit(world, 0.0F, 0.0F, Game::Units::SpawnType::Spearman);
  ASSERT_NE(old_target, nullptr);
  ASSERT_NE(new_target, nullptr);
  ASSERT_NE(attacker, nullptr);

  old_target->get_component<Engine::Core::UnitComponent>()->owner_id = 2;
  new_target->get_component<Engine::Core::UnitComponent>()->owner_id = 2;
  attacker->get_component<Engine::Core::UnitComponent>()->owner_id = 1;

  auto* attack = attacker->add_component<Engine::Core::AttackComponent>();
  ASSERT_NE(attack, nullptr);
  attack->can_melee = true;
  attack->can_ranged = false;
  attack->preferred_mode = Engine::Core::AttackComponent::CombatMode::Melee;
  attack->in_melee_lock = true;
  attack->melee_lock_target_id = old_target->get_id();

  Game::Systems::CommandService::attack_target(
      world, {attacker->get_id()}, new_target->get_id(), true);

  EXPECT_TRUE(attack->in_melee_lock);
  EXPECT_EQ(attack->melee_lock_target_id, old_target->get_id());
  EXPECT_EQ(attacker->get_component<Engine::Core::AttackTargetComponent>(), nullptr);

  old_target->get_component<Engine::Core::UnitComponent>()->health = 0;
  Game::Systems::CommandService::attack_target(
      world, {attacker->get_id()}, new_target->get_id(), true);

  EXPECT_FALSE(attack->in_melee_lock);
  EXPECT_EQ(attack->melee_lock_target_id, 0U);

  auto* attack_target = attacker->get_component<Engine::Core::AttackTargetComponent>();
  ASSERT_NE(attack_target, nullptr);
  EXPECT_EQ(attack_target->target_id, new_target->get_id());
  EXPECT_TRUE(attack_target->is_player_command);
}

} // namespace TestSupport::Movement
