#include "game/mission/mission_waves.h"

#include <QCoreApplication>
#include <QDebug>
#include <QLocale>
#include <QSet>
#include <QVariantMap>
#include <QtGlobal>

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <optional>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

#include "game/audio/cue_ids.h"
#include "game/command/command_queue.h"
#include "game/core/component_commander.h"
#include "game/core/component_gameplay.h"
#include "game/core/event_manager.h"
#include "game/core/own_strength.h"
#include "game/core/world.h"
#include "game/map/map_context.h"
#include "game/map/map_definition.h"
#include "game/map/map_transformer.h"
#include "game/map/mission_context.h"
#include "game/map/wave_archetype_catalog.h"
#include "game/mission/campaign_manager.h"
#include "game/mission/difficulty_profile.h"
#include "game/mission/mission_commander_setup.h"
#include "game/mission/mission_setup_coordinator.h"
#include "game/mission/spawn_placement.h"
#include "game/session/session_context.h"
#include "game/systems/ai_system.h"
#include "game/systems/ai_system/ai_strategy.h"
#include "game/systems/duel/duellist_system.h"
#include "game/systems/healing_beam_system.h"
#include "game/systems/movement/command_service.h"
#include "game/systems/movement/dark_portal_system.h"
#include "game/systems/nation_registry.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/owner_registry.h"
#include "game/systems/troop_profile_service.h"
#include "game/units/factory.h"
#include "game/units/spawn_type.h"
#include "game/units/troop_type.h"
#include "game/util/asset_text.h"
#include "game/util/compass.h"
#include "game/util/planar_math.h"
#include "utils/resource_utils.h"

