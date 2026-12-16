#include "army_formation_cohesion.h"

#include <algorithm>
#include <cmath>

#include "../core/component_core.h"
#include "../core/world.h"
#include "../util/planar_math.h"
#include "army_formation_tuning.h"

namespace Game::Formation::Cohesion {

using namespace Tuning;

namespace {

// Either the whole army is in its places or it is still getting there.
auto phase_of(const ArmyFormation& formation,
              bool all_in_place,
              bool aligned) -> FormationPhase {
  if (formation.is_marching()) {
    return all_in_place ? FormationPhase::Traversing : FormationPhase::Reforming;
  }
  if (all_in_place && aligned) {
    return FormationPhase::Formed;
  }
  return formation.cohesion <= k_disrupted_cohesion ? FormationPhase::Disrupted
                                                    : FormationPhase::Reforming;
}

} // namespace

void measure(Engine::Core::World& world, ArmyFormation& formation) {
  float const reach = formation.spacing * k_in_slot_radius_scale;
  int expected = 0;
  int in_place = 0;
  bool aligned = true;
  for (const auto& slot : formation.slot_list) {
    const auto* troop = world.try_get<Engine::Core::TransformComponent>(slot.occupant);
    if (troop == nullptr || !slot.is_placeable()) {
      continue;
    }
    ++expected;
    in_place += static_cast<int>(
        std::hypot(troop->position.x - slot.world_position.x(),
                   troop->position.z - slot.world_position.z()) <= reach);
    aligned = aligned && std::abs(Game::Systems::signed_yaw_delta(troop->rotation.y,
                                                                  slot.facing)) <=
                             k_facing_aligned_degrees;
  }
  formation.cohesion =
      static_cast<float>(in_place) / static_cast<float>(std::max(1, expected));
  formation.phase = phase_of(formation, expected > 0 && in_place == expected, aligned);
}

auto damage_taken_multiplier(const ArmyFormation& formation) -> float {
  switch (formation.phase) {
  case FormationPhase::Formed:
    return k_formed_damage_floor;
  case FormationPhase::Disrupted:
    return k_disrupted_damage_penalty;
  default:
    return 1.0F;
  }
}

} // namespace Game::Formation::Cohesion
