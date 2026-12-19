#include "campaign_armoury.h"

#include <QDebug>
#include <QJsonObject>

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

#include "game/core/component.h"
#include "game/core/world.h"
#include "game/map/mission_context.h"
#include "game/map/mission_definition.h"
#include "game/systems/commander_equipment.h"
#include "game/systems/commander_loot_system.h"
#include "game/systems/persistence/save_load_service.h"
#include "game/units/commander_weapon_catalog.h"

namespace App::Mission::CampaignArmoury {

namespace {

using Engine::Core::CommanderEquipmentComponent;
using Game::Systems::CampaignTraining;
using Game::Systems::CommanderLootSystem;
using Game::Units::CommanderWeaponCatalog;

constexpr std::string_view k_issue_prefix = "issue/";
// Room left in the pack at the start of a mission for what it will give up.
constexpr int k_free_slots_at_start = 4;

[[nodiscard]] auto is_issue(std::string_view key) -> bool {
  return key.empty() || key.starts_with(k_issue_prefix);
}

[[nodiscard]] auto entry(const std::string& key,
                         const std::string& item,
                         const char* slot) -> QJsonObject {
  return {{"key", QString::fromStdString(key)},
          {"item", QString::fromStdString(item)},
          {"slot", QLatin1String(slot)}};
}

// The local side's commander, the lowest id if it somehow has several, so the
// answer is the same on every run.
template <typename WorldType>
[[nodiscard]] auto local_commander(WorldType& world,
                                   int owner_id) -> Engine::Core::EntityID {
  Engine::Core::EntityID found = 0;
  for (auto [id, commander, unit] :
       world.template view<const Engine::Core::CommanderComponent,
                           const Engine::Core::UnitComponent>()) {
    (void)commander;
    if (unit.owner_id == owner_id && unit.health > 0 && (found == 0 || id < found)) {
      found = id;
    }
  }
  return found;
}

auto training_of(const Engine::Core::World& world,
                 Engine::Core::EntityID id) -> CampaignTraining {
  const auto* commander = world.try_get<Engine::Core::CommanderComponent>(id);
  if (commander == nullptr) {
    return {};
  }
  return {.experience = commander->progression.experience(),
          .learned_mask = commander->progression.learned_mask()};
}

} // namespace

void restore_training(Engine::Core::World& world,
                      int local_owner_id,
                      const Game::Mission::MissionContext& context,
                      const Game::Systems::SaveLoadService* saves,
                      const QJsonObject* replay_launch) {
  if (local_owner_id <= 0 || !context.is_campaign() || context.campaign_id.isEmpty()) {
    return;
  }
  auto* commander = world.try_get<Engine::Core::CommanderComponent>(
      local_commander(world, local_owner_id));
  if (commander == nullptr) {
    return;
  }
  if (replay_launch != nullptr) {
    const auto recorded = replay_launch->value("training").toObject();
    commander->progression.restore(recorded.value("experience").toInt(),
                                   recorded.value("learned_skills").toInt());
  } else if (saves != nullptr) {
    QString error;
    const auto saved = saves->load_campaign_training(context.campaign_id, &error);
    if (!saved) {
      qWarning() << "Campaign training could not be read:" << error;
      return;
    }
    commander->progression.restore(saved->experience, saved->learned_mask);
  }
}

auto describe_training(Engine::Core::World& world, int local_owner_id) -> QJsonObject {
  const auto training = training_of(world, local_commander(world, local_owner_id));
  return {{"experience", training.experience},
          {"learned_skills", training.learned_mask}};
}

auto origin_for(const Game::Mission::MissionContext& context) -> QString {
  if (context.has_mission() && !context.mission_id.isEmpty()) {
    return context.mission_id;
  }
  return QStringLiteral("skirmish");
}

auto load(const Game::Mission::MissionContext& context,
          const Game::Mission::MissionDefinition* mission,
          const Game::Systems::SaveLoadService* saves) -> QJsonArray {
  QJsonArray carried;
  if (!context.is_campaign() || context.campaign_id.isEmpty() || saves == nullptr ||
      (mission != nullptr && !mission->carries_armoury)) {
    return carried;
  }
  QString error;
  for (const auto& weapon : saves->load_campaign_armoury(context.campaign_id, &error)) {
    carried.append(QJsonObject{
        {"key", weapon.key}, {"item", weapon.item}, {"slot", weapon.equipped_slot}});
  }
  if (!error.isEmpty()) {
    qWarning() << "Campaign armoury could not be read:" << error;
  }
  return carried;
}

void bring(Engine::Core::World& world,
           int local_owner_id,
           const QString& origin,
           const QJsonArray& carried) {
  auto* loot = world.get_system<CommanderLootSystem>();
  if (loot == nullptr) {
    return;
  }
  loot->set_origin(origin.toStdString());
  if (carried.isEmpty() || local_owner_id <= 0) {
    return;
  }

  struct Weapon {
    std::string key;
    std::string item;
    std::string slot;
  };
  std::vector<Weapon> held;
  std::vector<Weapon> packed;
  const auto& catalog = CommanderWeaponCatalog::instance();
  for (const auto value : carried) {
    const auto row = value.toObject();
    Weapon weapon{.key = row.value("key").toString().toStdString(),
                  .item = row.value("item").toString().toStdString(),
                  .slot = row.value("slot").toString().toStdString()};
    // A weapon this build's catalogue does not list stays banked and is simply
    // not brought along.
    if (is_issue(weapon.key) || catalog.find(weapon.item) == nullptr) {
      continue;
    }
    (weapon.slot.empty() ? packed : held).push_back(std::move(weapon));
  }
  // The newest finds first: when the armoury has outgrown the pack, the oldest
  // spares are the ones left behind.
  std::reverse(packed.begin(), packed.end());

  const int room = std::max(1, catalog.bag_capacity() - k_free_slots_at_start);
  const auto commander_id = local_commander(world, local_owner_id);
  auto* commander = commander_id != 0 ? world.get_entity(commander_id) : nullptr;
  if (commander != nullptr) {
    (void)Game::Systems::CommanderEquipment::ensure_loadout(*commander);
  }
  for (const auto& weapon : held) {
    if (!loot->grant(world, local_owner_id, weapon.item, weapon.key, true)) {
      continue;
    }
    if (commander != nullptr) {
      // Any commander body takes any weapon; one that stays in the pack is one
      // that could not be put in a hand.
      (void)loot->equip(world, *commander, weapon.key);
    }
  }
  for (const auto& weapon : packed) {
    if (static_cast<int>(loot->bag(local_owner_id).size()) >= room) {
      break;
    }
    (void)loot->grant(world, local_owner_id, weapon.item, weapon.key);
  }
}

auto describe(Engine::Core::World& world, int local_owner_id) -> QJsonArray {
  QJsonArray carried;
  const auto* loot = world.get_system<CommanderLootSystem>();
  if (loot == nullptr || local_owner_id <= 0) {
    return carried;
  }
  // Oldest first, as `bring` expects of the pack.
  std::vector<CommanderLootSystem::CarriedWeapon> pack = loot->bag(local_owner_id);
  std::reverse(pack.begin(), pack.end());
  for (const auto& weapon : pack) {
    if (!is_issue(weapon.key)) {
      carried.append(entry(weapon.key, weapon.item, ""));
    }
  }
  const auto commander_id = local_commander(world, local_owner_id);
  if (const auto* equipment =
          world.try_get<CommanderEquipmentComponent>(commander_id)) {
    if (equipment->melee.filled() && !is_issue(equipment->melee.key)) {
      carried.append(entry(equipment->melee.key, equipment->melee.item, "melee"));
    }
    if (equipment->ranged.filled() && !is_issue(equipment->ranged.key)) {
      carried.append(entry(equipment->ranged.key, equipment->ranged.item, "ranged"));
    }
  }
  return carried;
}

auto bank(Engine::Core::World& world,
          int local_owner_id,
          const Game::Mission::MissionContext& context,
          Game::Systems::SaveLoadService* saves) -> bool {
  const auto* loot = world.get_system<CommanderLootSystem>();
  if (!context.is_campaign() || context.campaign_id.isEmpty() || saves == nullptr ||
      loot == nullptr || local_owner_id <= 0) {
    return false;
  }
  const auto& catalog = CommanderWeaponCatalog::instance();
  const auto commander_id = local_commander(world, local_owner_id);
  const auto* unit = world.try_get<Engine::Core::UnitComponent>(commander_id);
  const auto* equipment = world.try_get<CommanderEquipmentComponent>(commander_id);

  std::vector<Game::Systems::CampaignWeapon> won;
  std::vector<Game::Systems::CampaignWeapon> held;
  const auto record = [&](const std::string& key,
                          const std::string& item,
                          const char* slot,
                          bool slot_is_known) {
    if (is_issue(key)) {
      return;
    }
    Game::Systems::CampaignWeapon weapon{.key = QString::fromStdString(key),
                                         .item = QString::fromStdString(item),
                                         .mission_id = context.mission_id,
                                         .equipped_slot = QLatin1String(slot)};
    won.push_back(weapon);
    if (slot_is_known) {
      held.push_back(std::move(weapon));
    }
  };
  if (equipment != nullptr) {
    if (equipment->melee.filled()) {
      record(equipment->melee.key, equipment->melee.item, "melee", true);
    }
    if (equipment->ranged.filled()) {
      record(equipment->ranged.key, equipment->ranged.item, "ranged", true);
    }
  }
  for (const auto& weapon : loot->bag(local_owner_id)) {
    // A spare this commander could have drawn and did not is a spare by
    // choice.
    const auto* definition = catalog.find(weapon.item);
    const bool could_draw =
        unit != nullptr && definition != nullptr &&
        Game::Systems::CommanderEquipment::can_wield(unit->spawn_type, *definition);
    record(weapon.key, weapon.item, "", could_draw);
  }
  QStringList dropped;
  for (const auto& key : loot->discarded_keys()) {
    dropped.append(QString::fromStdString(key));
  }
  const auto training = training_of(world, commander_id);
  if (won.empty() && dropped.empty() && training.experience == 0) {
    return true;
  }
  QString error;
  if (!saves->bank_campaign_weapons(
          context.campaign_id, won, held, &error, dropped, training)) {
    qWarning() << "Campaign armoury could not be saved:" << error;
    return false;
  }
  return true;
}

} // namespace App::Mission::CampaignArmoury
