#include "undead_shrine.h"

#include <QCoreApplication>
#include <QDebug>
#include <QStringList>

#include <algorithm>
#include <ranges>

#include "core/component_core.h"
#include "core/component_gameplay.h"
#include "core/death_sequence.h"
#include "core/entity.h"
#include "core/event_manager.h"
#include "core/ownership_constants.h"
#include "core/world.h"
#include "game/map/terrain_service.h"
#include "game/session/deterministic_rng.h"
#include "game/systems/commander_loot_system.h"
#include "game/systems/global_stats_registry.h"
#include "game/systems/nation_registry.h"
#include "game/systems/owner_registry.h"
#include "game/systems/player_feedback.h"
#include "game/systems/troop_profile_service.h"
#include "units/factory.h"
#include "units/unit.h"

namespace Game::Systems {

namespace {

auto anchor_owner(Engine::Core::World& world,
                  Engine::Core::EntityID anchor_entity_id) -> int {
  if (anchor_entity_id == 0) {
    return Engine::Core::k_owner_everyone;
  }
  const auto* unit = world.try_get<Engine::Core::UnitComponent>(anchor_entity_id);
  if (unit == nullptr || Game::Core::is_neutral_owner(unit->owner_id)) {
    return Engine::Core::k_owner_everyone;
  }
  return unit->owner_id;
}

void configure_sepulcher_shrine_production(Engine::Core::ProductionComponent& prod,
                                           const QVector3D& shrine_world) {
  prod.product_type = Game::Units::TroopType::SkeletonSwordsman;
  prod.max_units = 150;
  prod.in_progress = false;
  prod.time_remaining = 0.0F;
  prod.produced_count = 0;
  prod.manpower_available = 0;
  prod.manpower_ceiling = 0;
  prod.rally_x = shrine_world.x() + 4.0F;
  prod.rally_z = shrine_world.z() + 2.0F;
  prod.rally_set = true;
  prod.rally_default = true;
  prod.assembly_cached = false;
  prod.production_queue.clear();
  prod.repeat_active = false;
  prod.has_product_nation = false;
  const auto& profile = TroopProfileService::instance().get_profile_ref(
      Game::Systems::NationID::IronSepulcher, prod.product_type);
  prod.build_time = profile.production.build_time;
  prod.villager_cost = profile.production.cost;
}

} // namespace

auto is_sepulcher_shrine(const Engine::Core::UnitComponent& unit) -> bool {
  return unit.spawn_type == Game::Units::SpawnType::Barracks &&
         unit.nation_id == NationID::IronSepulcher;
}

auto roll_shrine_spoils(const ResourceAmounts& hoard,
                        std::uint64_t match_seed,
                        std::string_view shrine_key) -> ResourceAmounts {
  constexpr int k_step = 5;
  std::uint64_t seed = match_seed;
  for (const char c : shrine_key) {
    seed ^= static_cast<std::uint8_t>(c);
    seed = Game::Session::splitmix64(seed);
  }
  Game::Session::DeterministicRng rng(seed);

  ResourceAmounts spoils;
  for (ResourceType const type : k_all_resource_types) {
    int const amount = hoard.get(type);
    if (amount <= 0) {
      continue;
    }
    int const lowest = (((amount * 3) + 3) / 4 + k_step - 1) / k_step;
    int const highest = std::max(lowest, (amount * 5 / 4) / k_step);
    spoils.set(type, k_step * rng.next_int_in(lowest, highest));
  }
  return spoils;
}

auto grant_shrine_spoils(int owner_id,
                         Engine::Core::EntityID anchor,
                         const ResourceAmounts& spoils) -> QString {
  QStringList worded;
  for (ResourceType const type : k_all_resource_types) {
    int const amount = spoils.get(type);
    if (amount <= 0) {
      continue;
    }
    grant_resource(owner_id, anchor, type, amount);
    worded.append(QStringLiteral("%1 %2").arg(amount).arg(resource_display_name(type)));
  }
  return worded.join(QStringLiteral(", "));
}

void announce_shrine_purified(int audience_owner,
                              int paid_owner,
                              const QString& spoils,
                              bool destroyed) {
  QString const message =
      destroyed
          ? QCoreApplication::translate(
                "UndeadAwakeningSystem",
                "The shrine is destroyed and the ground around it is purified.")
          : QCoreApplication::translate("UndeadAwakeningSystem",
                                        "The shrine is purified. Its dead fall still "
                                        "and colour returns to the earth.");
  auto event =
      Engine::Core::MissionAnnouncementEvent::for_owner(audience_owner, message);
  event.headline = true;
  if (!spoils.isEmpty()) {
    event.personal_owner_id = paid_owner;
    event.personal_text =
        QCoreApplication::translate("UndeadAwakeningSystem", "%1 Spoils recovered: %2.")
            .arg(message, spoils);
  }
  Engine::Core::EventManager::instance().publish(event);
}

UndeadShrine::UndeadShrine(Game::Map::TerrainService& terrain,
                           OwnerRegistry& owners,
                           NationRegistry& nations,
                           GlobalStatsRegistry& stats,
                           std::function<std::uint64_t()> match_seed)
    : m_terrain(terrain)
    , m_owners(owners)
    , m_nations(nations)
    , m_stats(stats)
    , m_match_seed(std::move(match_seed)) {
}

void UndeadShrine::register_zone_owner(const UndeadRuntimeZone& zone) const {
  auto& owners = m_owners;
  if (owners.get_owner_type(zone.definition.owner_id) == OwnerType::Neutral) {

    owners.register_owner_with_id(
        zone.definition.owner_id,
        OwnerType::AI,
        QCoreApplication::translate("UndeadAwakeningSystem", "Iron Sepulcher %1")
            .arg(zone.definition.id)
            .toStdString());
  }
  owners.set_owner_team(zone.definition.owner_id,
                        zone.definition.team_id > 0 ? zone.definition.team_id
                                                    : zone.definition.owner_id);
  owners.set_owner_color(zone.definition.owner_id, 0.62F, 0.64F, 0.71F);

  auto& nations = m_nations;
  nations.set_player_nation(zone.definition.owner_id,
                            Game::Systems::NationID::IronSepulcher);
  m_stats.mark_game_start(zone.definition.owner_id);
}

void UndeadShrine::place(const Game::Map::MapDefinition& map_definition,
                         UndeadRuntimeZone& zone,
                         Game::Map::UndeadShrineExclusions& exclusions) const {
  auto& terrain_service = m_terrain;

  auto const placement = Game::Map::plan_undead_zone_shrine(
      terrain_service, map_definition, zone.definition, exclusions);

  zone.shrine_placed = placement.placed;
  zone.shrine_world = placement.world_position;

  if (!placement.placed) {
    qWarning() << "UndeadAwakeningSystem: zone" << zone.definition.id
               << "has no clear ground for its shrine - the zone will raise no "
                  "capturable barracks";
    return;
  }

  if (placement.adopted_existing_prop) {
    zone.shrine_world_prop_id = placement.prop_id;
  } else {
    Game::Map::WorldProp shrine;
    shrine.type = Game::Map::WorldProp::Type::MagicShrine;
    shrine.persistent = true;
    zone.shrine_world_prop_id = terrain_service.add_world_prop_at_world(
        shrine, placement.world_position.x(), placement.world_position.z());
  }

  exclusions.claimed_prop_ids.insert(zone.shrine_world_prop_id);
  exclusions.reserved_sites.push_back(placement.world_position);
}

void UndeadShrine::ensure_anchor_structure(Engine::Core::World& world,
                                           UndeadRuntimeZone& zone,
                                           Game::Units::UnitFactoryRegistry* factories,
                                           bool enables_production) const {
  if (!zone.anchor_pending || factories == nullptr) {
    if (zone.anchor_entity_id != 0) {
      if (auto* renderable =
              world.try_get<Engine::Core::RenderableComponent>(zone.anchor_entity_id)) {
        renderable->structure_foundation_visible = false;
      }
    }
    return;
  }
  zone.anchor_pending = false;

  register_zone_owner(zone);

  Game::Units::SpawnParams params;
  params.position = zone.shrine_world;
  params.player_id = zone.definition.owner_id;
  params.spawn_type = Game::Units::SpawnType::Barracks;
  params.ai_controlled = true;
  params.nation_id = Game::Systems::NationID::IronSepulcher;
  params.is_initial_spawn = true;

  params.enables_production = enables_production;
  params.max_population = enables_production ? 150 : 0;

  auto anchor = factories->create(Game::Units::SpawnType::Barracks, world, params);
  if (!anchor) {
    return;
  }
  zone.anchor_entity_id = anchor->id();
  if (auto* renderable =
          world.try_get<Engine::Core::RenderableComponent>(zone.anchor_entity_id)) {
    renderable->structure_foundation_visible = false;
  }
  if (enables_production) {
    if (auto* prod =
            world.try_get<Engine::Core::ProductionComponent>(zone.anchor_entity_id)) {
      configure_sepulcher_shrine_production(*prod, zone.shrine_world);
    }
  }
}

void UndeadShrine::sync_anchor_production(Engine::Core::World& world,
                                          const UndeadRuntimeZone& zone,
                                          bool enables_production) const {
  if (zone.anchor_entity_id == 0 || zone.garrison_broken) {
    return;
  }
  auto* entity = world.get_entity(zone.anchor_entity_id);
  auto* unit = entity != nullptr
                   ? world.try_get<Engine::Core::UnitComponent>(zone.anchor_entity_id)
                   : nullptr;
  if (entity == nullptr || unit == nullptr || unit->health <= 0 ||
      unit->owner_id != zone.definition.owner_id) {
    return;
  }
  if (!enables_production) {
    (void)world.remove<Engine::Core::ProductionComponent>(zone.anchor_entity_id);
    return;
  }
  if (world.try_get<Engine::Core::ProductionComponent>(zone.anchor_entity_id) ==
      nullptr) {
    if (auto* prod =
            world.emplace<Engine::Core::ProductionComponent>(zone.anchor_entity_id)) {
      configure_sepulcher_shrine_production(*prod, zone.shrine_world);
    }
  }
}

void UndeadShrine::refresh_anchor_structure(Engine::Core::World& world,
                                            UndeadRuntimeZone& zone) const {
  if (zone.anchor_entity_id == 0 || zone.garrison_broken) {
    return;
  }

  auto* entity = world.get_entity(zone.anchor_entity_id);
  auto* unit = entity != nullptr
                   ? world.try_get<Engine::Core::UnitComponent>(entity->get_id())
                   : nullptr;

  if (unit == nullptr || unit->health <= 0) {
    break_garrison(world, zone, false);
    return;
  }
  if (unit->owner_id != zone.definition.owner_id) {
    break_garrison(world, zone, true);
  }
}

void UndeadShrine::break_garrison(Engine::Core::World& world,
                                  UndeadRuntimeZone& zone,
                                  bool captured) const {
  zone.garrison_broken = true;
  zone.respawn_delay_remaining = 0.0F;
  zone.next_wave_index = static_cast<int>(zone.definition.waves.size());
  zone.completed_waves = zone.next_wave_index;

  if (zone.anchor_entity_id != 0) {
    const auto* building =
        world.try_get<Engine::Core::BuildingComponent>(zone.anchor_entity_id);
    if (building == nullptr ||
        building->original_nation_id == Game::Systems::NationID::IronSepulcher) {
      (void)world.remove<Engine::Core::ProductionComponent>(zone.anchor_entity_id);
    }
  }

  for (Engine::Core::EntityID const spawn_id : zone.active_spawn_ids) {
    auto* entity = world.get_entity(spawn_id);
    auto* unit = entity != nullptr
                     ? world.try_get<Engine::Core::UnitComponent>(entity->get_id())
                     : nullptr;
    if (unit == nullptr || unit->health <= 0) {
      continue;
    }
    unit->health = 0;
    Engine::Core::begin_death_sequence(*entity, 0U);
    Engine::Core::EventManager::instance().publish(Engine::Core::UnitDiedEvent(
        spawn_id, unit->owner_id, unit->spawn_type, 0U, 0, true));
  }
  zone.active_spawn_ids.clear();

  // Putting the guardians down already set announced_defeat; the purification
  // is its own news and is always told.
  zone.announced_defeat = true;
  int const victor = captured ? anchor_owner(world, zone.anchor_entity_id)
                              : Engine::Core::k_owner_everyone;
  int const beneficiary = clear_beneficiary(world, zone, captured);
  QString spoils;
  if (beneficiary > 0) {
    spoils = grant_shrine_spoils(
        beneficiary,
        zone.anchor_entity_id,
        roll_shrine_spoils(zone.definition.clear_reward,
                           m_match_seed ? m_match_seed() : 0ULL,
                           "zone/" + zone.definition.id.toStdString()));
  }
  announce_shrine_purified(victor, beneficiary, spoils, !captured);
  Engine::Core::EventManager::instance().publish(
      Engine::Core::AudioCueEvent::for_owner(victor, "alert.objective_complete"));

  // The shrine gives up a weapon as well. The loot system answers once per
  // shrine, so a garrison broken twice over still yields one.
  if (auto* loot = world.get_system<CommanderLootSystem>()) {
    (void)loot->award_shrine_loot(
        world, zone.definition.id.toStdString(), zone.shrine_world, beneficiary);
  }
}

auto UndeadShrine::clear_beneficiary(Engine::Core::World& world,
                                     const UndeadRuntimeZone& zone,
                                     bool captured) const -> int {
  int beneficiary = zone.awakened_by_owner_id;
  if (captured) {
    if (int const captor = anchor_owner(world, zone.anchor_entity_id);
        captor != Engine::Core::k_owner_everyone) {
      beneficiary = captor;
    }
  }
  if (beneficiary <= 0) {
    const auto humans = m_owners.get_player_owner_ids();
    if (humans.empty()) {
      return 0;
    }
    beneficiary = *std::ranges::min_element(humans);
  }
  return beneficiary;
}

void UndeadShrine::refresh_capture_lock(Engine::Core::World& world,
                                        const UndeadRuntimeZone& zone) const {
  if (zone.anchor_entity_id == 0) {
    return;
  }
  auto* anchor = world.get_entity(zone.anchor_entity_id);
  if (anchor == nullptr) {
    return;
  }
  auto* capture =
      Engine::Core::get_or_add_component<Engine::Core::CaptureComponent>(*anchor);
  if (capture == nullptr) {
    return;
  }

  const bool every_wave_put_down =
      zone.awakened &&
      zone.next_wave_index >= static_cast<int>(zone.definition.waves.size()) &&
      zone.active_spawn_ids.empty();
  capture->capture_blocked = !zone.garrison_broken && !every_wave_put_down;
}

} // namespace Game::Systems
