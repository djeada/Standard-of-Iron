#pragma once

#include <QMatrix4x4>

#include "game/core/entity.h"
#include "game/core/registry.h"

namespace Render::Creature {

// Where the animal under a man has him at this frame's own moment. He wears it only
// while he rides.
struct RiderSeatComponent {
  // A saddle holds him by the hips and takes him along in every tilt and turn. On a
  // floor he stands upright and turns as he likes.
  bool astride{false};
  // The saddle, or the floor under his feet.
  QMatrix4x4 frame;
  // How many degrees his chest is turned round from the way the saddle faces.
  float turn_degrees{0.0F};
  // The stride of the horse: how far through it is, and how much of a gallop.
  float stride_phase{0.0F};
  float gallop{0.0F};
};

// The one a body has, and nothing on foot.
[[nodiscard]] inline auto
rider_seat_of(const Engine::Core::Entity* man) -> const RiderSeatComponent* {
  auto const* registry = man != nullptr ? man->registry() : nullptr;
  return registry != nullptr ? registry->try_get<RiderSeatComponent>(man->get_id())
                             : nullptr;
}

} // namespace Render::Creature
