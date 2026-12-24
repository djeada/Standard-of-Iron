#include "saddle_horses.h"

#include "../core/commander_ride.h"
#include "../core/component_core.h"
#include "../core/world.h"
#include "../util/planar_math.h"
#include "../visuals/town_layout.h"

namespace Game::Units {

void put_out_horses(Engine::Core::World& world,
                    const Engine::Core::TransformComponent& stable,
                    Game::Systems::NationID nation) {
  using Engine::Core::SaddleHorseComponent;
  auto const yard = stable;
  auto const front = Game::Systems::direction_from_yaw_degrees(yard.rotation.y);
  for (auto const& stand : Game::Visuals::Town::StableLot::k_stands) {
    float const aside = stand.x * yard.scale.x;
    float const ahead = stand.z * yard.scale.z;
    auto const horse = world.create_entity()->get_id();
    auto* body = world.emplace<Engine::Core::TransformComponent>(horse);
    body->position = {yard.position.x + (front.z * aside) + (front.x * ahead),
                      yard.position.y,
                      yard.position.z - (front.x * aside) + (front.z * ahead)};
    body->rotation.y = yard.rotation.y + stand.yaw;
    body->scale = {SaddleHorseComponent::k_scale,
                   SaddleHorseComponent::k_scale,
                   SaddleHorseComponent::k_scale};
    world.emplace<SaddleHorseComponent>(horse)->nation = nation;
    world.emplace<Engine::Core::RenderableComponent>(horse)->renderer_id =
        "troops/saddle_horse";
  }
}

} // namespace Game::Units
