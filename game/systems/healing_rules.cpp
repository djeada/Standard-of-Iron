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

auto is_healer(const Engine::Core::Registry& registry,
               Engine::Core::EntityID id,
               const Engine::Core::UnitComponent& unit) -> bool {
  return unit.spawn_type == Game::Units::SpawnType::Healer ||
         registry.has<Engine::Core::HealerComponent>(id);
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
  const auto healer_id = healer.get_id();
  const auto target_id = target.get_id();
  if (healer_id == target_id || !is_live_entity(healer) || !is_live_entity(target)) {
    return 0;
  }
  const auto& source_registry = *healer.registry();
  const auto& target_registry = *target.registry();
  const auto* ability = source_registry.try_get<HealerComponent>(healer_id);
  if (ability == nullptr) {
    return 0;
  }
  const auto& source = *source_registry.try_get<UnitComponent>(healer_id);
  const auto& recipient = *target_registry.try_get<UnitComponent>(target_id);
  const bool heals_undead =
      ability->target_affinity == HealerComponent::TargetAffinity::UndeadAllies;
  if (!owners.are_allies(source.owner_id, recipient.owner_id) ||
      heals_undead != target_registry.has<UndeadComponent>(target_id) ||
      Game::Units::is_mended_by_builders(recipient.spawn_type)) {
    return 0;
  }

  const bool recipient_is_healer = is_healer(target_registry, target_id, recipient);
  const auto* recovery = target_registry.try_get<HealingRecoveryComponent>(target_id);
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

  auto& registry = *target.registry();
  const auto id = target.get_id();
  auto& unit = *registry.try_get<UnitComponent>(id);
  auto* recovery = registry.try_get<HealingRecoveryComponent>(id);
  if (recovery == nullptr) {
    recovery = registry.emplace<HealingRecoveryComponent>(id);
  }
  if (is_healer(registry, id, unit)) {
    recovery->remaining = k_healer_recovery;
    ++recovery->healer_pulses;
  } else {
    recovery->remaining = k_recipient_cooldown;
  }
  restore_health(unit.owner_id, id, unit, amount, unit.max_health);
  return true;
}

} // namespace Game::Systems::HealingRules