namespace Game::Mission {

void assign_wave_phases(std::vector<PendingMissionWave>& waves, std::size_t begin) {
  std::vector<int> authored;
  std::vector<float> derived_times;
  for (std::size_t i = begin; i < waves.size(); ++i) {
    const auto& wave = waves[i];
    if (wave.authored_phase.has_value()) {
      const int phase = std::max(1, *wave.authored_phase);
      if (std::find(authored.begin(), authored.end(), phase) == authored.end()) {
        authored.push_back(phase);
      }
      continue;
    }
    const float trigger_time = wave.trigger_time;
    const auto duplicate = std::find_if(
        derived_times.begin(), derived_times.end(), [trigger_time](float existing) {
          return std::abs(existing - trigger_time) < 0.01F;
        });
    if (duplicate == derived_times.end()) {
      derived_times.push_back(trigger_time);
    }
  }
  std::sort(authored.begin(), authored.end());
  std::sort(derived_times.begin(), derived_times.end());

  const int phase_count =
      std::max(1, static_cast<int>(authored.size() + derived_times.size()));
  const auto derived_offset = static_cast<int>(authored.size());

  for (std::size_t i = begin; i < waves.size(); ++i) {
    auto& wave = waves[i];
    if (wave.authored_phase.has_value()) {
      const int phase = std::max(1, *wave.authored_phase);
      const auto slot = std::find(authored.begin(), authored.end(), phase);
      wave.phase_index = static_cast<int>(std::distance(authored.begin(), slot)) + 1;
    } else {
      const auto slot = std::find_if(
          derived_times.begin(), derived_times.end(), [&wave](float trigger_time) {
            return std::abs(trigger_time - wave.trigger_time) < 0.01F;
          });
      wave.phase_index =
          slot == derived_times.end()
              ? phase_count
              : derived_offset +
                    static_cast<int>(std::distance(derived_times.begin(), slot)) + 1;
    }
    wave.phase_count = phase_count;
  }

  for (std::size_t i = begin; i < waves.size(); ++i) {
    waves[i].final_wave = waves[i].phase_index == phase_count;
  }
}

auto resolve_defense_reference(Engine::Core::World& world,
                               int local_owner_id) -> QVector3D {

  QVector3D barracks;
  QVector3D halls;
  QVector3D troops;
  std::optional<QVector3D> commander;
  int barracks_count = 0;
  int hall_count = 0;
  int troop_count = 0;

  for (auto* entity : world.collect_entities_with<Engine::Core::UnitComponent>()) {
    if (entity == nullptr) {
      continue;
    }
    const auto* unit = entity->get_component<Engine::Core::UnitComponent>();
    const auto* transform = entity->get_component<Engine::Core::TransformComponent>();
    if (unit == nullptr || transform == nullptr || unit->owner_id != local_owner_id ||
        unit->health <= 0) {
      continue;
    }

    const QVector3D position(
        transform->position.x, transform->position.y, transform->position.z);
    if (unit->spawn_type == Game::Units::SpawnType::Barracks) {
      barracks += position;
      barracks_count++;
    } else if (entity->has_component<Engine::Core::BuildingComponent>()) {
      if (unit->spawn_type != Game::Units::SpawnType::WallSegment &&
          unit->spawn_type != Game::Units::SpawnType::WallGate) {
        halls += position;
        hall_count++;
      }
    } else {
      troops += position;
      troop_count++;
      if (!commander.has_value() &&
          world.has<Engine::Core::CommanderComponent>(entity->get_id())) {
        commander = position;
      }
    }
  }

  if (barracks_count > 0) {
    return barracks / static_cast<float>(barracks_count);
  }
  if (hall_count > 0) {
    return halls / static_cast<float>(hall_count);
  }

  if (commander.has_value()) {
    return *commander;
  }
  if (troop_count > 0) {
    return troops / static_cast<float>(troop_count);
  }
  return {0.0F, 0.0F, 0.0F};
}

auto wave_unit_total(const PendingMissionWave& wave) -> int {
  int total = 0;
  for (const auto& comp : wave.composition) {
    total += std::max(1, comp.count);
  }
  return total;
}

auto wave_soldier_total(const PendingMissionWave& wave) -> int {
  int total = 0;
  for (const auto& comp : wave.composition) {
    int men = 1;
    Game::Units::TroopType troop_type{};
    if (Game::Units::try_parse_troop_type(comp.type, troop_type)) {
      const auto nation =
          Game::Systems::authored_nation_or(comp.nation, wave.nation_id);
      men = std::max(1,
                     Game::Systems::TroopProfileService::instance()
                         .get_profile_ref(nation, troop_type)
                         .individuals_per_unit);
    }
    total += std::max(1, comp.count) * men;
  }
  return total;
}

namespace {

auto wave_direction(const PendingMissionWave& wave) -> QString {
  static constexpr Game::Util::CompassNames k_names{
      QT_TRANSLATE_NOOP("MissionSetupCoordinator", "east"),
      QT_TRANSLATE_NOOP("MissionSetupCoordinator", "northeast"),
      QT_TRANSLATE_NOOP("MissionSetupCoordinator", "north"),
      QT_TRANSLATE_NOOP("MissionSetupCoordinator", "northwest"),
      QT_TRANSLATE_NOOP("MissionSetupCoordinator", "west"),
      QT_TRANSLATE_NOOP("MissionSetupCoordinator", "southwest"),
      QT_TRANSLATE_NOOP("MissionSetupCoordinator", "south"),
      QT_TRANSLATE_NOOP("MissionSetupCoordinator", "southeast")};
  QStringList directions;
  for (const auto& entry : wave.entry_positions()) {
    const QVector3D way = entry - wave.defense_reference_world_position;
    const QString direction = QCoreApplication::translate(
        "MissionSetupCoordinator", Game::Util::compass_name(k_names, way.x(), way.z()));
    if (!directions.contains(direction)) {
      directions.append(direction);
    }
  }
  return QLocale().createSeparatedList(directions);
}

void order_wave_advance(Engine::Core::World& world,
                        const PendingMissionWave& wave,
                        const std::vector<Engine::Core::EntityID>& units) {
  if (units.empty()) {
    return;
  }

  constexpr float k_approach_fraction = 0.85F;
  constexpr float k_min_advance_distance = 4.0F;

  const QVector3D from = wave.entry_world_position;
  const QVector3D to = wave.defense_reference_world_position;
  const QVector3D offset = to - from;
  if (offset.length() < k_min_advance_distance) {
    return;
  }

  const QVector3D target = Game::Systems::NavGrid::snap_to_walkable_ground(
      from + (offset * k_approach_fraction));

  const auto plan =
      Game::Systems::CommandService::plan_ground_move(world, units, target);
  if (!plan.fully_placeable_for(units)) {
    return;
  }

  Game::Command::Move move;
  move.kind = Game::Systems::MoveOrderKind::ScriptedMove;
  move.units = units;
  move.targets = plan.target_positions();
  Game::Command::submit(
      world, Game::Command::Source::Script, wave.owner_id, std::move(move));
}

auto authored_composition(const Wave& wave) -> std::vector<WaveComposition> {
  auto composition = wave.composition;
  if (wave.archetype.isEmpty()) {
    return composition;
  }
  const auto* archetype = WaveArchetypeCatalog::instance().find(wave.archetype);
  if (archetype == nullptr) {
    qWarning() << "Mission wave" << wave.label << "names unknown archetype"
               << wave.archetype;
    return composition;
  }
  composition.insert(
      composition.end(), archetype->composition.begin(), archetype->composition.end());
  return composition;
}

auto phase_total(const PendingMissionWave& wave) -> QString {
  return wave.phase_count == PendingMissionWave::k_no_last_phase
             ? QStringLiteral("∞")
             : QString::number(wave.phase_count);
}

} // namespace

auto wave_display_name(const PendingMissionWave& wave) -> QString {
  if (!wave.label.isEmpty()) {
    return Game::Util::tr_asset(Game::Util::k_missions_context, wave.label);
  }
  QString name = wave.ai_id;
  name.replace('_', ' ');
  if (name.isEmpty()) {
    return QCoreApplication::translate("MissionSetupCoordinator", "Enemy");
  }
  return name;
}

auto wave_incoming_announcement(const PendingMissionWave& wave) -> QString {
  if (wave.trigger == WaveTriggerMode::Duel) {
    return QCoreApplication::translate("MissionSetupCoordinator", "Bout %1 of %2 — %3")
        .arg(wave.phase_index)
        .arg(wave.phase_count)
        .arg(wave_display_name(wave));
  }
  if (!wave.convoy_checkpoint.isEmpty()) {
    return QCoreApplication::translate("MissionSetupCoordinator", "%1 to the %2.")
        .arg(wave_display_name(wave), wave_direction(wave));
  }
  return QCoreApplication::translate(
             "MissionSetupCoordinator",
             "Wave %1/%2 forming to the %3: %4, roughly %5 troops. Brace.")
      .arg(wave.phase_index)
      .arg(phase_total(wave))
      .arg(wave_direction(wave), wave_display_name(wave))
      .arg(wave_soldier_total(wave));
}

auto wave_cleared_announcement(const PendingMissionWave& wave) -> QString {
  if (wave.trigger == WaveTriggerMode::Duel) {
    return QCoreApplication::translate(
               "MissionSetupCoordinator",
               "%1 falls. Your wounds are dressed. Claim your prize.")
        .arg(wave_display_name(wave));
  }
  return QCoreApplication::translate("MissionSetupCoordinator",
                                     "Wave %1/%2 broken. The line holds.")
      .arg(wave.phase_index)
      .arg(phase_total(wave));
}

auto all_waves_cleared_announcement(const PendingMissionWave& wave) -> QString {
  if (wave.trigger == WaveTriggerMode::Duel) {
    return QCoreApplication::translate("MissionSetupCoordinator",
                                       "The sand is yours. The crowd calls your name.");
  }
  if (wave.phase_count <= 1) {
    return QCoreApplication::translate(
        "MissionSetupCoordinator", "The assault is broken. Nothing else is coming.");
  }
  return QCoreApplication::translate("MissionSetupCoordinator",
                                     "All %1 waves broken. Nothing else is coming.")
      .arg(wave.phase_count);
}

namespace {

auto is_of_the_dead(Game::Systems::NationID nation) -> bool {
  return nation == Game::Systems::NationID::IronSepulcher;
}

auto is_barrows_assault(const PendingMissionWave& wave) -> bool {
  return wave.ai_id == QStringLiteral("the_risen_barrows");
}

void assign_assault(Engine::Core::World& world,
                    Engine::Core::EntityID id,
                    const PendingMissionWave& wave) {
  auto* assault = world.emplace<Engine::Core::AssaultWaveComponent>(id);
  assault->wave_phase = wave.phase_index;
  assault->has_march_target = true;
  assault->march_target_x = wave.defense_reference_world_position.x();
  assault->march_target_z = wave.defense_reference_world_position.z();
}

// A mission can call one fighter where there would be a company, and say how long he
// lasts and how hard he hits.
void cut_to_measure(Engine::Core::World& world,
                    Engine::Core::EntityID id,
                    const WaveComposition& as) {
  auto* unit = world.try_get<Engine::Core::UnitComponent>(id);
  if (unit == nullptr) {
    return;
  }
  if (as.lone) {
    unit->render_individuals_per_unit_override = 1;
  }
  if (as.health > 0) {
    unit->health = unit->max_health = as.health;
  }
  if (as.damage > 0) {
    world.emplace<Engine::Core::OwnStrengthComponent>(id, as.damage);
  }
}

constexpr float k_raising_duration = 2.0F;
constexpr float k_raising_cooldown = 9.0F;

auto fallen_company(Engine::Core::World& world,
                    const PendingMissionWave& wave,
                    Engine::Core::EntityID id,
                    const QVector3D& priest,
                    float range,
                    float required_time) -> std::optional<Game::Units::SpawnParams> {
  using namespace Engine::Core;
  using Game::Units::SpawnType;
  auto const* unit = world.try_get<UnitComponent>(id);
  if (!unit || unit->health > 0 || unit->owner_id != wave.owner_id ||
      (unit->spawn_type != SpawnType::SkeletonSwordsman &&
       unit->spawn_type != SpawnType::SkeletonArcher)) {
    return std::nullopt;
  }
  auto const* undead = world.try_get<UndeadComponent>(id);
  auto const* death = world.try_get<DeathAnimationComponent>(id);
  auto const* at = world.try_get<TransformComponent>(id);
  if (!undead || undead->raised_by_priest || !at || !death ||
      death->state != DeathSequenceState::DeadHold ||
      death->state_time + required_time >= death->dead_hold_duration ||
      world.has<PendingRemovalComponent>(id)) {
    return std::nullopt;
  }
  QVector3D const point(at->position.x, at->position.y, at->position.z);
  if ((priest - point).lengthSquared() > range * range) {
    return std::nullopt;
  }
  Game::Units::SpawnParams params;
  params.position = point;
  params.player_id = wave.owner_id;
  params.spawn_type = unit->spawn_type;
  params.ai_controlled = true;
  params.nation_id = unit->nation_id;
  return params;
}

void warn_raising(Engine::Core::World& world,
                  const QVector3D& priest,
                  const QVector3D& point) {
  using namespace Engine::Core;
  if (auto* beams = world.get_system<Game::Systems::HealingBeamSystem>()) {
    beams->spawn_beam(priest + QVector3D(0, 1.2F, 0),
                      point + QVector3D(0, 0.6F, 0),
                      QVector3D(0.5F, 0.9F, 0.85F),
                      k_raising_duration);
  }
  AudioCueEvent cue(Game::Audio::Cue::k_combat_spell_cast);
  cue.at(point.x(), point.y(), point.z());
  EventManager::instance().publish(cue);
}

// The original company has already paid out its casualties and released
// its locks. Give the raised skeletons fresh combat and formation state.
auto raise_company(Engine::Core::World& world,
                   const PendingMissionWave& wave,
                   Engine::Core::EntityID& id,
                   const Game::Units::SpawnParams& params) -> bool {
  using namespace Engine::Core;
  auto registry = Game::Map::MapTransformer::get_factory_registry();
  if (!registry) {
    return false;
  }
  auto company = registry->create(params.spawn_type, world, params);
  if (!company) {
    return false;
  }
  auto* raised = world.try_get<UnitComponent>(company->id());
  auto* state = world.try_get<UndeadComponent>(company->id());
  if (!raised || !state) {
    world.destroy_entity(company->id());
    return false;
  }
  raised->health = std::max(1, raised->max_health / 2);
  state->raised_by_priest = true;
  assign_assault(world, company->id(), wave);
  world.emplace<PendingRemovalComponent>(id);
  id = company->id();
  return true;
}

// Deals the companies out over the entries, so that the horde comes from every side.
void open_portals(Engine::Core::World& world,
                  const std::vector<QVector3D>& entries,
                  const QVector3D& destination,
                  const std::vector<Engine::Core::EntityID>& the_dead) {
  if (the_dead.empty() || entries.empty()) {
    return;
  }
  std::vector<std::vector<Engine::Core::EntityID>> marches(entries.size());
  for (std::size_t i = 0; i < the_dead.size(); ++i) {
    marches[i % marches.size()].push_back(the_dead[i]);
  }
  for (std::size_t i = 0; i < marches.size(); ++i) {
    Game::Systems::march_in_through_portals(
        world, {.position = entries[i], .towards = destination}, marches[i]);
  }
  Engine::Core::EventManager::instance().publish(
      Engine::Core::AudioCueEvent("alert.undead_awakening"));
}

} // namespace

void raise_fallen_undead(Engine::Core::World& world,
                         PendingMissionWave& wave,
                         float elapsed) {
  using namespace Engine::Core;
  if (!is_barrows_assault(wave)) {
    return;
  }
  // Resolve simultaneous casts in spawn order. Each priest commits to one
  // body, and a second priest must give a fresh warning if the first dies.
  for (auto const id : wave.spawned_entity_ids) {
    auto const* unit = world.try_get<UnitComponent>(id);
    if (!unit || unit->owner_id != wave.owner_id ||
        unit->spawn_type != Game::Units::SpawnType::GravePriest) {
      continue;
    }
    auto* priest = world.try_get<UndeadComponent>(id);
    if (!priest) {
      continue;
    }
    auto const* healer = world.try_get<HealerComponent>(id);
    auto const* at = world.try_get<TransformComponent>(id);
    if (unit->health <= 0 || !healer || !at || world.has<PortalArrivalComponent>(id) ||
        world.has<PendingRemovalComponent>(id)) {
      priest->raising_target = NULL_ENTITY;
      continue;
    }
    QVector3D const origin(at->position.x, at->position.y, at->position.z);
    const float range = healer->healing_range;
    if (priest->raising_target != NULL_ENTITY) {
      // Saves omit corpses. Never finish a cast on another body after a reload.
      auto const slot =
          std::ranges::find(wave.spawned_entity_ids, priest->raising_target);
      auto const params = slot == wave.spawned_entity_ids.end()
                              ? std::nullopt
                              : fallen_company(world, wave, *slot, origin, range, 0.0F);
      if (params && elapsed < priest->next_raising_at) {
        continue;
      }
      priest->raising_target = NULL_ENTITY;
      priest->next_raising_at = 0.0F;
      if (params && raise_company(world, wave, *slot, *params)) {
        world.try_get<UndeadComponent>(id)->next_raising_at =
            elapsed + k_raising_cooldown;
      }
      continue;
    }
    if (priest->next_raising_at > elapsed) {
      continue;
    }
    for (auto const fallen : wave.spawned_entity_ids) {
      auto const params =
          fallen_company(world, wave, fallen, origin, range, k_raising_duration);
      if (!params || std::ranges::any_of(wave.spawned_entity_ids, [&](auto other) {
            auto const* state = world.try_get<UndeadComponent>(other);
            return state && state->raising_target == fallen;
          })) {
        continue;
      }
      priest->raising_target = fallen;
      priest->next_raising_at = elapsed + k_raising_duration;
      warn_raising(world, origin, params->position);
      break;
    }
  }
}

auto MissionWaves::spawn(const MissionWaveContext& ctx,
                         const PendingMissionWave& wave) const -> MissionWaveEffects {
  MissionWaveEffects effects;
  auto reg = Game::Map::MapTransformer::get_factory_registry();
  if (!reg) {
    qWarning() << "Mission wave spawn skipped: unit factory registry missing";
    return effects;
  }

  auto& owner_registry = Game::Session::session_for(ctx.world).owners();
  if (owner_registry.get_owner_type(wave.owner_id) ==
      Game::Systems::OwnerType::Neutral) {
    owner_registry.register_owner_with_id(
        wave.owner_id,
        Game::Systems::OwnerType::AI,
        QCoreApplication::translate("MissionSetupCoordinator", "AI Wave %1")
            .arg(wave.owner_id)
            .toStdString());
  }

  const bool ai_controlled = owner_registry.is_ai(wave.owner_id);
  if (wave.composition.empty()) {
    qWarning() << "Mission wave has empty composition for AI" << wave.ai_id;
    return effects;
  }
  const float spacing = std::max(0.5F, ctx.level.tile_size * 1.2F);
  const int composition_count = static_cast<int>(wave.composition.size());
  const bool duel = wave.trigger == WaveTriggerMode::Duel;
  // A wave must arrive, not materialise: each entry the player can see is moved
  // back out of sight, and the troops march in through it.
  std::vector<QVector3D> entry_positions = wave.entry_positions();
  for (auto& entry : entry_positions) {
    if (duel || wave.joins_commander || is_of_the_dead(wave.nation_id)) {
      // Champions come in through their gate, survivors at the place just made
      // safe for them and the dead at their portals.
      break;
    }
    const QVector3D authored = entry;
    entry = Game::Mission::find_hidden_arrival(
        ctx.world, entry, wave.defense_reference_world_position, wave.owner_id);
    if ((entry - authored).lengthSquared() > 0.01F) {
      qInfo() << "Mission wave" << wave.label << "arrives out of sight at" << entry
              << "instead of" << authored;
    }
  }
  const auto entry_count = static_cast<int>(entry_positions.size());
  const auto footprints = wave.reinforcement && !wave.convoy_checkpoint.isEmpty()
                              ? Game::Mission::BuildingFootprints::Garrison
                              : Game::Mission::BuildingFootprints::Refuse;
  constexpr float k_group_radius_multiplier = 3.0F;
  constexpr float k_two_pi = 6.28318530718F;
  constexpr float k_elite_health_multiplier = 1.6F;

  std::vector<Engine::Core::EntityID> the_dead;
  int spawned_units = 0;
  int extras_requested = 0;
  int extras_unplaced = 0;

  for (int comp_index = 0; comp_index < composition_count; ++comp_index) {
    const auto& comp = wave.composition[static_cast<std::size_t>(comp_index)];
    const auto spawn_type = Game::Units::spawn_typeFromString(comp.type.toStdString());
    if (!spawn_type.has_value()) {
      qWarning() << "Mission wave: unknown unit type" << comp.type;
      continue;
    }

    const int count = std::max(1, comp.count);
    // The first companies are dealt across the portals in turn. Keep the
    // armoured kings and the rest of the column at their usual pace.
    int runners = 0;
    if (!comp.elite && spawn_type == Game::Units::SpawnType::SkeletonSwordsman &&
        is_barrows_assault(wave)) {
      runners = Engine::Core::BridgeRush::runner_count(wave.phase_index, count);
    }
    const int baseline_count =
        comp_index < static_cast<int>(wave.baseline_composition.size())
            ? std::max(
                  1,
                  wave.baseline_composition[static_cast<std::size_t>(comp_index)].count)
            : count;
    extras_requested += count - baseline_count;
    const int grid = static_cast<int>(std::ceil(std::sqrt(static_cast<float>(count))));
    const float angle = (k_two_pi * static_cast<float>(comp_index)) /
                        static_cast<float>(composition_count);
    const QVector3D entry = entry_positions[static_cast<std::size_t>(
        entry_count > 0 ? comp_index % entry_count : 0)];
    QVector3D group_center = entry + QVector3D(std::cos(angle), 0.0F, std::sin(angle)) *
                                         (spacing * k_group_radius_multiplier);
    if (duel ||
        (Game::Mission::arrival_exposure(ctx.world, group_center, wave.owner_id) >
             0.0F &&
         Game::Mission::arrival_exposure(ctx.world, entry, wave.owner_id) <= 0.0F) ||
        !Game::Mission::arrival_ground_is_open(ctx.world, group_center, entry)) {
      group_center = entry;
    }

    for (int i = 0; i < count; ++i) {
      const int row = i / grid;
      const int col = i % grid;
      const float offset_x = (float(col) - (grid - 1) * 0.5F) * spacing;
      const float offset_z = (float(row) - (grid - 1) * 0.5F) * spacing;
      const QVector3D pos = QVector3D(
          group_center.x() + offset_x, group_center.y(), group_center.z() + offset_z);

      Game::Units::SpawnParams sp;
      sp.position = pos;
      sp.player_id = wave.owner_id;
      sp.spawn_type = spawn_type.value();
      sp.ai_controlled = ai_controlled;
      sp.is_initial_spawn = !wave.reinforcement && wave.convoy_checkpoint.isEmpty();
      sp.nation_id = Game::Systems::authored_nation_or(comp.nation, wave.nation_id);
      sp.mod_troop_id = comp.mod_troop_id;

      auto unit = reg->create(sp.spawn_type, ctx.world, sp);
      if (!unit) {
        qWarning() << "Mission wave: failed to spawn unit" << comp.type << "for owner"
                   << wave.owner_id;
        continue;
      }

      if (duel || i >= baseline_count || !wave.convoy_checkpoint.isEmpty() ||
          wave.reinforcement) {

        if (!Game::Mission::place_clear_of_units(ctx.world, unit->id(), pos, footprints)
                 .has_value()) {
          if (duel || i >= baseline_count) {
            ctx.world.destroy_entity(unit->id());
            ++extras_unplaced;
            continue;
          }
          qWarning() << "No clear ground at wave entry" << wave.label << pos;
        }
      }

      effects.spawned_entity_ids.push_back(unit->id());
      if (auto* fighter = duel && !is_of_the_dead(sp.nation_id)
                              ? ctx.world.get_entity(unit->id())
                              : nullptr) {
        Game::Systems::enter_the_arena(
            ctx.world, *fighter, {.x = entry.x(), .z = entry.z()});
      }
      if (is_of_the_dead(sp.nation_id)) {
        // The barrow crews share the horde's fire vulnerability and immunity
        // to panic. A normal ram elsewhere keeps its living crew.
        if (is_barrows_assault(wave) && sp.spawn_type == Game::Units::SpawnType::Ram) {
          ctx.world.emplace<Engine::Core::UndeadComponent>(unit->id());
        }
        if (i < runners) {
          if (auto* undead =
                  ctx.world.try_get<Engine::Core::UndeadComponent>(unit->id())) {
            undead->bridge_rush.waiting = true;
          }
        }
        the_dead.push_back(unit->id());
      }

      auto* entity = ctx.world.get_entity(unit->id());
      if (entity != nullptr) {
        if (ai_controlled) {
          assign_assault(ctx.world, unit->id(), wave);
        }
        cut_to_measure(ctx.world, unit->id(), comp);
        if (comp.elite) {
          if (is_barrows_assault(wave) &&
              sp.spawn_type == Game::Units::SpawnType::IronDragon) {
            if (auto* warden =
                    ctx.world.try_get<Engine::Core::UndeadComponent>(unit->id())) {
              warden->warden_phase = 1;
            }
          }
          auto* unit_component =
              ctx.world.try_get<Engine::Core::UnitComponent>(unit->id());
          if (unit_component != nullptr) {
            unit_component->max_health = static_cast<int>(
                std::lround(unit_component->max_health * k_elite_health_multiplier));
            unit_component->health = unit_component->max_health;
          }
        }
      }
      spawned_units++;
    }
  }

  if (extras_requested > 0) {
    qInfo() << "Mission wave for AI" << wave.ai_id << "(" << wave.owner_id
            << "): the preset asked for" << extras_requested
            << "troops on top of the authored wave, placed"
            << (extras_requested - extras_unplaced)
            << (extras_unplaced > 0 ? "- short of clear ground at the entry" : "");
  }

  open_portals(
      ctx.world, entry_positions, wave.defense_reference_world_position, the_dead);

  if (spawned_units > 0) {
    if (wave.reinforcement) {
      const auto name = wave_display_name(wave);
      if (wave.joins_commander && wave.capture_site) {
        effects.mission_announcements.append(
            QCoreApplication::translate("MissionSetupCoordinator",
                                        "%1 secured. The survivors join you.")
                .arg(name));
      } else {
        effects.mission_announcements.append(
            (wave.joins_commander
                 ? QCoreApplication::translate("MissionSetupCoordinator",
                                               "%1 joined your company.")
                 : QCoreApplication::translate("MissionSetupCoordinator",
                                               "%1 joined the escort."))
                .arg(name));
      }
      return effects;
    }

    qInfo() << "Mission wave spawned for AI" << wave.ai_id << "(" << wave.owner_id
            << "):" << spawned_units << "units at t=" << ctx.campaign_mission_elapsed;

    if (!duel) {
      order_wave_advance(ctx.world, wave, effects.spawned_entity_ids);
    }
  }
  return effects;
}

auto build_pending_mission_waves(const MissionWaveBuildContext& ctx)
    -> std::vector<PendingMissionWave> {
  std::vector<PendingMissionWave> waves;

  Game::Map::MapContext map_context;
  if (!ctx.level.map_path.isEmpty()) {
    QString map_error;
    map_context = Game::Map::MapContextStore::acquire(ctx.level.map_path, &map_error);
    if (!map_context.valid()) {
      qWarning() << "Mission wave build: failed to load map definition for"
                 << ctx.level.map_path << "-" << map_error;
    }
  }

  auto to_world = [&](const Game::Mission::Position& pos) {
    return mission_position_to_world(pos, map_context.definition(), ctx.level);
  };

  const auto& nation_registry = ctx.nations;
  auto resolve_nation = [&nation_registry](const QString& nation_str) {
    const auto parsed = Game::Systems::nation_id_from_string(nation_str.toStdString());
    return parsed.value_or(nation_registry.default_nation_id());
  };

  const auto build_wave = [&](const Wave& wave) {
    PendingMissionWave pending;
    pending.label = wave.label;
    pending.trigger_time = std::max(0.0F, wave.timing);
    pending.trigger = wave.trigger;
    pending.grace_seconds = std::max(0.0F, wave.grace_seconds);
    pending.warning_seconds = std::max(0.0F, wave.warning_seconds);
    pending.authored_phase = wave.phase;
    pending.convoy_checkpoint = wave.convoy_checkpoint;
    if (wave.camp.has_value()) {
      pending.camp = to_world(*wave.camp);
    }
    pending.waits_for_horn = wave.waits_for_horn;
    pending.defense_reference_world_position = ctx.defense_reference_world_position;
    pending.clear_reward = wave.clear_reward;
    for (const auto& entry_point : wave.resolved_entry_points()) {
      pending.entry_world_positions.push_back(to_world(entry_point));
    }
    pending.entry_world_position = pending.entry_world_positions.front();
    return pending;
  };

  const float player_multiplier =
      Game::Mission::resolve_difficulty(ctx.mission_difficulty).wave_multiplier;
  const auto player_team = ctx.mission.player_setup.team_id;

  int ai_owner_id = 2;
  for (const auto& ai_setup : ctx.mission.ai_setups) {
    const bool allied_with_player =
        player_team.has_value() && ai_setup.team_id == player_team;
    const float multiplier =
        ai_setup.difficulty_scaling && !allied_with_player ? player_multiplier : 1.0F;
    const auto ai_nation_id = resolve_nation(ai_setup.nation);

    for (const auto& wave : ai_setup.waves) {
      auto pending_wave = build_wave(wave);
      pending_wave.owner_id = ai_owner_id;
      pending_wave.nation_id = ai_nation_id;
      pending_wave.ai_id = ai_setup.id;
      pending_wave.baseline_composition = authored_composition(wave);
      pending_wave.composition =
          wave.trigger == WaveTriggerMode::Duel
              ? pending_wave.baseline_composition
              : Game::Mission::scale_wave_composition(pending_wave.baseline_composition,
                                                      multiplier);
      waves.push_back(std::move(pending_wave));
    }

    ai_owner_id++;
  }

  assign_wave_phases(waves, 0);
  if (ctx.mission.convoy.has_value()) {
    for (const auto& wave : ctx.mission.convoy->reinforcements) {
      auto pending = build_wave(wave);
      pending.owner_id = ctx.local_owner_id;
      pending.nation_id = resolve_nation(ctx.mission.player_setup.nation);
      pending.ai_id = QStringLiteral("convoy_reinforcements");
      pending.reinforcement = true;
      pending.composition = wave.composition;
      pending.baseline_composition = wave.composition;
      waves.push_back(std::move(pending));
    }
  }
  int retinue_ordinal = 0;
  for (const auto& wave : ctx.mission.player_setup.reinforcements) {
    auto pending = build_wave(wave);
    pending.owner_id = ctx.local_owner_id;
    pending.nation_id = resolve_nation(ctx.mission.player_setup.nation);
    pending.ai_id = QStringLiteral("retinue_%1").arg(retinue_ordinal++);
    pending.reinforcement = true;
    pending.joins_commander = true;
    if (wave.capture_site.has_value()) {
      pending.capture_site = to_world(*wave.capture_site);
    }
    pending.cleared_zone = wave.cleared_zone;
    pending.composition = wave.composition;
    pending.baseline_composition = wave.composition;
    waves.push_back(std::move(pending));
  }
  return waves;
}

auto build_pending_mission_events(const Game::Mission::MissionDefinition& mission)
    -> std::vector<PendingMissionEvent> {
  std::vector<PendingMissionEvent> events;

  for (const auto& game_event : mission.events) {
    if (game_event.trigger.type != QLatin1String("timer") ||
        !game_event.trigger.time.has_value()) {
      qWarning() << "Mission" << mission.id << "uses unsupported event trigger"
                 << game_event.trigger.type << "- skipping";
      continue;
    }

    for (const auto& action : game_event.actions) {
      if (action.type == QLatin1String("rockfall")) {
        if (!action.trap.has_value() || action.trap->isEmpty()) {
          qWarning() << "Mission" << mission.id
                     << "has a rockfall action without a trap id - skipping";
          continue;
        }
        events.push_back({.trigger_time = *game_event.trigger.time,
                          .text = action.text.value_or(QString()),
                          .rockfall_trap = *action.trap,
                          .fired = false});
        continue;
      }
      if (action.type != QLatin1String("show_message")) {
        qWarning() << "Mission" << mission.id << "uses unsupported event action"
                   << action.type << "- skipping";
        continue;
      }
      if (!action.text.has_value() || action.text->isEmpty()) {
        continue;
      }
      events.push_back({.trigger_time = *game_event.trigger.time,
                        .text = *action.text,
                        .fired = false});
    }
  }

  std::stable_sort(events.begin(),
                   events.end(),
                   [](const PendingMissionEvent& a, const PendingMissionEvent& b) {
                     return a.trigger_time < b.trigger_time;
                   });
  return events;
}

} // namespace Game::Mission
