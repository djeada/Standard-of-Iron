#pragma once

#include <algorithm>
#include <cstdint>

#include "../units/spawn_type.h"
#include "animation/death_pose_manifest.h"
#include "animation/siege_wreck_manifest.h"
#include "commander_ride.h"
#include "component_economy.h"
#include "component_gameplay.h"
#include "entity.h"

namespace Engine::Core {

inline constexpr float k_structure_collapse_duration = 2.2F;
inline constexpr float k_structure_rubble_hold_duration = 12.0F;
inline constexpr float k_structure_rubble_sink_duration = 3.5F;

struct DeathSequenceTiming {
  float state_duration{1.0F};
  float dead_hold_duration{Defaults::k_corpse_hold_duration};
  float sink_duration{Defaults::k_corpse_sink_duration};
  std::uint8_t sequence_variant{0U};
};

template <typename Sequence>
void apply_death_sequence_timing(Sequence& sequence,
                                 const DeathSequenceTiming& timing) noexcept {
  sequence.state = DeathSequenceState::Dying;
  sequence.state_time = 0.0F;
  sequence.state_duration = timing.state_duration;
  sequence.dead_hold_duration = timing.dead_hold_duration;
  sequence.sink_duration = timing.sink_duration;
  sequence.sequence_variant = timing.sequence_variant;
}

template <typename Sequence>
[[nodiscard]] auto advance_death_sequence(Sequence& sequence,
                                          float delta_time) noexcept -> bool {
  sequence.state_time += std::max(0.0F, delta_time);
  if (sequence.state == DeathSequenceState::Dying &&
      sequence.state_time >= sequence.state_duration) {
    sequence.state = DeathSequenceState::DeadHold;
    sequence.state_time = 0.0F;
  }
  if (sequence.state == DeathSequenceState::DeadHold &&
      sequence.state_time >= sequence.dead_hold_duration) {
    sequence.state = DeathSequenceState::Sinking;
    sequence.state_time = 0.0F;
  }
  return sequence.state == DeathSequenceState::Sinking &&
         sequence.state_time >= sequence.sink_duration;
}

template <typename Sequence>
void begin_death_sinking(Sequence& sequence) noexcept {
  if (sequence.state == DeathSequenceState::Sinking) {
    return;
  }
  sequence.state = DeathSequenceState::Sinking;
  sequence.state_time = 0.0F;
}

template <typename Sequence>
[[nodiscard]] auto death_sink_progress(const Sequence& sequence) noexcept -> float {
  if (sequence.state != DeathSequenceState::Sinking) {
    return 0.0F;
  }
  if (sequence.sink_duration <= 0.0F) {
    return 1.0F;
  }
  return std::clamp(sequence.state_time / sequence.sink_duration, 0.0F, 1.0F);
}

template <typename Sequence>
[[nodiscard]] auto
death_sequence_is_settled(const Sequence& sequence) noexcept -> bool {
  return sequence.state == DeathSequenceState::DeadHold;
}

template <typename Sequence>
[[nodiscard]] auto death_sequence_elapsed(const Sequence& sequence) noexcept -> float {
  switch (sequence.state) {
  case DeathSequenceState::Dying:
    return sequence.state_time;
  case DeathSequenceState::DeadHold:
    return sequence.state_duration + sequence.state_time;
  case DeathSequenceState::Sinking:
    return sequence.state_duration + sequence.dead_hold_duration + sequence.state_time;
  }
  return sequence.state_time;
}

[[nodiscard]] inline auto
resolve_death_profile(const UnitComponent* unit,
                      bool beast) noexcept -> DeathSequenceProfile {
  using Game::Units::SpawnType;
  if (beast) {
    return DeathSequenceProfile::Horse;
  }
  if (unit == nullptr) {
    return DeathSequenceProfile::Infantry;
  }
  if (Game::Units::is_building_spawn(unit->spawn_type)) {
    return DeathSequenceProfile::Structure;
  }
  if (unit->death_sequence_override != 0xFFU &&
      unit->death_sequence_override <=
          static_cast<std::uint8_t>(DeathSequenceProfile::Elephant)) {
    return static_cast<DeathSequenceProfile>(unit->death_sequence_override);
  }
  if (unit->spawn_type == SpawnType::IronDragon) {
    return DeathSequenceProfile::IronDragon;
  }
  if (unit->spawn_type == SpawnType::Elephant) {
    return DeathSequenceProfile::Elephant;
  }
  if (Game::Units::is_siege_engine_spawn(unit->spawn_type)) {
    return DeathSequenceProfile::SiegeEngine;
  }
  if (unit->spawn_type == SpawnType::MountedSwordsman ||
      unit->spawn_type == SpawnType::HorseArcher ||
      unit->spawn_type == SpawnType::HorseSpearman) {
    return DeathSequenceProfile::MountedRider;
  }
  if (Game::Units::is_wildlife_spawn(unit->spawn_type)) {
    return DeathSequenceProfile::Horse;
  }
  return DeathSequenceProfile::Infantry;
}

[[nodiscard]] inline auto
resolve_death_profile(const Entity& entity) noexcept -> DeathSequenceProfile {
  return resolve_death_profile(entity.get_component<UnitComponent>(),
                               entity.has_component<WildlifeComponent>() ||
                                   entity.has_component<SaddleHorseComponent>());
}

[[nodiscard]] inline auto
resolve_death_timing(DeathSequenceProfile profile,
                     std::uint8_t variant) noexcept -> DeathSequenceTiming {
  DeathSequenceTiming timing{};
  timing.sequence_variant = variant;
  switch (profile) {
  case DeathSequenceProfile::MountedRider:
    timing.state_duration = Animation::humanoid_death_collapse_duration(
        Animation::HumanoidDeathCollapse::MountedUnseat);
    break;
  case DeathSequenceProfile::Horse:
    timing.state_duration = 1.20F;
    timing.sink_duration = 1.8F;
    timing.sequence_variant = 0U;
    break;
  case DeathSequenceProfile::IronDragon:
    // The wing stall and fall take 0.90 s, then the neck and tail settle.
    timing.state_duration = 1.50F;
    timing.dead_hold_duration = 10.0F;
    timing.sink_duration = 2.4F;
    break;
  case DeathSequenceProfile::Elephant:
    timing.state_duration = 1.50F;
    timing.dead_hold_duration = 10.0F;
    timing.sink_duration = 2.4F;
    break;
  case DeathSequenceProfile::SiegeEngine:
    timing.state_duration = Animation::k_siege_wreck_collapse_seconds;
    timing.dead_hold_duration = Animation::k_siege_wreck_hold_seconds;
    timing.sink_duration = Animation::k_siege_wreck_sink_seconds;
    timing.sequence_variant = variant;
    break;
  case DeathSequenceProfile::Structure:
    timing.state_duration = k_structure_collapse_duration;
    timing.dead_hold_duration = k_structure_rubble_hold_duration;
    timing.sink_duration = k_structure_rubble_sink_duration;
    break;
  case DeathSequenceProfile::Infantry:
  default:
    timing.state_duration = Animation::humanoid_death_collapse_duration(
        Animation::humanoid_infantry_death_collapse(variant));
    break;
  }
  return timing;
}

[[nodiscard]] inline auto is_live_entity(const Entity& entity) noexcept -> bool {
  auto const* unit = entity.get_component<UnitComponent>();
  return unit != nullptr && unit->health > 0 &&
         !entity.has_component<PendingRemovalComponent>() &&
         !entity.has_component<DeathAnimationComponent>();
}

[[nodiscard]] inline auto
is_collapsing_structure(const Entity& entity) noexcept -> bool {
  auto const* death = entity.get_component<DeathAnimationComponent>();
  return death != nullptr && death->profile == DeathSequenceProfile::Structure;
}

inline auto begin_death_sequence(Entity& entity, std::uint8_t variant) noexcept
    -> DeathAnimationComponent* {
  auto* death = get_or_add_component<DeathAnimationComponent>(&entity);
  if (death == nullptr) {
    return nullptr;
  }
  if (auto* unit = entity.get_component<UnitComponent>()) {
    unit->health = 0;
  }
  auto const profile = resolve_death_profile(entity);
  death->profile = profile;
  apply_death_sequence_timing(*death, resolve_death_timing(profile, variant));
  return death;
}

} // namespace Engine::Core
