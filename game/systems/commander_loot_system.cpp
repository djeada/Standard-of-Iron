#include "commander_loot_system.h"

#include <QCoreApplication>
#include <QJsonArray>

#include <algorithm>
#include <cmath>
#include <limits>
#include <ranges>
#include <utility>

#include "../audio/cue_ids.h"
#include "../core/commander_flight.h"
#include "../core/component.h"
#include "../core/event_manager.h"
#include "../core/world.h"
#include "commander_equipment.h"
#include "navigation/nav_grid.h"
#include "owner_registry.h"
#include "render_effects_frame.h"

namespace Game::Systems {

namespace {

using Engine::Core::CommanderEquipmentComponent;
using Game::Units::CommanderWeaponCatalog;
using Game::Units::WeaponDefinition;
using Game::Units::WeaponTier;

constexpr std::string_view k_issue_prefix = "issue/";
constexpr int k_ground_search_cells = 8;
// Two weapons from one body land a pace apart rather than in one heap.
constexpr float k_drop_spread = 0.7F;

[[nodiscard]] auto fnv1a(std::string_view text) -> std::uint64_t {
  std::uint64_t hash = 0xCBF29CE484222325ULL;
  for (const char c : text) {
    hash ^= static_cast<std::uint8_t>(c);
    hash *= 0x100000001B3ULL;
  }
  return hash;
}

[[nodiscard]] auto
position_of(const Engine::Core::TransformComponent& transform) -> QVector3D {
  return {transform.position.x, transform.position.y, transform.position.z};
}

// Where he stands to stoop for a weapon: the street, a roof or a wall walk.
[[nodiscard]] auto
feet_of(const Engine::Core::World& world,
        Engine::Core::EntityID id,
        const Engine::Core::TransformComponent& transform) -> QVector3D {
  return {transform.position.x,
          Game::Commander::feet_height(
              world.try_get<Engine::Core::CommanderComponent>(id), transform),
          transform.position.z};
}

// A weapon on the storey above or below is out of reach however near it lies.
constexpr float k_storey_reach = 2.0F;

[[nodiscard]] auto reach_squared(const QVector3D& feet,
                                 const QVector3D& weapon) -> float {
  if (std::abs(feet.y() - weapon.y()) > k_storey_reach) {
    return std::numeric_limits<float>::infinity();
  }
  float const dx = feet.x() - weapon.x();
  float const dz = feet.z() - weapon.z();
  return (dx * dx) + (dz * dz);
}

// Where a weapon comes to rest: the nearest ground a commander can stand on.
// Nothing within reach means the spot is sealed off, and the caller decides
// what happens to the weapon instead.
[[nodiscard]] auto resting_place(const QVector3D& wanted,
                                 const std::optional<QVector3D>& approach_from)
    -> std::optional<QVector3D> {
  if (NavGrid::get_pathfinder() == nullptr) {
    return wanted;
  }
  auto const cell = NavGrid::world_to_grid(wanted.x(), wanted.z());
  if (NavGrid::is_grid_walkable(cell)) {
    return NavGrid::snap_to_walkable_ground(wanted, 0);
  }
  auto const nearest =
      approach_from.has_value()
          ? NavGrid::find_nearest_walkable_grid_facing(
                cell, *approach_from, k_ground_search_cells)
          : NavGrid::find_nearest_walkable_grid(cell, k_ground_search_cells);
  if (!nearest.has_value()) {
    return std::nullopt;
  }
  return NavGrid::snap_to_walkable_ground(NavGrid::grid_to_world(*nearest), 0);
}

[[nodiscard]] auto living_commander_of(Engine::Core::World& world,
                                       int owner_id) -> Engine::Core::Entity* {
  Engine::Core::Entity* found = nullptr;
  for (auto [entity, commander, unit] :
       world.entity_view<const Engine::Core::CommanderComponent,
                         const Engine::Core::UnitComponent>()) {
    (void)commander;
    if (unit.owner_id == owner_id && unit.health > 0 &&
        (found == nullptr || entity.get_id() < found->get_id())) {
      found = &entity;
    }
  }
  return found;
}

void announce(int owner_id, const QString& text, const char* cue) {
  auto& events = Engine::Core::EventManager::instance();
  events.publish(Engine::Core::MissionAnnouncementEvent::for_owner(owner_id, text));
  events.publish(Engine::Core::AudioCueEvent::for_owner(owner_id, cue));
}

[[nodiscard]] auto drop_to_json(const CommanderLootSystem::Drop& drop) -> QJsonObject {
  return {{"id", static_cast<qint64>(drop.id)},
          {"item", QString::fromStdString(drop.item)},
          {"key", QString::fromStdString(drop.key)},
          {"x", static_cast<double>(drop.position.x())},
          {"y", static_cast<double>(drop.position.y())},
          {"z", static_cast<double>(drop.position.z())},
          {"age", static_cast<double>(drop.age)},
          {"reserved_owner", drop.reserved_owner},
          {"reserved_remaining", static_cast<double>(drop.reserved_remaining)},
          {"barred_commander", QString::number(drop.barred_commander)},
          {"refused_owner", drop.refused_owner}};
}

} // namespace

CommanderLootSystem::CommanderLootSystem(Services services)
    : m_services(std::move(services)) {
}

CommanderLootSystem::~CommanderLootSystem() = default;

void CommanderLootSystem::set_origin(std::string origin) {
  m_origin = origin.empty() ? std::string("match") : std::move(origin);
}

void CommanderLootSystem::reset() {
  m_packs.clear();
  m_drops.clear();
  m_minted.clear();
  m_discarded.clear();
  m_next_drop_id = 1;
  m_pickups.clear();
}

auto CommanderLootSystem::bag(int owner_id) const -> const std::vector<CarriedWeapon>& {
  static const std::vector<CarriedWeapon> k_empty;
  auto const found = m_packs.find(owner_id);
  return found != m_packs.end() ? found->second.weapons : k_empty;
}

auto CommanderLootSystem::bag_is_full(int owner_id) const -> bool {
  return static_cast<int>(bag(owner_id).size()) >=
         CommanderWeaponCatalog::instance().bag_capacity();
}

auto CommanderLootSystem::latest_serial(int owner_id) const -> std::uint32_t {
  auto const found = m_packs.find(owner_id);
  return found != m_packs.end() ? found->second.next_serial - 1U : 0U;
}

void CommanderLootSystem::add_to_pack(int owner_id, std::string item, std::string key) {
  m_discarded.erase(key);
  auto& pack = m_packs[owner_id];
  pack.weapons.push_back(
      {.item = std::move(item), .key = std::move(key), .serial = pack.next_serial++});
}

auto CommanderLootSystem::mint_key(std::string base) -> std::string {
  std::string key = base;
  for (int copy = 2; m_minted.contains(key); ++copy) {
    key = base + "#" + std::to_string(copy);
  }
  m_minted.insert(key);
  return key;
}

auto CommanderLootSystem::spawn_drop(std::string item,
                                     std::string key,
                                     const QVector3D& position) -> Drop& {
  Drop drop;
  drop.id = m_next_drop_id++;
  drop.item = std::move(item);
  drop.key = std::move(key);
  drop.position = position;
  m_drops.push_back(std::move(drop));
  return m_drops.back();
}

auto CommanderLootSystem::holds_key(const Engine::Core::World& world,
                                    std::string_view key) const -> bool {
  if (key.empty()) {
    return false;
  }
  for (const auto& [owner, pack] : m_packs) {
    (void)owner;
    for (const auto& weapon : pack.weapons) {
      if (weapon.key == key) {
        return true;
      }
    }
  }
  for (const auto& drop : m_drops) {
    if (drop.key == key) {
      return true;
    }
  }
  for (auto [id, equipment] : world.view<const CommanderEquipmentComponent>()) {
    (void)id;
    if ((equipment.melee.filled() && equipment.melee.key == key) ||
        (equipment.ranged.filled() && equipment.ranged.key == key)) {
      return true;
    }
  }
  return false;
}

auto CommanderLootSystem::grant(Engine::Core::World& world,
                                int owner_id,
                                std::string_view item,
                                std::string_view key,
                                bool over_capacity) -> bool {
  if (owner_id <= 0 || key.empty() ||
      CommanderWeaponCatalog::instance().find(item) == nullptr ||
      holds_key(world, key) || (!over_capacity && bag_is_full(owner_id))) {
    return false;
  }
  m_minted.insert(std::string(key));
  add_to_pack(owner_id, std::string(item), std::string(key));
  return true;
}

auto CommanderLootSystem::lay(std::string_view item,
                              std::string_view key,
                              const QVector3D& place) -> bool {
  if (CommanderWeaponCatalog::instance().find(item) == nullptr || !claim(key)) {
    return false;
  }
  (void)spawn_drop(std::string(item), std::string(key), place);
  return true;
}

auto CommanderLootSystem::lies_on_the_ground(std::string_view key) const -> bool {
  return std::ranges::any_of(m_drops,
                             [key](const Drop& drop) { return drop.key == key; });
}

auto CommanderLootSystem::equip(Engine::Core::World& world,
                                Engine::Core::Entity& commander,
                                std::string_view key) -> EquipOutcome {
  auto const id = commander.get_id();
  auto const* unit = world.try_get<Engine::Core::UnitComponent>(id);
  if (unit == nullptr || unit->health <= 0 ||
      !world.has<Engine::Core::CommanderComponent>(id)) {
    return EquipOutcome::NoCommander;
  }
  auto const pack = m_packs.find(unit->owner_id);
  if (pack == m_packs.end()) {
    return EquipOutcome::NotCarried;
  }
  auto& weapons = pack->second.weapons;
  auto const carried =
      std::find_if(weapons.begin(), weapons.end(), [key](const CarriedWeapon& weapon) {
        return weapon.key == key;
      });
  if (carried == weapons.end()) {
    return EquipOutcome::NotCarried;
  }
  auto const* definition = CommanderWeaponCatalog::instance().find(carried->item);
  if (definition == nullptr ||
      !CommanderEquipment::can_wield(unit->spawn_type, *definition)) {
    return EquipOutcome::WrongBody;
  }
  auto const swap = CommanderEquipment::equip(commander, *definition, carried->key);
  if (!swap.equipped) {
    return EquipOutcome::WrongBody;
  }
  // What he held takes the place in the pack of what he drew from it, so the
  // pack keeps its order and never grows on a swap.
  if (swap.previous_item.empty()) {
    weapons.erase(carried);
  } else {
    carried->item = swap.previous_item;
    carried->key = swap.previous_key;
    // The weapon just put down is no find: it never shows as new.
    carried->serial = 0U;
  }
  Engine::Core::EventManager::instance().publish(Engine::Core::AudioCueEvent::for_owner(
      unit->owner_id, Game::Audio::Cue::k_ui_confirm));
  return EquipOutcome::Equipped;
}

auto CommanderLootSystem::discard(Engine::Core::World& world,
                                  Engine::Core::Entity& commander,
                                  std::string_view key) -> bool {
  auto const* unit = world.try_get<Engine::Core::UnitComponent>(commander.get_id());
  auto const* transform =
      world.try_get<Engine::Core::TransformComponent>(commander.get_id());
  if (unit == nullptr || transform == nullptr || unit->health <= 0) {
    return false;
  }
  auto const pack = m_packs.find(unit->owner_id);
  if (pack == m_packs.end()) {
    return false;
  }
  auto& weapons = pack->second.weapons;
  auto const carried =
      std::find_if(weapons.begin(), weapons.end(), [key](const CarriedWeapon& weapon) {
        return weapon.key == key;
      });
  if (carried == weapons.end()) {
    return false;
  }
  auto const here = position_of(*transform);
  auto& drop =
      spawn_drop(carried->item, carried->key, resting_place(here, {}).value_or(here));
  // He is standing on it. Without this he would pick it straight back up.
  drop.barred_commander = commander.get_id();
  m_discarded.insert(carried->key);
  weapons.erase(carried);
  return true;
}

auto CommanderLootSystem::shrine_loot(std::string_view zone_id) const
    -> const WeaponDefinition* {
  std::string const key = m_origin + "/shrine/" + std::string(zone_id);
  std::uint64_t const seed =
      (m_services.match_seed ? m_services.match_seed() : 0ULL) ^ fnv1a(key);
  return CommanderWeaponCatalog::instance().roll_loot(Game::Units::k_shrine_loot_table,
                                                      seed);
}

auto CommanderLootSystem::award_shrine_loot(Engine::Core::World& world,
                                            std::string_view zone_id,
                                            const QVector3D& shrine_position,
                                            int beneficiary_owner)
    -> const WeaponDefinition* {
  std::string key = m_origin + "/shrine/" + std::string(zone_id);
  if (m_minted.contains(key)) {
    return nullptr;
  }
  auto const* weapon = shrine_loot(zone_id);
  if (weapon == nullptr) {
    return nullptr;
  }
  m_minted.insert(key);

  auto* collector =
      beneficiary_owner > 0 ? living_commander_of(world, beneficiary_owner) : nullptr;
  auto const* collector_transform =
      collector != nullptr
          ? world.try_get<Engine::Core::TransformComponent>(collector->get_id())
          : nullptr;
  auto const place =
      resting_place(shrine_position,
                    collector_transform != nullptr
                        ? std::optional<QVector3D>(position_of(*collector_transform))
                        : std::nullopt);
  QString const name = CommanderEquipment::display_name(*weapon);
  if (!place.has_value() && beneficiary_owner > 0) {
    // Nowhere a commander could walk to: the weapon goes straight to the side
    // that earned it rather than lie where nobody can reach it.
    add_to_pack(beneficiary_owner, weapon->id, std::move(key));
    announce(beneficiary_owner,
             QCoreApplication::translate("CommanderLootSystem",
                                         "From the broken shrine: %1. It is in your "
                                         "commander's pack.")
                 .arg(name),
             Game::Audio::Cue::k_ui_notification);
    return weapon;
  }
  auto& drop = spawn_drop(weapon->id, std::move(key), place.value_or(shrine_position));
  drop.reserved_owner = std::max(0, beneficiary_owner);
  drop.reserved_remaining =
      beneficiary_owner > 0 ? k_loot_shrine_reserve_seconds : 0.0F;
  if (beneficiary_owner > 0) {
    announce(beneficiary_owner,
             QCoreApplication::translate(
                 "CommanderLootSystem",
                 "The broken shrine gives up a weapon: %1. Send your commander to "
                 "take it.")
                 .arg(name),
             Game::Audio::Cue::k_ui_notification);
  }
  return weapon;
}

namespace {

// Use exactly the same choice for the prompt and the logged take action.
// A named request must never silently pick up a different weapon.
template <typename Drops>
auto select_drop(Drops& drops,
                 const QVector3D& position,
                 float radius,
                 int owner,
                 std::string_view key = {}) {
  const float reach = CommanderWeaponCatalog::instance().pickup_radius();
  auto nearest = drops.end();
  auto available = drops.end();
  float best = radius * radius;
  float best_available = std::min(best, reach * reach);
  for (auto drop = drops.begin(); drop != drops.end(); ++drop) {
    if (!key.empty() && drop->key != key) {
      continue;
    }
    const float distance = reach_squared(position, drop->position);
    if (distance <= best) {
      best = distance;
      nearest = drop;
    }
    if (owner > 0 && distance <= best_available && !drop->reserved_for_other(owner)) {
      best_available = distance;
      available = drop;
    }
  }
  return available != drops.end() ? available : nearest;
}

} // namespace

auto CommanderLootSystem::nearest_drop(const QVector3D& position,
                                       float radius,
                                       int owner_id) const -> const Drop* {
  const auto found = select_drop(m_drops, position, radius, owner_id);
  return found == m_drops.end() ? nullptr : &*found;
}

void CommanderLootSystem::drop_fallen(Engine::Core::World& world) {
  for (auto [entity, equipment, unit, transform] :
       world.entity_view<CommanderEquipmentComponent,
                         const Engine::Core::UnitComponent,
                         const Engine::Core::TransformComponent>()) {
    if (unit.health > 0 || equipment.dropped) {
      continue;
    }
    equipment.dropped = true;
    auto const* commander =
        world.try_get<Engine::Core::CommanderComponent>(entity.get_id());
    std::string const who =
        m_origin + "/commander/" + std::to_string(unit.owner_id) + "/" +
        (commander != nullptr ? commander->commander_id : std::string("unknown"));
    auto const body = position_of(transform);
    int placed = 0;
    for (auto* slot : {&equipment.melee, &equipment.ranged}) {
      if (!slot->filled()) {
        continue;
      }
      // A weapon already won somewhere keeps its key; the commander's own
      // issue takes one that names him and this match.
      bool const issue =
          slot->key.empty() || std::string_view(slot->key).starts_with(k_issue_prefix);
      std::string key =
          issue ? mint_key(who + (slot == &equipment.melee ? "/melee" : "/ranged"))
                : slot->key;
      QVector3D const wanted =
          body + QVector3D(static_cast<float>(placed) * k_drop_spread, 0.0F, 0.0F);
      spawn_drop(slot->item, std::move(key), resting_place(wanted, {}).value_or(body));
      ++placed;
      // The weapon is on the ground now. The look stays, so the body does not
      // sprout a different one.
      slot->item.clear();
      slot->key.clear();
      slot->effect = {};
    }
  }
}

void CommanderLootSystem::equip_if_better(Engine::Core::World& world,
                                          Engine::Core::Entity& commander,
                                          const CarriedWeapon& weapon) {
  auto const* unit = world.try_get<Engine::Core::UnitComponent>(commander.get_id());
  auto const& catalog = CommanderWeaponCatalog::instance();
  auto const* found = catalog.find(weapon.item);
  // Anyone may wield anything, but a commander left to the AI keeps the style
  // he was trained in.
  if (unit == nullptr || found == nullptr ||
      !CommanderEquipment::is_trained_with(unit->spawn_type, found->family)) {
    return;
  }
  auto const* equipment =
      world.try_get<CommanderEquipmentComponent>(commander.get_id());
  auto const* held = equipment != nullptr
                         ? catalog.find(Game::Units::weapon_slot_of(found->family) ==
                                                Game::Units::WeaponSlot::Ranged
                                            ? equipment->ranged.item
                                            : equipment->melee.item)
                         : nullptr;
  auto const worth = [](const WeaponDefinition& definition) {
    return (static_cast<int>(definition.tier) * 2) + (definition.enchanted() ? 1 : 0);
  };
  if (held == nullptr || worth(*found) > worth(*held)) {
    (void)equip(world, commander, weapon.key);
  }
}

void CommanderLootSystem::collect(Engine::Core::World& world, float delta_time) {
  if (m_drops.empty()) {
    return;
  }
  float const radius = CommanderWeaponCatalog::instance().pickup_radius();
  float const radius_squared = radius * radius;

  struct Commander {
    Engine::Core::Entity* entity;
    QVector3D position;
    int owner;
    bool controlled;
  };
  std::vector<Commander> commanders;
  for (auto [entity, commander, unit, transform] :
       world.entity_view<const Engine::Core::CommanderComponent,
                         const Engine::Core::UnitComponent,
                         const Engine::Core::TransformComponent>()) {
    // Even in direct control we must track whether the commander has
    // actually walked away from a weapon he just put down.
    if (unit.health > 0) {
      commanders.push_back({&entity,
                            feet_of(world, entity.get_id(), transform),
                            unit.owner_id,
                            commander.fpv_controlled});
    }
  }
  std::sort(commanders.begin(), commanders.end(), [](const auto& a, const auto& b) {
    return a.entity->get_id() < b.entity->get_id();
  });

  for (auto drop = m_drops.begin(); drop != m_drops.end();) {
    drop->age += delta_time;
    drop->reserved_remaining = std::max(0.0F, drop->reserved_remaining - delta_time);

    const Commander* taker = nullptr;
    float best = radius_squared;
    bool barred_still_near = false;
    bool refused_still_near = false;
    for (const auto& candidate : commanders) {
      float const distance = reach_squared(candidate.position, drop->position);
      if (distance > radius_squared) {
        continue;
      }
      if (candidate.entity->get_id() == drop->barred_commander) {
        barred_still_near = true;
        continue;
      }
      if (candidate.controlled || drop->reserved_for_other(candidate.owner)) {
        continue;
      }
      if (m_services.owners.is_ai(candidate.owner) &&
          candidate.owner != drop->reserved_owner &&
          drop->age < k_loot_ai_patience_seconds) {
        continue;
      }
      if (bag_is_full(candidate.owner)) {
        refused_still_near =
            refused_still_near || drop->refused_owner == candidate.owner;
        if (drop->refused_owner != candidate.owner) {
          drop->refused_owner = candidate.owner;
          refused_still_near = true;
          announce(
              candidate.owner,
              QCoreApplication::translate(
                  "CommanderLootSystem",
                  "Your commander's pack is full. Drop a weapon to take this one."),
              Game::Audio::Cue::k_ui_error);
        }
        continue;
      }
      if (distance <= best) {
        best = distance;
        taker = &candidate;
      }
    }
    if (!barred_still_near) {
      drop->barred_commander = 0;
    }
    if (!refused_still_near) {
      drop->refused_owner = 0;
    }
    if (taker == nullptr) {
      ++drop;
      continue;
    }

    drop = hand_over(world, drop, *taker->entity, taker->owner);
  }
}

auto CommanderLootSystem::hand_over(Engine::Core::World& world,
                                    std::vector<Drop>::iterator drop,
                                    Engine::Core::Entity& taker,
                                    int owner) -> std::vector<Drop>::iterator {
  add_to_pack(owner, drop->item, drop->key);
  CarriedWeapon const taken = m_packs[owner].weapons.back();
  auto const* weapon = CommanderWeaponCatalog::instance().find(taken.item);
  m_pickups.push_back(
      {.position = drop->position,
       .tint = weapon != nullptr && weapon->enchanted()
                   ? QVector3D(weapon->tint[0], weapon->tint[1], weapon->tint[2])
                   : QVector3D(1.0F, 0.86F, 0.52F),
       .age = 0.0F,
       .taker = taker.get_id(),
       .seed = drop->id,
       .visual = weapon != nullptr ? weapon->visual : std::string()});
  auto next = m_drops.erase(drop);
  if (weapon != nullptr) {
    announce(owner,
             QCoreApplication::translate("CommanderLootSystem", "Weapon taken: %1")
                 .arg(CommanderEquipment::display_name(*weapon)),
             Game::Audio::Cue::k_loot_weapon_taken);
  }
  if (m_services.owners.is_ai(owner)) {
    equip_if_better(world, taker, taken);
  }
  return next;
}

auto CommanderLootSystem::take(Engine::Core::World& world,
                               Engine::Core::Entity& commander,
                               std::string_view key) -> TakeOutcome {
  const auto id = commander.get_id();
  auto const* unit = world.try_get<Engine::Core::UnitComponent>(id);
  auto const* transform = world.try_get<Engine::Core::TransformComponent>(id);
  if (unit == nullptr || transform == nullptr || unit->health <= 0 ||
      !world.has<Engine::Core::CommanderComponent>(id)) {
    return TakeOutcome::NoCommander;
  }
  float const radius = CommanderWeaponCatalog::instance().pickup_radius();
  QVector3D const here = feet_of(world, id, *transform);
  const auto chosen = select_drop(m_drops, here, radius, unit->owner_id, key);
  if (chosen == m_drops.end()) {
    announce(unit->owner_id,
             QCoreApplication::translate("CommanderLootSystem",
                                         "There is no weapon within reach."),
             Game::Audio::Cue::k_ui_error);
    return TakeOutcome::NothingInReach;
  }
  if (chosen->reserved_for_other(unit->owner_id)) {
    announce(unit->owner_id,
             QCoreApplication::translate(
                 "CommanderLootSystem",
                 "This weapon is kept for the side that broke the shrine."),
             Game::Audio::Cue::k_ui_error);
    return TakeOutcome::Kept;
  }
  if (bag_is_full(unit->owner_id)) {
    announce(unit->owner_id,
             QCoreApplication::translate(
                 "CommanderLootSystem",
                 "Your commander's pack is full. Drop a weapon to take this one."),
             Game::Audio::Cue::k_ui_error);
    return TakeOutcome::PackFull;
  }
  (void)hand_over(world, chosen, commander, unit->owner_id);
  return TakeOutcome::Taken;
}

void CommanderLootSystem::update(Engine::Core::World* world, float delta_time) {
  if (world == nullptr) {
    return;
  }
  drop_fallen(*world);
  age_pickups(std::max(0.0F, delta_time));
  collect(*world, std::max(0.0F, delta_time));
  publish_render_views(*world);
}

void CommanderLootSystem::age_pickups(float delta_time) {
  for (auto& pickup : m_pickups) {
    pickup.age += delta_time;
  }
  std::erase_if(m_pickups, [](const Pickup& pickup) {
    return pickup.age >= k_loot_pickup_flash_seconds;
  });
}

void CommanderLootSystem::publish_render_views(Engine::Core::World& world) const {
  auto& frame = world.render_effects_frame();
  frame.weapon_pickups.clear();
  for (const auto& pickup : m_pickups) {
    QVector3D at = pickup.position;
    if (auto const* transform =
            world.try_get<Engine::Core::TransformComponent>(pickup.taker)) {
      at = position_of(*transform);
    }
    frame.weapon_pickups.push_back(
        {.position = at,
         .from = pickup.position,
         .tint = pickup.tint,
         .progress = pickup.age / k_loot_pickup_flash_seconds,
         .seed = pickup.seed,
         .visual = pickup.visual});
  }
  frame.weapon_drops.clear();
  frame.weapon_drops.reserve(m_drops.size());
  auto const& catalog = CommanderWeaponCatalog::instance();
  for (const auto& drop : m_drops) {
    auto const* weapon = catalog.find(drop.item);
    if (weapon == nullptr) {
      continue;
    }
    frame.weapon_drops.push_back(
        {.position = drop.position,
         .tint = QVector3D(weapon->tint[0], weapon->tint[1], weapon->tint[2]),
         .age = drop.age,
         .family = static_cast<std::uint8_t>(weapon->family),
         .tier = static_cast<std::uint8_t>(weapon->tier),
         .enchanted = weapon->enchanted(),
         .seed = drop.id,
         .visual = weapon->visual});
  }
}

auto CommanderLootSystem::serialize_state() const -> QJsonObject {
  QJsonArray packs;
  for (const auto& [owner, pack] : m_packs) {
    QJsonArray weapons;
    for (const auto& weapon : pack.weapons) {
      weapons.append(QJsonObject{{"item", QString::fromStdString(weapon.item)},
                                 {"key", QString::fromStdString(weapon.key)},
                                 {"serial", static_cast<qint64>(weapon.serial)}});
    }
    packs.append(QJsonObject{{"owner", owner},
                             {"next_serial", static_cast<qint64>(pack.next_serial)},
                             {"weapons", weapons}});
  }
  QJsonArray drops;
  for (const auto& drop : m_drops) {
    drops.append(drop_to_json(drop));
  }
  QJsonArray minted;
  for (const auto& key : m_minted) {
    minted.append(QString::fromStdString(key));
  }
  QJsonArray discarded;
  for (const auto& key : m_discarded) {
    discarded.append(QString::fromStdString(key));
  }
  return {{"origin", QString::fromStdString(m_origin)},
          {"discarded", discarded},
          {"packs", packs},
          {"drops", drops},
          {"minted", minted},
          {"next_drop_id", static_cast<qint64>(m_next_drop_id)}};
}

void CommanderLootSystem::restore_state(Engine::Core::World* world,
                                        const QJsonObject& state) {
  reset();
  // A save from before commanders carried named weapons has no such block: the
  // packs start empty and every commander is handed his own weapons again.
  if (auto const origin = state.value("origin").toString(); !origin.isEmpty()) {
    m_origin = origin.toStdString();
  }
  auto const& catalog = CommanderWeaponCatalog::instance();
  for (const auto value : state.value("packs").toArray()) {
    auto const row = value.toObject();
    int const owner = row.value("owner").toInt();
    if (owner <= 0) {
      continue;
    }
    auto& pack = m_packs[owner];
    for (const auto entry : row.value("weapons").toArray()) {
      auto const weapon = entry.toObject();
      CarriedWeapon carried{
          .item = weapon.value("item").toString().toStdString(),
          .key = weapon.value("key").toString().toStdString(),
          .serial = static_cast<std::uint32_t>(weapon.value("serial").toInteger())};
      // A weapon a newer catalogue no longer lists is left behind rather than
      // carried as something nobody can draw.
      if (catalog.find(carried.item) != nullptr && !carried.key.empty()) {
        pack.next_serial = std::max(pack.next_serial, carried.serial + 1U);
        pack.weapons.push_back(std::move(carried));
      }
    }
    pack.next_serial =
        std::max(pack.next_serial,
                 static_cast<std::uint32_t>(row.value("next_serial").toInteger(1)));
  }
  for (const auto value : state.value("drops").toArray()) {
    auto const row = value.toObject();
    Drop drop;
    drop.id = static_cast<std::uint32_t>(row.value("id").toInteger());
    drop.item = row.value("item").toString().toStdString();
    drop.key = row.value("key").toString().toStdString();
    drop.position = QVector3D(static_cast<float>(row.value("x").toDouble()),
                              static_cast<float>(row.value("y").toDouble()),
                              static_cast<float>(row.value("z").toDouble()));
    drop.age = static_cast<float>(row.value("age").toDouble());
    drop.reserved_owner = row.value("reserved_owner").toInt();
    drop.reserved_remaining =
        static_cast<float>(row.value("reserved_remaining").toDouble());
    drop.barred_commander = row.value("barred_commander").toString().toULongLong();
    drop.refused_owner = row.value("refused_owner").toInt();
    if (catalog.find(drop.item) != nullptr && !drop.key.empty()) {
      m_next_drop_id = std::max(m_next_drop_id, drop.id + 1U);
      m_drops.push_back(std::move(drop));
    }
  }
  for (const auto value : state.value("minted").toArray()) {
    m_minted.insert(value.toString().toStdString());
  }
  for (const auto value : state.value("discarded").toArray()) {
    m_discarded.insert(value.toString().toStdString());
  }
  m_next_drop_id =
      std::max(m_next_drop_id,
               static_cast<std::uint32_t>(state.value("next_drop_id").toInteger(1)));

  // The numbers on a commander were saved with him, but the catalogue is the
  // authority: a rebalanced weapon takes its new numbers on load.
  if (world != nullptr) {
    for (auto [id, equipment, commander, unit] :
         world->view<CommanderEquipmentComponent,
                     const Engine::Core::CommanderComponent,
                     const Engine::Core::UnitComponent>()) {
      (void)id;
      // A slot emptied by death keeps its look, so the body does not change
      // weapons on load.
      bool const emptied_melee = !equipment.melee.filled();
      bool const emptied_ranged = !equipment.ranged.filled();
      auto const melee_look = equipment.melee.visual;
      auto const ranged_look = equipment.ranged.visual;
      CommanderEquipment::refresh(equipment, commander.commander_id, unit.spawn_type);
      if (emptied_melee) {
        equipment.melee.visual = melee_look;
      }
      if (emptied_ranged) {
        equipment.ranged.visual = ranged_look;
      }
    }
    publish_render_views(*world);
  }
}

} // namespace Game::Systems
