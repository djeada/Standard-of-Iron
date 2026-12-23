#pragma once

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>
#include <utility>

#include "../../core/component.h"
#include "../formation_combat_geometry.h"
#include "combat_random.h"

namespace Game::Systems::Combat {

struct LocalContactVector {
  float x{0.0F};
  float z{0.0F};
  float distance{0.0F};

  // The bearing costs an arctangent, so only whoever turns by it asks.
  [[nodiscard]] auto yaw() const noexcept -> float {
    return distance > 0.0001F ? std::atan2(x, z) * 180.0F / std::numbers::pi_v<float>
                              : 0.0F;
  }
};

[[nodiscard]] inline auto hash_unit_float(std::uint32_t seed,
                                          std::uint32_t salt) noexcept -> float {
  return hash_to_unit_open(seed ^ salt);
}

[[nodiscard]] inline auto
find_live_slot(const FormationCombat::FormationLayout& layout,
               std::uint16_t stable_index) -> const FormationCombat::SoldierSlot* {
  auto const found = std::lower_bound(
      layout.live_slots.begin(),
      layout.live_slots.end(),
      stable_index,
      [](auto const& slot, std::uint16_t index) { return slot.index < index; });
  return found != layout.live_slots.end() && found->index == stable_index ? &*found
                                                                          : nullptr;
}

struct YawBasis {
  float sin_yaw{0.0F};
  float cos_yaw{1.0F};
};

[[nodiscard]] inline auto yaw_basis(float yaw_degrees) -> YawBasis {
  thread_local float cached_degrees = std::numeric_limits<float>::quiet_NaN();
  thread_local YawBasis cached;
  if (yaw_degrees != cached_degrees) {
    float const yaw = yaw_degrees * std::numbers::pi_v<float> / 180.0F;
    cached = {std::sin(yaw), std::cos(yaw)};
    cached_degrees = yaw_degrees;
  }
  return cached;
}

[[nodiscard]] inline auto local_to_world(const Engine::Core::TransformComponent& actor,
                                         float local_x,
                                         float local_z) -> QVector3D {
  auto const basis = yaw_basis(actor.rotation.y);
  float const sin_yaw = basis.sin_yaw;
  float const cos_yaw = basis.cos_yaw;
  return {actor.position.x + cos_yaw * local_x + sin_yaw * local_z,
          actor.position.y,
          actor.position.z - sin_yaw * local_x + cos_yaw * local_z};
}

[[nodiscard]] inline auto
local_contact_vector(const Engine::Core::TransformComponent& actor,
                     float source_local_x,
                     float source_local_z,
                     float target_world_x,
                     float target_world_z) -> LocalContactVector {
  auto const basis = yaw_basis(actor.rotation.y);
  float const sin_yaw = basis.sin_yaw;
  float const cos_yaw = basis.cos_yaw;
  float const source_world_x =
      actor.position.x + cos_yaw * source_local_x + sin_yaw * source_local_z;
  float const source_world_z =
      actor.position.z - sin_yaw * source_local_x + cos_yaw * source_local_z;
  float const world_x = target_world_x - source_world_x;
  float const world_z = target_world_z - source_world_z;

  LocalContactVector result;
  result.x = cos_yaw * world_x - sin_yaw * world_z;
  result.z = sin_yaw * world_x + cos_yaw * world_z;
  // What std::hypot gives for two floats, without a library call per soldier.
  result.distance =
      static_cast<float>(std::sqrt(static_cast<double>(result.x) * result.x +
                                   static_cast<double>(result.z) * result.z));
  return result;
}

[[nodiscard]] inline auto
world_vector_to_local(const Engine::Core::TransformComponent& actor,
                      float world_x,
                      float world_z) -> std::pair<float, float> {
  auto const basis = yaw_basis(actor.rotation.y);
  float const sin_yaw = basis.sin_yaw;
  float const cos_yaw = basis.cos_yaw;
  return {cos_yaw * world_x - sin_yaw * world_z, sin_yaw * world_x + cos_yaw * world_z};
}

[[nodiscard]] inline auto world_to_local(const Engine::Core::TransformComponent& actor,
                                         float world_x,
                                         float world_z) -> std::pair<float, float> {
  return world_vector_to_local(
      actor, world_x - actor.position.x, world_z - actor.position.z);
}

} // namespace Game::Systems::Combat
