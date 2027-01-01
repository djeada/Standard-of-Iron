#pragma once

#include <gtest/gtest.h>
#include <memory>
#include <utility>

#include "game/command/command.h"
#include "game/command/command_dispatcher.h"
#include "game/command/command_queue.h"
#include "game/core/component_economy.h"
#include "game/core/ownership_constants.h"
#include "game/core/world.h"
#include "game/session/session_context.h"
#include "game/session/simulation_clock.h"
#include "game/systems/owner_registry.h"
#include "game/units/spawn_type.h"
#include "game/wildlife/wildlife_species.h"

namespace TestSupport::Commands {

using Engine::Core::EntityID;
using Game::Command::Command;
using Game::Command::CommandQueue;
using Game::Command::Rejection;
using Game::Command::Source;
using Game::Session::ScopedSession;
using Game::Session::SessionContext;

struct Match {
  Match() {
    scope = std::make_unique<ScopedSession>(session);
    auto& owners = session.owners();
    owners.register_owner_with_id(1, Game::Systems::OwnerType::Player, "player");
    owners.register_owner_with_id(2, Game::Systems::OwnerType::AI, "enemy");
    owners.set_owner_team(1, 1);
    owners.set_owner_team(2, 2);
  }

  auto spawn_wildlife(Game::Wildlife::Species species,
                      float x,
                      float z,
                      bool hostile) -> EntityID {
    const EntityID id = spawn(Game::Core::NEUTRAL_OWNER_ID, x, z);
    auto* wildlife = session.world()
                         .get_entity(id)
                         ->add_component<Engine::Core::WildlifeComponent>();
    wildlife->species = species;
    wildlife->hostile_timer = hostile ? 4.0F : 0.0F;
    return id;
  }

  auto spawn(int owner_id, float x, float z) -> EntityID {
    auto* entity = session.world().create_entity();
    auto* transform = entity->add_component<Engine::Core::TransformComponent>();
    transform->position.x = x;
    transform->position.z = z;
    auto* unit =
        entity->add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 5.0F);
    unit->owner_id = owner_id;
    return entity->get_id();
  }

  auto spawn_typed(int owner_id,
                   float x,
                   float z,
                   Game::Units::SpawnType spawn_type) -> EntityID {
    const EntityID id = spawn(owner_id, x, z);
    session.world()
        .get_entity(id)
        ->get_component<Engine::Core::UnitComponent>()
        ->spawn_type = spawn_type;
    return id;
  }

  SessionContext session;
  std::unique_ptr<ScopedSession> scope;
};

inline auto drain(Match& match) -> std::size_t {
  auto& clock = match.session.clock();
  clock.advance(clock.tick_seconds());
  EXPECT_TRUE(clock.consume_tick());
  return match.session.commands().drain(match.session.world(), clock.tick());
}

inline auto spawn_builder(Match& match, int owner_id)
    -> std::pair<EntityID, Engine::Core::BuilderProductionComponent*> {
  const EntityID id = match.spawn(owner_id, 0.0F, 0.0F);
  auto* entity = match.session.world().get_entity(id);
  entity->get_component<Engine::Core::UnitComponent>()->spawn_type =
      Game::Units::SpawnType::Builder;
  entity->add_component<Engine::Core::MovementComponent>();
  return {id, entity->add_component<Engine::Core::BuilderProductionComponent>()};
}

} // namespace TestSupport::Commands
