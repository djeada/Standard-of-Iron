#pragma once

#include <cstdint>
#include <optional>

#include "../../core/component_combat.h"

namespace Engine::Core {
class World;
class UnitComponent;
} // namespace Engine::Core

namespace Game::Systems::Combat {

// The soldier-level melee exchange inside a formation fight.
//
// Damage is still settled per company (one authoritative strike per attack
// cooldown, carried by a single soldier). Everyone else in reach of an enemy
// fights a presentation exchange against the soldier they are paired with:
// each throws blows on their own irregular rhythm, and every blow lands on the
// paired opponent as a block, a flinch, a dodge or a stagger at the moment the
// weapon arrives. One schedule, written here in the simulation, drives both the
// swing and the reaction, so the two always meet.
//
// The schedule is a pure function of the formation seed, the soldier's slot and
// the company's combat clock: nothing is stored, a reload rebuilds it exactly.

struct StrikeTiming {
  float swing_seconds{0.80F};
  float beat_seconds{1.60F};
  float guard_beat_share{0.20F};
  float stagger_share{0.16F};
};

struct ScheduledStrike {
  float start_time{0.0F};
  float swing_seconds{0.0F};
  std::uint32_t sequence{0};
};

// Fraction of the swing at which the weapon arrives (the reaction starts).
inline constexpr float k_strike_impact_fraction = 0.50F;

[[nodiscard]] auto
strike_timing_for(const Engine::Core::UnitComponent& unit,
                  Engine::Core::CombatAttackFamily family) noexcept -> StrikeTiming;

// The blow scheduled in the beat that contains `combat_time`, if that beat has
// one (a guard beat has none).
[[nodiscard]] auto
strike_in_beat(std::uint32_t formation_seed,
               std::uint16_t slot,
               std::int64_t beat,
               const StrikeTiming& timing) noexcept -> std::optional<ScheduledStrike>;

[[nodiscard]] auto beat_at(std::uint32_t formation_seed,
                           std::uint16_t slot,
                           float combat_time,
                           const StrikeTiming& timing) noexcept -> std::int64_t;

// How a blow lands on the soldier it was aimed at.
[[nodiscard]] auto
strike_outcome(std::uint32_t formation_seed,
               std::uint16_t slot,
               std::uint32_t sequence,
               const StrikeTiming& timing,
               bool target_can_block) noexcept -> Engine::Core::HitReactionKind;

// Maps time through a swing (0..1) to the authored attack phase. The authored
// clip spends its first third winding up and the strike itself is short; here
// the wind-up is held and loaded, then the blade crosses strike and impact in a
// burst, and the recovery settles back to guard.
[[nodiscard]] auto strike_phase_at(float swing_fraction) noexcept -> float;

// Writes every engaged soldier's blow (strike_phase) and the blows arriving on
// them (incoming_*), after all formations have published their soldiers.
void exchange_soldier_blows(Engine::Core::World& world);

} // namespace Game::Systems::Combat
