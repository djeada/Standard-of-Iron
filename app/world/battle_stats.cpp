#include "app/world/battle_stats.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QImage>
#include <QJsonArray>

#include <algorithm>

#include "game/core/component_core.h"
#include "game/core/component_gameplay.h"
#include "game/core/ownership_constants.h"
#include "game/core/world.h"
#include "game/map/terrain_service.h"
#include "game/render_bridge/minimap/minimap_palette.h"
#include "game/session/session_context.h"
#include "game/session/simulation_clock.h"
#include "game/systems/global_stats_registry.h"
#include "game/systems/nation_id.h"
#include "game/systems/owner_registry.h"
#include "game/systems/player_resource_registry.h"
#include "game/systems/troop_count_registry.h"
#include "game/units/spawn_type.h"

namespace App::World {

namespace {

constexpr int k_stats_version = 1;

// The land in the colours of the minimap.
auto ground_colour(const Game::Map::TerrainHeightMap& terrain, int x, int z) -> QRgb {
  using Game::Map::TerrainType;
  namespace Palette = Game::Map::Minimap::Palette;
  const auto type = terrain.getTerrainType(x, z);
  if (terrain.is_ford_cell(x, z)) {
    return Palette::WATER_SHALLOW.rgb();
  }
  if (Game::Map::is_water_terrain(type)) {
    return Palette::WATER_DEEP.rgb();
  }
  if (type == TerrainType::Mountain || type == TerrainType::Hill) {
    return Palette::GROUND_ROCKY.rgb();
  }
  return type == TerrainType::Forest ? Palette::WOOD_LIT.rgb() : Palette::ROAD.rgb();
}

// A small north-up terrain plate for the report. Never include a live unit
// layer or the camera transform of the last frame.
auto field_image(const Game::Map::TerrainHeightMap& terrain) -> QString {
  const int width = terrain.get_width();
  const int height = terrain.get_height();
  QImage image(std::min(width, 256), std::min(height, 256), QImage::Format_RGB32);
  for (int row = 0; row < image.height(); ++row) {
    auto* line = reinterpret_cast<QRgb*>(image.scanLine(row));
    for (int col = 0; col < image.width(); ++col) {
      line[col] = ground_colour(
          terrain, col * width / image.width(), row * height / image.height());
    }
  }
  QByteArray bytes;
  QBuffer output(&bytes);
  if (!output.open(QIODevice::WriteOnly) || !image.save(&output, "PNG")) {
    return {};
  }
  return QStringLiteral("data:image/png;base64,") +
         QString::fromLatin1(bytes.toBase64());
}

auto is_soldier(Game::Units::SpawnType type) -> bool {
  return Game::Units::is_troop_spawn(type) && type != Game::Units::SpawnType::Builder &&
         type != Game::Units::SpawnType::Civilian &&
         type != Game::Units::SpawnType::SupplyWagon;
}

auto harvested_total(const Game::Systems::PlayerResourceRegistry& economy,
                     int owner_id) -> int {
  int total = 0;
  for (const int amount : economy.get_harvested_all(owner_id).values) {
    total += amount;
  }
  return total;
}

} // namespace

auto format_defeat_announcement(const PlayerDefeatWatcher::Defeat& defeat) -> QString {
  if (defeat.commander_name.isEmpty()) {
    return defeat.ally
               ? QCoreApplication::translate("GameEngine",
                                             "Our ally %1 has been defeated.")
                     .arg(defeat.owner_name)
               : QCoreApplication::translate("GameEngine", "%1 has been defeated.")
                     .arg(defeat.owner_name);
  }
  if (defeat.ally) {
    return QCoreApplication::translate("GameEngine",
                                       "Our ally %1 is finished - %2 has fallen.")
        .arg(defeat.owner_name, defeat.commander_name);
  }
  return QCoreApplication::translate("GameEngine", "%1 is finished - %2 has fallen.")
      .arg(defeat.owner_name, defeat.commander_name);
}

auto BattleStats::player_stats(Game::Session::SessionContext& session,
                               int owner_id) -> QVariantMap {
  QVariantMap result;
  const auto* stats = session.stats().get_stats(owner_id);

  if (stats != nullptr) {
    result["troopsRecruited"] = stats->troops_recruited;
    result["enemiesKilled"] = stats->enemies_killed;
    result["losses"] = stats->losses;
    result["lossesToWild"] = stats->losses_to_wild;
    result["barracksOwned"] = stats->barracks_owned;
    result["playTimeSec"] = stats->play_time_sec;
    result["gameEnded"] = stats->game_ended;
    QVariantMap by_class;
    for (std::size_t i = 0; i < Game::Systems::k_troop_class_count; ++i) {
      if (stats->losses_by_class[i] > 0) {
        by_class[QString::fromLatin1(
            Game::Systems::troop_class_key(static_cast<Game::Systems::TroopClass>(i))
                .data())] = stats->losses_by_class[i];
      }
    }
    result["lossesByClass"] = by_class;
    QVariantMap kills_by_class;
    for (std::size_t i = 0; i < Game::Systems::k_troop_class_count; ++i) {
      if (stats->kills_by_class[i] > 0) {
        kills_by_class[QString::fromLatin1(
            Game::Systems::troop_class_key(static_cast<Game::Systems::TroopClass>(i))
                .data())] = stats->kills_by_class[i];
      }
    }
    result["killsByClass"] = kills_by_class;
    result["allCommanderDamage"] = stats->all_commander_damage;
    result["allCommanderStructureDamage"] = stats->all_commander_structure_damage;
    if (const auto* terrain = session.terrain().get_height_map()) {
      const float width = terrain->get_width() * terrain->get_tile_size();
      const float height = terrain->get_height() * terrain->get_tile_size();
      if (width > 0 && height > 0) {
        result["fieldAspect"] = width / height;
        if (stats->game_ended && owner_id == session.owners().get_local_player_id()) {
          result["fieldImage"] = field_image(*terrain);
        }
        QVariantList marks;
        for (const auto& [cell, losses] : stats->battlefield_losses) {
          marks.append(QVariantMap{{"u", 0.5 + cell.first / width},
                                   {"v", 0.5 + cell.second / height},
                                   {"losses", losses}});
        }
        for (const QJsonValue value : stats->captures) {
          auto mark = value.toVariant().toMap();
          mark["u"] = 0.5 + mark.value("x").toDouble() / width;
          mark["v"] = 0.5 + mark.value("z").toDouble() / height;
          marks.append(mark);
        }
        result["fieldMarks"] = marks;
      }
    }
    result["commanderDamage"] = stats->commander_damage;
    result["commanderMenFelled"] = stats->commander_men_felled;
    result["commanderStructureDamage"] = stats->commander_structure_damage;
  } else {
    result["troopsRecruited"] = 0;
    result["enemiesKilled"] = 0;
    result["losses"] = 0;
    result["lossesToWild"] = 0;
    result["barracksOwned"] = 0;
    result["playTimeSec"] = 0.0F;
    result["gameEnded"] = false;
    result["lossesByClass"] = QVariantMap();
    result["killsByClass"] = QVariantMap();
    result["commanderDamage"] = 0;
    result["commanderMenFelled"] = 0;
    result["commanderStructureDamage"] = 0;
  }

  return result;
}

void BattleStats::sample_timeline(Game::Session::SessionContext& session,
                                  Engine::Core::World& world) {
  const double now = session.clock().now_seconds();
  if (now < m_next_sample_at) {
    return;
  }
  m_next_sample_at = now + m_timeline_interval;

  std::map<int, int> army;
  for (const auto& entry : m_timeline) {
    army[entry.first] = 0;
  }
  for (auto [id, unit] : world.view<Engine::Core::UnitComponent>()) {
    (void)id;
    if (unit.health <= 0 || Game::Core::is_neutral_owner(unit.owner_id) ||
        !is_soldier(unit.spawn_type)) {
      continue;
    }
    army[unit.owner_id] += std::max(1, Game::Systems::squad_men(unit));
  }

  for (const auto& [owner_id, men] : army) {
    const auto* stats = session.stats().get_stats(owner_id);
    auto& samples = m_timeline[owner_id];
    samples.push_back({.seconds = static_cast<float>(now),
                       .army = men,
                       .harvested = harvested_total(session.economy(), owner_id),
                       .kills = stats != nullptr ? stats->enemies_killed : 0,
                       .losses = stats != nullptr ? stats->losses : 0});
  }

  bool const full =
      std::any_of(m_timeline.begin(), m_timeline.end(), [](const auto& e) {
        return e.second.size() > k_timeline_max_samples;
      });
  if (full) {
    for (auto& entry : m_timeline) {
      auto& samples = entry.second;
      std::vector<TimelineSample> kept;
      kept.reserve(samples.size() / 2 + 1);
      for (std::size_t i = 0; i < samples.size(); i += 2) {
        kept.push_back(samples[i]);
      }
      samples = std::move(kept);
    }
    m_timeline_interval *= 2.0;
  }
}

auto BattleStats::timeline_of(int owner_id) const -> QVariantList {
  QVariantList points;
  const auto it = m_timeline.find(owner_id);
  if (it == m_timeline.end()) {
    return points;
  }
  for (const auto& sample : it->second) {
    points.append(QVariantMap{{"seconds", sample.seconds},
                              {"army", sample.army},
                              {"harvested", sample.harvested},
                              {"kills", sample.kills},
                              {"losses", sample.losses}});
  }
  return points;
}

auto BattleStats::reset() -> bool {
  m_timeline.clear();
  m_timeline_interval = k_timeline_interval;
  m_next_sample_at = 0.0;
  m_units_defeated = 0;
  if (m_troops_defeated == 0) {
    return false;
  }
  m_troops_defeated = 0;
  return true;
}

auto BattleStats::note_unit_died(const Engine::Core::UnitDiedEvent& event,
                                 Engine::Core::World* world,
                                 int local_owner_id) -> bool {
  if (!Game::Units::is_troop_spawn(event.spawn_type) ||
      event.owner_id == local_owner_id || event.killer_owner_id != local_owner_id) {
    return false;
  }
  const auto* unit = world != nullptr
                         ? world->try_get<Engine::Core::UnitComponent>(event.unit_id)
                         : nullptr;
  m_troops_defeated +=
      unit != nullptr
          ? std::max(1, Game::Systems::squad_men(*unit))
          : std::max(1,
                     Game::Systems::troop_type_men(
                         Game::Systems::NationID::RomanRepublic, event.spawn_type));
  ++m_units_defeated;
  return true;
}

void BattleStats::announce_defeats(
    Engine::Core::World& world,
    int local_owner_id,
    float dt,
    const PlayerDefeatWatcher::Announce& announce,
    const PlayerDefeatWatcher::StillExpected& still_expected) {
  m_defeat_watcher.update(world, local_owner_id, dt, announce, still_expected);
}

auto BattleStats::serialize(Game::Session::SessionContext* session) const
    -> QJsonObject {
  QJsonObject state;
  state["version"] = k_stats_version;
  state["enemy_troops_defeated"] = m_troops_defeated;
  state["enemy_units_defeated"] = m_units_defeated;
  if (session != nullptr) {
    state["players"] = session->stats().serialize_counters();
  }
  QJsonArray timeline;
  for (const auto& [owner_id, samples] : m_timeline) {
    QJsonArray points;
    for (const auto& sample : samples) {
      points.append(QJsonArray{static_cast<double>(sample.seconds),
                               sample.army,
                               sample.harvested,
                               sample.kills,
                               sample.losses});
    }
    timeline.append(QJsonObject{{"owner_id", owner_id}, {"points", points}});
  }
  state["timeline"] = timeline;
  state["timeline_interval"] = m_timeline_interval;
  state["timeline_next"] = m_next_sample_at;
  return state;
}

auto BattleStats::restore(const QJsonObject& state,
                          Game::Session::SessionContext* session) -> bool {
  if (state.isEmpty() || state.value("version").toInt(0) > k_stats_version) {
    return false;
  }
  m_units_defeated = state.value("enemy_units_defeated").toInt();
  const int troops = state.value("enemy_troops_defeated").toInt();
  const bool troops_changed = m_troops_defeated != troops;
  m_troops_defeated = troops;
  if (session != nullptr) {
    session->stats().restore_counters(state.value("players").toArray());
  }
  m_timeline.clear();
  for (const auto value : state.value("timeline").toArray()) {
    const auto entry = value.toObject();
    auto& samples = m_timeline[entry.value("owner_id").toInt()];
    for (const auto point_value : entry.value("points").toArray()) {
      const auto point = point_value.toArray();
      if (point.size() < 5) {
        continue;
      }
      samples.push_back({.seconds = static_cast<float>(point.at(0).toDouble()),
                         .army = point.at(1).toInt(),
                         .harvested = point.at(2).toInt(),
                         .kills = point.at(3).toInt(),
                         .losses = point.at(4).toInt()});
    }
  }
  m_timeline_interval = state.value("timeline_interval").toDouble(k_timeline_interval);
  m_next_sample_at = state.value("timeline_next").toDouble(0.0);
  return troops_changed;
}

} // namespace App::World
