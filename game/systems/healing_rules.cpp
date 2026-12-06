#include "healing_rules.h"

#include <algorithm>
#include <cstdint>

#include "../core/component.h"
#include "../core/death_sequence.h"
#include "../core/entity.h"
#include "../units/spawn_type.h"
#include "owner_registry.h"
#include "player_feedback.h"

namespace Game::Systems::HealingRules {
namespace {

constexpr float k_recipient_cooldown = 1.5F;
constexpr float k_healer_recovery = 8.0F;

auto is_healer(const Engine::Core::Entity& entity,
               const Engine::Core::UnitComponent& unit) -> bool {
  return unit.spawn_type == Game::Units::SpawnType::Healer ||
         entity.has_component<Engine::Core::HealerComponent>();
}

} // namespace

auto maximum_recoverable_health(const Engine::Core::Entity& target) -> int {
  const auto* unit = target.get_component<Engine::Core::UnitComponent>();
  if (unit == nullptr || unit->health <= 0) {
    return 0;
  }
  int const safe_max_health = std::max(1, unit->max_health);
  int recoverable = safe_max_health;
  auto const* roster =
      target.get_component<Engine::Core::FormationRosterPresentationComponent>();
  bool const valid_roster =
      roster != nullptr && roster->total_count > 0U &&
      roster->alive.size() == static_cast<std::size_t>(roster->total_count);
  if (valid_roster) {
    int const living_soldiers = static_cast<int>(
        std::count(roster->alive.begin(), roster->alive.end(), std::uint8_t{1U}));
    if (living_soldiers > 0 &&
        living_soldiers < static_cast<int>(roster->total_count)) {
      auto const scaled_health =
          (static_cast<std::int64_t>(safe_max_health) * living_soldiers) /
          static_cast<int>(roster->total_count);
      recoverable = std::max(1, static_cast<int>(scaled_health));
    }
  }

  return std::clamp(std::max(unit->health, recoverable), 1, safe_max_health);
}

auto healing_amount(const Engine::Core::Entity& healer,
                    const Engine::Core::Entity& target,
                    const OwnerRegistry& owners) -> int {
  using namespace Engine::Core;
  const auto* ability = healer.get_component<HealerComponent>();
  if (healer.get_id() == target.get_id() || ability == nullptr ||
      !is_live_entity(healer) || !is_live_entity(target)) {
    return 0;
  }
  const auto& source = *healer.get_component<UnitComponent>();
  const auto& recipient = *target.get_component<UnitComponent>();
  const bool heals_undead =
      ability->target_affinity == HealerComponent::TargetAffinity::UndeadAllies;
  if (!owners.are_allies(source.owner_id, recipient.owner_id) ||
      heals_undead != target.has_component<UndeadComponent>() ||
      Game::Units::is_mended_by_builders(recipient.spawn_type)) {
    return 0;
  }

  const bool recipient_is_healer = is_healer(target, recipient);
  const auto* recovery = target.get_component<HealingRecoveryComponent>();
  const float reset_after =
      recipient_is_healer ? k_healer_recovery : k_recipient_cooldown;
  if (recovery != nullptr && recovery->remaining > reset_after - k_recipient_cooldown) {
    return 0;
  }

  int amount = ability->healing_amount;
  if (recipient_is_healer) {
    // Both the cooldown and pulse count belong to the recipient, so switching
    // healers or adding teammates cannot refresh either.
    const int pulses = recovery != nullptr ? recovery->healer_pulses : 0;
    if (pulses >= 2) {
      return 0;
    }
    amount /= pulses == 0 ? 4 : 8;
  }
  const int room = maximum_recoverable_health(target) - recipient.health;
  return std::clamp(room, 0, std::max(0, amount));
}

auto heal(const Engine::Core::Entity& healer,
          Engine::Core::Entity& target,
          const OwnerRegistry& owners) -> bool {
  using namespace Engine::Core;
  const int amount = healing_amount(healer, target, owners);
  if (amount == 0) {
    return false;
  }

  auto& unit = *target.get_component<UnitComponent>();
  auto* recovery = get_or_add_component<HealingRecoveryComponent>(target);
  if (is_healer(target, unit)) {
    recovery->remaining = k_healer_recovery;
    ++recovery->healer_pulses;
  } else {
    recovery->remaining = k_recipient_cooldown;
  }
  restore_health(unit.owner_id, target.get_id(), unit, amount, unit.max_health);
  return true;
}

} // namespace Game::Systems::HealingRules
