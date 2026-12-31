#pragma once

#include <gtest/gtest.h>

#include "core/component.h"
#include "core/entity.h"
#include "core/world.h"
#include "systems/default_content.h"
#include "systems/nation_registry.h"
#include "systems/navigation/nav_grid.h"
#include "systems/troop_profile_service.h"
#include "units/spawn_type.h"

namespace Tests::FormationGeometry {

class FormationCombatGeometry : public ::testing::Test {
protected:
  static constexpr int k_map = 48;

  void SetUp() override {
    Game::Systems::NationRegistry::instance().clear();
    Game::Systems::initialize_default_content(
        Game::Systems::NationRegistry::instance());
    Game::Systems::TroopProfileService::instance().clear();
    Game::Systems::TroopProfileService::instance().prime();
    Game::Systems::NavGrid::initialize(k_map, k_map);
  }

  void TearDown() override { Game::Systems::NationRegistry::instance().clear(); }
};

inline auto add_spearmen(Engine::Core::World& world,
                         int owner,
                         float z,
                         float yaw) -> Engine::Core::Entity* {
  auto* entity = world.create_entity();
  auto* transform = entity->add_component<Engine::Core::TransformComponent>();
  auto* unit =
      entity->add_component<Engine::Core::UnitComponent>(120, 120, 2.5F, 15.0F);
  auto* attack = entity->add_component<Engine::Core::AttackComponent>();
  transform->position = {0.0F, 0.0F, z};
  transform->rotation.y = yaw;
  transform->scale = {0.55F, 0.55F, 0.55F};
  unit->owner_id = owner;
  unit->spawn_type = Game::Units::SpawnType::Spearman;
  unit->render_individuals_per_unit_override = 12;
  attack->can_melee = true;
  attack->can_ranged = false;
  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;
  attack->preferred_mode = Engine::Core::AttackComponent::CombatMode::Melee;
  attack->melee_range = 2.5F;
  return entity;
}

} // namespace Tests::FormationGeometry
