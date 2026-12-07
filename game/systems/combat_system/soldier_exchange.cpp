#include "soldier_exchange.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>

#include "../../core/component_combat.h"
#include "../../core/component_commander.h"
#include "../../core/component_core.h"
#include "../../core/component_gameplay.h"
#include "../../core/component_presentation.h"
#include "../../core/world.h"
#include "../../units/combat_role.h"
#include "../../units/spawn_type.h"
#include "combat_random.h"

namespace Game::Systems::Combat {

namespace {

using Engine::Core::FormationSoldierCombatRole;
using Engine::Core::FormationSoldierPresentation;
using Engine::Core::HitReactionKind;

constexpr float k_tempo_spread = 0.24F;
constexpr float k_block_share = 0.34F;
constexpr float k_evade_share = 0.12F;
constexpr float k_attacker_recoil_seconds = 0.28F;

enum Salt : std::uint32_t {
  Tempo = 0x51A7U,
  Desync = 0xD35CU,
  GuardBeat = 0x6A2DU,
  Offset = 0x0FF5U,
  Outcome = 0x0C0EU,
};

struct DefenseProfile {
  float block_share{k_block_share};
  float evade_share{k_evade_share};
  float stagger_scale{1.0F};
};

auto defense_profile_for(const Engine::Core::World& world,
                         Engine::Core::EntityID id,
                         const Engine::Core::UnitComponent& unit) noexcept
    -> DefenseProfile {
  using Game::Units::SpawnType;
  if (world.has<Engine::Core::StaggerComponent>(id)) {
    return {.block_share = 0.0F, .evade_share = 0.0F, .stagger_scale = 1.35F};
  }
  if (Game::Units::combat_role(unit.spawn_type) ==
      Game::Units::CombatRole::Noncombatant) {
    return {.block_share = 0.0F, .evade_share = 0.22F, .stagger_scale = 1.45F};
  }

  DefenseProfile profile{};
  switch (unit.spawn_type) {
  case SpawnType::Swordsman:
  case SpawnType::MountedSwordsman:
  case SpawnType::RomanVeteranConsul:
  case SpawnType::CarthageSwordCommander:
  case SpawnType::SkeletonSwordsman:
    profile = {.block_share = 0.46F, .evade_share = 0.08F, .stagger_scale = 0.78F};
    break;
  case SpawnType::Spearman:
  case SpawnType::HorseSpearman:
  case SpawnType::RomanLegionOrganizer:
  case SpawnType::CarthageSpearCommander:
    profile = {.block_share = 0.34F, .evade_share = 0.13F, .stagger_scale = 0.90F};
    break;
  case SpawnType::Velites:
  case SpawnType::RomanFieldCommander:
  case SpawnType::CarthageBowCommander:
    profile = {.block_share = 0.24F, .evade_share = 0.22F, .stagger_scale = 1.05F};
    break;
  case SpawnType::Slinger:
  case SpawnType::Archer:
  case SpawnType::HorseArcher:
  case SpawnType::SkeletonArcher:
    profile = {.block_share = 0.06F, .evade_share = 0.28F, .stagger_scale = 1.30F};
    break;
  default:
    break;
  }

  if (auto const* hold = world.try_get<Engine::Core::HoldModeComponent>(id);
      hold != nullptr && hold->active) {
    profile.block_share = std::min(0.68F, profile.block_share + 0.18F);
    profile.evade_share *= 0.5F;
    profile.stagger_scale *= 0.70F;
  }
  if (auto const* guard = world.try_get<Engine::Core::GuardModeComponent>(id);
      guard != nullptr && guard->active && !guard->has_guard_target) {
    profile.block_share = std::min(0.68F, profile.block_share + 0.12F);
  }
  return profile;
}

auto soldier_seed(std::uint32_t formation_seed,
                  std::uint16_t slot) noexcept -> std::uint32_t {
  return mix_hash32(formation_seed ^ (static_cast<std::uint32_t>(slot) * 0x9E3779B9U));
}

auto roll(std::uint32_t seed,
          std::uint32_t salt,
          std::int64_t beat = 0) noexcept -> float {
  return hash_to_unit_open(seed ^ (salt * 0x85EBCA6BU) ^
                           (static_cast<std::uint32_t>(beat) * 0xC2B2AE35U));
}

auto resolve_exchange_outcome(std::uint32_t seed,
                              std::uint32_t salt,
                              std::uint32_t sequence,
                              const StrikeTiming& attacker_timing,
                              const DefenseProfile& target_defense,
                              FormationSoldierCombatRole target_role) noexcept
    -> HitReactionKind {
  float const r = roll(seed, salt, sequence);
  float block = target_defense.block_share;
  if (target_role == FormationSoldierCombatRole::Guard && block > 0.0F) {
    block = std::min(0.72F, block + 0.16F);
  }
  if (r < block) {
    return HitReactionKind::Block;
  }
  if (r < block + target_defense.evade_share) {
    return HitReactionKind::Evade;
  }
  float const stagger = std::clamp(
      attacker_timing.stagger_share * target_defense.stagger_scale, 0.04F, 0.55F);
  if (r >= 1.0F - stagger) {
    return HitReactionKind::Stagger;
  }
  return HitReactionKind::Flinch;
}

struct SoldierTempo {
  float swing;
  float beat;
  float desync;
};

auto tempo_of(std::uint32_t seed, const StrikeTiming& timing) noexcept -> SoldierTempo {
  float const tempo = 1.0F + (roll(seed, Tempo) - 0.5F) * k_tempo_spread;
  float const beat = timing.beat_seconds * tempo;
  return {timing.swing_seconds * tempo, beat, roll(seed, Desync) * beat};
}

auto smoothstep(float t) noexcept -> float {
  t = std::clamp(t, 0.0F, 1.0F);
  return t * t * (3.0F - 2.0F * t);
}

auto fights_in_the_exchange(const FormationSoldierPresentation& soldier) noexcept
    -> bool {
  if (!soldier.alive || soldier.opponent_id == 0U || soldier.damage_carrier) {
    return false;
  }
  switch (soldier.combat_role) {
  case FormationSoldierCombatRole::LeadStrike:
  case FormationSoldierCombatRole::SupportStrike:
  case FormationSoldierCombatRole::Guard:
  case FormationSoldierCombatRole::StepIn:
  case FormationSoldierCombatRole::StepOut:
    return true;
  case FormationSoldierCombatRole::Ready:
  case FormationSoldierCombatRole::None:
    return false;
  }
  return false;
}

struct Fighter {
  Engine::Core::EntityID id{0};
  Engine::Core::FormationPresentationComponent* presentation{nullptr};
  StrikeTiming timing;
  DefenseProfile defense;
};

auto find_soldier(Engine::Core::FormationPresentationComponent& presentation,
                  std::uint16_t slot) -> FormationSoldierPresentation* {
  auto found = std::find_if(presentation.soldiers.begin(),
                            presentation.soldiers.end(),
                            [slot](const FormationSoldierPresentation& soldier) {
                              return soldier.slot_index == slot && soldier.alive;
                            });
  return found != presentation.soldiers.end() ? &*found : nullptr;
}

auto current_strike(const Fighter& fighter, const FormationSoldierPresentation& soldier)
    -> std::optional<ScheduledStrike> {
  float const now = fighter.presentation->combat_motion_time;
  auto const seed = fighter.presentation->formation_seed;
  auto const strike =
      strike_in_beat(seed,
                     soldier.slot_index,
                     beat_at(seed, soldier.slot_index, now, fighter.timing),
                     fighter.timing);
  if (!strike.has_value() || now < strike->start_time ||
      now >= strike->start_time + strike->swing_seconds) {
    return std::nullopt;
  }
  return strike;
}

void land(FormationSoldierPresentation& on,
          HitReactionKind kind,
          float progress,
          float from_x,
          float from_z) {
  if (on.incoming_progress >= 0.0F && on.incoming_progress <= progress) {
    return;
  }
  float const dx = on.world_x - from_x;
  float const dz = on.world_z - from_z;
  float const length = std::hypot(dx, dz);
  on.incoming_kind = kind;
  on.incoming_progress = progress;
  on.incoming_dir_x = length > 1.0e-4F ? dx / length : 0.0F;
  on.incoming_dir_z = length > 1.0e-4F ? dz / length : 0.0F;
}

} // namespace

auto strike_timing_for(const Engine::Core::UnitComponent& unit,
                       Engine::Core::CombatAttackFamily family) noexcept
    -> StrikeTiming {
  StrikeTiming timing;
  if (Game::Units::combat_role(unit.spawn_type) ==
      Game::Units::CombatRole::Noncombatant) {
    timing.swing_seconds = 0.90F;
    timing.beat_seconds = 2.20F;
    timing.guard_beat_share = 0.40F;
    timing.stagger_share = 0.05F;
    return timing;
  }
  if (Game::Units::is_cavalry(unit.spawn_type)) {
    timing.swing_seconds = 0.86F;
    timing.beat_seconds = 1.75F;
    timing.guard_beat_share = 0.15F;
    timing.stagger_share = 0.32F;
    return timing;
  }
  switch (family) {
  case Engine::Core::CombatAttackFamily::Spear:
    // A thrust reaches further and lands harder, and the man behind it keeps
    // his distance between thrusts.
    timing.swing_seconds = 0.78F;
    timing.beat_seconds = 1.55F;
    timing.guard_beat_share = 0.24F;
    timing.stagger_share = 0.22F;
    break;
  case Engine::Core::CombatAttackFamily::Sword:
  case Engine::Core::CombatAttackFamily::Bow:
  case Engine::Core::CombatAttackFamily::None:
    timing.swing_seconds = 0.70F;
    timing.beat_seconds = 1.40F;
    timing.guard_beat_share = 0.18F;
    timing.stagger_share = 0.14F;
    break;
  }
  return timing;
}

auto beat_at(std::uint32_t formation_seed,
             std::uint16_t slot,
             float combat_time,
             const StrikeTiming& timing) noexcept -> std::int64_t {
  auto const tempo = tempo_of(soldier_seed(formation_seed, slot), timing);
  return static_cast<std::int64_t>(
      std::floor((std::max(0.0F, combat_time) + tempo.desync) / tempo.beat));
}

auto strike_in_beat(std::uint32_t formation_seed,
                    std::uint16_t slot,
                    std::int64_t beat,
                    const StrikeTiming& timing) noexcept
    -> std::optional<ScheduledStrike> {
  if (beat < 0) {
    return std::nullopt;
  }
  auto const seed = soldier_seed(formation_seed, slot);
  if (roll(seed, GuardBeat, beat) < timing.guard_beat_share) {
    return std::nullopt;
  }
  auto const tempo = tempo_of(seed, timing);
  float const slack = std::max(0.0F, tempo.beat - tempo.swing);
  float const beat_start = (static_cast<float>(beat) * tempo.beat) - tempo.desync;
  return ScheduledStrike{.start_time = beat_start + roll(seed, Offset, beat) * slack,
                         .swing_seconds = tempo.swing,
                         .sequence = static_cast<std::uint32_t>(beat)};
}

auto strike_outcome(std::uint32_t formation_seed,
                    std::uint16_t slot,
                    std::uint32_t sequence,
                    const StrikeTiming& timing,
                    bool target_can_block) noexcept -> HitReactionKind {
  float const r = roll(soldier_seed(formation_seed, slot), Outcome, sequence);
  float const block = target_can_block ? k_block_share : 0.0F;
  if (r < block) {
    return HitReactionKind::Block;
  }
  if (r < block + k_evade_share) {
    return HitReactionKind::Evade;
  }
  if (r >= 1.0F - timing.stagger_share) {
    return HitReactionKind::Stagger;
  }
  return HitReactionKind::Flinch;
}

auto strike_phase_at(float swing_fraction) noexcept -> float {
  constexpr float k_wind_up_end = 0.42F;
  constexpr float k_impact_end = 0.56F;
  constexpr float k_cocked_phase = 0.34F;
  constexpr float k_impact_phase = 0.60F;
  float const u = std::clamp(swing_fraction, 0.0F, 1.0F);
  if (u < k_wind_up_end) {
    return k_cocked_phase * smoothstep(u / k_wind_up_end);
  }
  if (u < k_impact_end) {
    float const t = (u - k_wind_up_end) / (k_impact_end - k_wind_up_end);
    return k_cocked_phase +
           (k_impact_phase - k_cocked_phase) * (1.0F - (1.0F - t) * (1.0F - t));
  }
  float const t = (u - k_impact_end) / (1.0F - k_impact_end);
  return std::min(0.995F, k_impact_phase + (0.995F - k_impact_phase) * smoothstep(t));
}

void exchange_soldier_blows(Engine::Core::World& world) {
  thread_local std::vector<Fighter> fighters;
  thread_local std::unordered_map<Engine::Core::EntityID, std::size_t> by_id;
  fighters.clear();
  by_id.clear();

  for (auto [id, presentation] :
       world.view<Engine::Core::FormationPresentationComponent>()) {
    for (auto& soldier : presentation.soldiers) {
      soldier.strike_phase = -1.0F;
      soldier.incoming_progress = -1.0F;
    }
    auto const* unit = world.try_get<Engine::Core::UnitComponent>(id);
    if (unit == nullptr || unit->health <= 0) {
      continue;
    }
    auto const* attack = world.try_get<Engine::Core::AttackComponent>(id);
    auto const family = Engine::Core::equipped_attack_family(
        world.try_get<Engine::Core::CommanderEquipmentComponent>(id),
        unit->spawn_type,
        attack != nullptr ? attack->current_mode
                          : Engine::Core::AttackComponent::CombatMode::Melee);
    by_id[id] = fighters.size();
    fighters.push_back({.id = id,
                        .presentation = &presentation,
                        .timing = strike_timing_for(*unit, family),
                        .defense = defense_profile_for(world, id, *unit)});
  }

  for (auto const& fighter : fighters) {
    if (!fighter.presentation->melee_ordered) {
      continue;
    }
    for (auto& soldier : fighter.presentation->soldiers) {
      if (!fights_in_the_exchange(soldier)) {
        continue;
      }
      if (auto const strike = current_strike(fighter, soldier)) {
        float const now = fighter.presentation->combat_motion_time;
        soldier.strike_phase =
            strike_phase_at((now - strike->start_time) / strike->swing_seconds);
      }
    }
  }

  for (auto const& fighter : fighters) {
    if (!fighter.presentation->melee_ordered) {
      continue;
    }
    float const now = fighter.presentation->combat_motion_time;
    auto const seed = fighter.presentation->formation_seed;
    for (auto& soldier : fighter.presentation->soldiers) {
      if (!fights_in_the_exchange(soldier)) {
        continue;
      }
      auto const opponent = by_id.find(soldier.opponent_id);
      if (opponent == by_id.end()) {
        continue;
      }
      auto const& target_fighter = fighters[opponent->second];
      auto* target = find_soldier(*target_fighter.presentation, soldier.target_slot);
      if (target == nullptr) {
        continue;
      }
      std::int64_t const beat = beat_at(seed, soldier.slot_index, now, fighter.timing);
      for (std::int64_t const b : {beat, beat - 1}) {
        auto const strike = strike_in_beat(seed, soldier.slot_index, b, fighter.timing);
        if (!strike.has_value()) {
          continue;
        }
        float const impact =
            strike->start_time + strike->swing_seconds * k_strike_impact_fraction;
        if (now < impact) {
          continue;
        }
        auto const attacker_seed = soldier_seed(seed, soldier.slot_index);
        auto const kind = resolve_exchange_outcome(attacker_seed,
                                                   Outcome,
                                                   strike->sequence,
                                                   fighter.timing,
                                                   target_fighter.defense,
                                                   target->combat_role);
        float const since = now - impact;

        // A man struck after he began his own blow loses that blow. The two
        // companies keep separate combat clocks, so compare elapsed times.
        if (kind != HitReactionKind::Block && kind != HitReactionKind::Evade &&
            target->strike_phase >= 0.0F &&
            target_fighter.presentation->melee_ordered) {
          if (auto const own = current_strike(target_fighter, *target)) {
            float const swinging_for =
                target_fighter.presentation->combat_motion_time - own->start_time;
            if (since <= swinging_for) {
              target->strike_phase = -1.0F;
              target_fighter.presentation->rest_key = 0U;
            }
          }
        }

        float const duration = Engine::Core::hit_reaction_duration(kind);
        if (since < duration) {
          land(*target, kind, since / duration, soldier.world_x, soldier.world_z);
          target_fighter.presentation->rest_key = 0U;
        }
        if (kind == HitReactionKind::Block && since < k_attacker_recoil_seconds) {
          land(soldier,
               HitReactionKind::Recoil,
               since / k_attacker_recoil_seconds,
               target->world_x,
               target->world_z);
        }
      }
    }
  }
}

} // namespace Game::Systems::Combat
