#include "vessels.h"

#include "../core/vessel.h"
#include "../core/world.h"
#include "../map/harbour.h"

namespace Game::Units {

void put_out_vessel(Engine::Core::World& world,
                    const Game::Map::Mooring& mooring,
                    Game::Systems::NationID nation,
                    int owner_id) {
  constexpr float k_size = Game::Visuals::Vessels::k_scale;
  auto const vessel = world.create_entity()->get_id();
  auto* body = world.emplace<Engine::Core::TransformComponent>(vessel);
  body->position = {mooring.at.x, mooring.level, mooring.at.z};
  body->rotation.y = mooring.yaw;
  body->scale = {k_size, k_size, k_size};
  *world.emplace<Engine::Core::VesselComponent>(vessel) = {
      .kind = mooring.kind, .nation = nation, .owner_id = owner_id};
  world.emplace<Engine::Core::RenderableComponent>(vessel)->renderer_id =
      Game::Visuals::Vessels::k_renderer;
}

} // namespace Game::Units
