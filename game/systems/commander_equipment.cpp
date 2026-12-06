#include "commander_equipment.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "../core/component.h"
#include "../core/world.h"
#include "troop_profile_service.h"
#include "util/asset_text.h"

namespace Game::Systems::CommanderEquipment {

namespace {

using Engine::Core::AttackComponent;
using Engine::Core::CombatAttackFamily;
using Engine::Core::CommanderEquipmentComponent;
using Game::Units::CommanderWeaponCatalog;
using Game::Units::WeaponFamily;

constexpr float k_min_melee_range = 0.8F;
constexpr float k_min_ranged_range = 3.0F;
constexpr float k_min_cooldown = 0.2F;

void refresh_slot(CommanderEquipmentComponent::Slot& slot,
                  const std::string& signature_item) {
  const auto& catalog = CommanderWeaponCatalog::instance();
  const auto* weapon = catalog.find(slot.item);
  if (weapon == nullptr) {
    slot = {};
    return;
  }
  const auto* signature = catalog.find(signature_item);
  slot.visual = weapon->visual;
  slot.effect = relative_effect(weapon->stats,
                                signature != nullptr ? &signature->stats : nullptr);
}

[[nodiscard]] auto ratio(float value, float baseline) -> float {
  return baseline > 0.01F ? value / baseline : value;
}

auto scaled_damage(int base, float multiplier) -> int {
  return std::max(1,
                  static_cast<int>(std::lround(static_cast<float>(base) * multiplier)));
}

} // namespace

auto body_weapons(Game::Units::SpawnType spawn_type) -> std::optional<BodyWeapons> {
  const auto troop_type = Game::Units::spawn_typeToTroopType(spawn_type);
  if (!troop_type.has_value() || !Game::Units::is_commander_troop(*troop_type)) {
    return std::nullopt;
  }
  const auto melee = Engine::Core::resolve_combat_attack_family(
      spawn_type, AttackComponent::CombatMode::Melee);
  const auto ranged = Engine::Core::resolve_combat_attack_family(
      spawn_type, AttackComponent::CombatMode::Ranged);
  BodyWeapons body;
  body.melee =
      melee == CombatAttackFamily::Spear ? WeaponFamily::Spear : WeaponFamily::Sword;
  body.carries_bow = ranged == CombatAttackFamily::Bow;
  return body;
}

auto can_wield(Game::Units::SpawnType spawn_type,
               const Game::Units::WeaponDefinition& weapon) -> bool {
  const auto body = body_weapons(spawn_type);
  if (!body.has_value()) {
    return false;
  }
  return weapon.family == WeaponFamily::Bow ? body->carries_bow
                                            : weapon.family == body->melee;
}

auto display_name(const Game::Units::WeaponDefinition& weapon) -> QString {
  QString const plain =
      Game::Util::tr_asset(Game::Util::k_weapons_context, weapon.name);
  if (weapon.name_pattern.empty()) {
    return plain;
  }
  QString pattern =
      Game::Util::tr_asset(Game::Util::k_weapons_context, weapon.name_pattern);
  return pattern.replace(QStringLiteral("{weapon}"), plain);
}

auto signature_loadout(std::string_view commander_id, Game::Units::SpawnType spawn_type)
    -> Game::Units::CommanderLoadoutIds {
  const auto body = body_weapons(spawn_type);
  if (!body.has_value()) {
    return {};
  }
  return CommanderWeaponCatalog::instance().default_loadout(
      commander_id, body->melee, body->carries_bow);
}

auto relative_effect(const Game::Units::WeaponStats& weapon,
                     const Game::Units::WeaponStats* signature)
    -> Engine::Core::EquippedWeaponEffect {
  if (signature == nullptr) {
    return weapon;
  }
  Engine::Core::EquippedWeaponEffect effect = weapon;
  effect.damage = ratio(weapon.damage, signature->damage);
  effect.reach = weapon.reach - signature->reach;
  effect.range = weapon.range - signature->range;
  effect.speed = ratio(weapon.speed, signature->speed);
  effect.stamina = ratio(weapon.stamina, signature->stamina);
  effect.finisher = weapon.finisher - signature->finisher;
  effect.posture = ratio(weapon.posture, signature->posture);
  effect.steadiness = ratio(weapon.steadiness, signature->steadiness);
  return effect;
}

auto effect_for(std::string_view commander_id,
                Game::Units::SpawnType spawn_type,
                const Game::Units::WeaponDefinition& weapon)
    -> Engine::Core::EquippedWeaponEffect {
  const auto ids = signature_loadout(commander_id, spawn_type);
  const auto* signature = CommanderWeaponCatalog::instance().find(
      weapon.family == WeaponFamily::Bow ? ids.ranged : ids.melee);
  return relative_effect(weapon.stats,
                         signature != nullptr ? &signature->stats : nullptr);
}

void refresh(CommanderEquipmentComponent& equipment,
             std::string_view commander_id,
             Game::Units::SpawnType spawn_type) {
  const auto ids = signature_loadout(commander_id, spawn_type);
  refresh_slot(equipment.melee, ids.melee);
  refresh_slot(equipment.ranged, ids.ranged);
}

auto ensure_loadout(Engine::Core::Entity& commander) -> CommanderEquipmentComponent* {
  auto* registry = commander.registry();
  const auto id = commander.get_id();
  if (registry == nullptr) {
    return nullptr;
  }
  if (auto* existing = registry->try_get<CommanderEquipmentComponent>(id)) {
    return existing;
  }
  const auto* unit = registry->try_get<Engine::Core::UnitComponent>(id);
  const auto* data = registry->try_get<Engine::Core::CommanderComponent>(id);
  if (unit == nullptr || data == nullptr) {
    return nullptr;
  }
  if (!body_weapons(unit->spawn_type).has_value()) {
    return nullptr;
  }
  const auto ids = signature_loadout(data->commander_id, unit->spawn_type);
  auto* equipment = registry->emplace<CommanderEquipmentComponent>(id);
  if (equipment == nullptr) {
    return nullptr;
  }
  // The key names the weapon, not the man: every Hannibal starts with "his"
  // sword, and a campaign that has already banked it will not bank it again.
  equipment->melee.item = ids.melee;
  equipment->melee.key = ids.melee.empty() ? std::string{} : "issue/" + ids.melee;
  equipment->ranged.item = ids.ranged;
  equipment->ranged.key = ids.ranged.empty() ? std::string{} : "issue/" + ids.ranged;
  refresh(*equipment, data->commander_id, unit->spawn_type);
  return equipment;
}

auto equip(Engine::Core::Entity& commander,
           const Game::Units::WeaponDefinition& weapon,
           std::string_view key) -> Swap {
  Swap swap;
  auto* registry = commander.registry();
  const auto id = commander.get_id();
  const auto* unit = registry != nullptr
                         ? registry->try_get<Engine::Core::UnitComponent>(id)
                         : nullptr;
  const auto* data = registry != nullptr
                         ? registry->try_get<Engine::Core::CommanderComponent>(id)
                         : nullptr;
  if (unit == nullptr || data == nullptr || !can_wield(unit->spawn_type, weapon)) {
    return swap;
  }
  auto* equipment = ensure_loadout(commander);
  if (equipment == nullptr) {
    return swap;
  }
  auto& slot =
      Game::Units::weapon_slot_of(weapon.family) == Game::Units::WeaponSlot::Ranged
          ? equipment->ranged
          : equipment->melee;
  swap.previous_item = slot.item;
  swap.previous_key = slot.key;
  slot.item = weapon.id;
  slot.key = std::string(key);
  slot.visual = weapon.visual;
  slot.effect = effect_for(data->commander_id, unit->spawn_type, weapon);
  swap.equipped = true;
  // The swap takes hold at once, including when it puts the reach and pace
  // back to the body's own. The damage is rewritten from the profile every
  // tick, so only the range and cooldown are settled here.
  if (auto* attack = registry->try_get<AttackComponent>(id)) {
    const Engine::Core::EquippedWeaponEffect plain{};
    const auto numbers =
        attack_numbers(*unit,
                       equipment->melee.filled() ? &equipment->melee.effect : &plain,
                       equipment->ranged.filled() ? &equipment->ranged.effect : &plain);
    if (numbers.melee_damage > 0) {
      attack->melee_range = numbers.melee_range;
      attack->melee_cooldown = numbers.melee_cooldown;
      if (attack->can_ranged) {
        attack->range = numbers.ranged_range;
        attack->cooldown = numbers.ranged_cooldown;
      }
    }
  }
  return swap;
}

auto attack_numbers(const Engine::Core::UnitComponent& unit,
                    const Engine::Core::EquippedWeaponEffect* melee,
                    const Engine::Core::EquippedWeaponEffect* ranged) -> AttackNumbers {
  AttackNumbers numbers;
  const auto troop_type = Game::Units::spawn_typeToTroopType(unit.spawn_type);
  if (!troop_type.has_value()) {
    return numbers;
  }
  const auto& profile =
      TroopProfileService::instance().get_profile_ref(unit.nation_id, *troop_type);
  const Engine::Core::EquippedWeaponEffect plain{};
  const auto& hand = melee != nullptr ? *melee : plain;
  const auto& bow = ranged != nullptr ? *ranged : plain;
  numbers.melee_damage = scaled_damage(profile.combat.melee_damage, hand.damage);
  numbers.melee_range =
      std::max(k_min_melee_range, profile.combat.melee_range + hand.reach);
  numbers.melee_cooldown = std::max(
      k_min_cooldown, profile.combat.melee_cooldown / std::max(0.1F, hand.speed));
  numbers.ranged_damage = scaled_damage(profile.combat.ranged_damage, bow.damage);
  numbers.ranged_range =
      profile.combat.can_ranged
          ? std::max(k_min_ranged_range, profile.combat.ranged_range + bow.range)
          : profile.combat.ranged_range;
  numbers.ranged_cooldown = std::max(
      k_min_cooldown, profile.combat.ranged_cooldown / std::max(0.1F, bow.speed));
  return numbers;
}

void ensure_loadouts(Engine::Core::World& world) {
  std::vector<Engine::Core::Entity*> bare;
  for (auto [entity, commander, unit] :
       world.entity_view<const Engine::Core::CommanderComponent,
                         const Engine::Core::UnitComponent>()) {
    (void)commander;
    (void)unit;
    if (!world.has<CommanderEquipmentComponent>(entity.get_id())) {
      bare.push_back(&entity);
    }
  }
  for (auto* entity : bare) {
    (void)ensure_loadout(*entity);
  }
}

namespace {

// Only what the weapon moves is written. A commander on his signature weapon
// is left exactly as his spawn made him; a swap back to it settles the range
// and cooldown once, in equip().
void write_attack_numbers(const CommanderEquipmentComponent& equipment,
                          const Engine::Core::UnitComponent& unit,
                          AttackComponent& attack) {
  const Engine::Core::EquippedWeaponEffect plain{};
  const auto& hand = equipment.melee.filled() ? equipment.melee.effect : plain;
  const auto& bow = equipment.ranged.filled() ? equipment.ranged.effect : plain;
  const auto numbers = attack_numbers(unit, &hand, &bow);
  if (numbers.melee_damage <= 0) {
    return;
  }
  if (hand.damage != 1.0F) {
    attack.melee_damage = scaled_damage(attack.melee_damage, hand.damage);
  }
  if (hand.reach != 0.0F || hand.speed != 1.0F) {
    attack.melee_range = numbers.melee_range;
    attack.melee_cooldown = numbers.melee_cooldown;
  }
  if (!attack.can_ranged) {
    return;
  }
  if (bow.damage != 1.0F) {
    attack.damage = scaled_damage(attack.damage, bow.damage);
  }
  if (bow.range != 0.0F || bow.speed != 1.0F) {
    attack.range = numbers.ranged_range;
    attack.cooldown = numbers.ranged_cooldown;
  }
}

} // namespace

void apply_attack_stats(Engine::Core::World& world) {
  for (auto [id, equipment, unit, attack] :
       world.view<const CommanderEquipmentComponent,
                  const Engine::Core::UnitComponent,
                  AttackComponent>()) {
    (void)id;
    if (unit.health > 0) {
      write_attack_numbers(equipment, unit, attack);
    }
  }
}

} // namespace Game::Systems::CommanderEquipment
