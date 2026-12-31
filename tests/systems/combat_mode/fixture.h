#pragma once

#include <gtest/gtest.h>
#include <initializer_list>
#include <memory>

#include "core/component_combat.h"
#include "core/world.h"
#include "systems/combat_actions/combat_action_id.h"

namespace Tests::CombatMode {

using Engine::Core::CombatStateComponent;
using Engine::Core::Entity;
using Engine::Core::EntityID;
using Engine::Core::RpgCommanderActionComponent;
using Engine::Core::World;

class CombatModeTest : public ::testing::Test {
protected:
  void SetUp() override;
  void TearDown() override;

  std::unique_ptr<World> world;
};

void advance_projectiles(World& world, float total_time = 1.5F, float step = 0.1F);
void complete_authored_action(World& world, Entity& attacker);
void use_single_body_combat_geometry(std::initializer_list<Entity*> entities);

auto make_fpv_commander(World& world, float x, float z) -> Entity*;
auto make_fpv_spear_commander(World& world, float x, float z) -> Entity*;
auto make_fpv_bow_commander(World& world, float x, float z) -> Entity*;
auto make_fpv_mounted_sword_commander(World& world, float x, float z) -> Entity*;
auto make_fpv_mounted_spear_commander(World& world, float x, float z) -> Entity*;
auto make_enemy_soldier(World& world, float x, float z) -> Entity*;
auto make_enemy_cavalry(World& world, float x, float z) -> Entity*;
auto make_mounted_attacker(World& world, float x, float z) -> Entity*;

auto begin_commander_strike(Entity* commander,
                            EntityID locked_target_id) -> CombatStateComponent*;
auto start_authored_action_at(Entity* entity,
                              Game::Systems::CombatActions::CombatActionId id,
                              float normalized_time) -> RpgCommanderActionComponent*;
auto action_seconds(Game::Systems::CombatActions::CombatActionId id,
                    float normalized_delta) -> float;

} // namespace Tests::CombatMode
