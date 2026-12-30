#include "game/mission/sepulcher_watch.h"

#include <QJsonArray>

#include <algorithm>
#include <cmath>

#include "game/audio/cue_ids.h"
#include "game/core/component_commander.h"
#include "game/core/component_core.h"
#include "game/core/component_gameplay.h"
#include "game/core/world.h"
#include "game/map/terrain_service.h"
#include "game/mission/mission_companions.h"
#include "game/session/session_context.h"
#include "game/systems/projectile_system.h"
#include "game/systems/undead_awakening_system.h"
#include "game/units/spawn_type.h"

namespace Game::Mission {
namespace {

using namespace Engine::Core;

auto distance(const QVector3D& a, const QVector3D& b) -> float {
  return std::hypot(a.x() - b.x(), a.z() - b.z());
}

auto point(const QVector3D& at) -> QVariantMap {
  return {{"x", at.x()}, {"y", at.y()}, {"z", at.z()}};
}

// The waystation's swordsmen carry Titus's shield. Never transfer his name
// to the nearest surviving swordsmen if his own company is lost.
auto son(World& world, int owner, const std::vector<PendingMissionWave>& waves)
    -> QVariantMap {
  for (const auto& wave : waves) {
    if (!wave.spawned || !wave.reinforcement || !wave.capture_site ||
        wave.label != QStringLiteral("Waystation") || wave.owner_id != owner) {
      continue;
    }
    for (const auto id : wave.spawned_entity_ids) {
      const auto* unit = world.try_get<UnitComponent>(id);
      const auto* at = world.try_get<TransformComponent>(id);
      if (unit && at && unit->health > 0 && unit->owner_id == owner &&
          unit->spawn_type == Game::Units::SpawnType::Swordsman &&
          !world.has<PendingRemovalComponent>(id)) {
        return point({at->position.x, at->position.y, at->position.z});
      }
    }
  }
  return {};
}

void shatter(World& world, const QVector3D& at) {
  auto& terrain = Game::Session::session_for(world).terrain();
  const auto& props = terrain.world_props();
  const auto stone = std::ranges::find_if(props, [&](const auto& prop) {
    return prop.type == Game::Map::WorldProp::Type::Graves &&
           distance(terrain.world_prop_world_position(prop), at) < 0.5F;
  });
  if (stone != props.end()) {
    (void)terrain.remove_world_prop_by_id(stone->id);
  }
  if (auto* fx = world.get_system<Game::Systems::ProjectileSystem>()) {
    fx->add_burst(Game::Systems::ProjectileKind::Stone, at, 1.5F);
  }
}

} // namespace

void SepulcherWatch::bind(const QString& mission_id,
                          const Game::Systems::LevelSnapshot& level,
                          const QJsonObject& saved) {
  *this = SepulcherWatch{};
  if (mission_id != QStringLiteral("iron_sepulcher_watch")) {
    return;
  }
  m_active = true;
  const auto project = make_mission_position_to_world(level);
  m_stones = {project({94, 115}), project({106, 115})};
  m_muster = project({176, 61});
  m_silenced = static_cast<unsigned>(saved.value("silenced").toInt()) & 3U;
  m_mustered = saved.value("mustered").toBool();
  for (const auto id : saved.value("arrived").toArray()) {
    m_arrived.insert(static_cast<EntityID>(id.toVariant().toULongLong()));
  }
  m_work = {static_cast<float>(saved.value("west").toDouble()),
            static_cast<float>(saved.value("east").toDouble())};
}

auto SepulcherWatch::serialize() const -> QJsonObject {
  QJsonArray arrived;
  for (const auto id : m_arrived) {
    arrived.append(static_cast<qint64>(id));
  }
  return {{"arrived", arrived},
          {"silenced", static_cast<int>(m_silenced)},
          {"mustered", m_mustered},
          {"west", m_work[0]},
          {"east", m_work[1]}};
}

auto SepulcherWatch::status(World& world,
                            int owner,
                            const std::vector<PendingMissionWave>& waves) const
    -> QVariantMap {
  if (!m_active) {
    return {};
  }
  auto snapshot = m_status;
  snapshot.insert("active", true);
  snapshot.insert("titus", son(world, owner, waves));
  return snapshot;
}

void SepulcherWatch::advance(World& world,
                             int owner,
                             float dt,
                             QStringList& audio) {
  if (!m_active) {
    return;
  }
  m_elapsed += dt;
  if (m_elapsed < 0.1F && !m_status.isEmpty()) {
    return;
  }
  const float step = m_elapsed;
  m_elapsed = 0.0F;
  auto* dead = world.get_system<Game::Systems::UndeadAwakeningSystem>();
  if (!dead) {
    return;
  }
  auto& terrain = Game::Session::session_for(world).terrain();
  QVariantList stones;
  bool gathering = false;
  bool at_horn = false;
  int present = 0;
  int total = 0;
  for (const auto& mark : dead->shrine_markers()) {
    unsigned link = 0;
    if (mark.zone_id == QStringLiteral("old_graveyard")) {
      link = 1U;
    } else if (mark.zone_id == QStringLiteral("sunken_necropolis")) {
      link = 2U;
    }
    if (mark.purified && link && !(m_silenced & link)) {
      m_silenced |= link;
      audio.append(QString::fromLatin1(Game::Audio::Cue::k_combat_dragon_rouse));
    }
    if (mark.zone_id == QStringLiteral("shrine_sentinels") && !mark.awakened &&
        !mark.purified) {
      gathering = dead->is_zone_cleared(QStringLiteral("ruins_guard"));
    }
    if (mark.zone_id != QStringLiteral("ruins_guard") || mark.wave != 1 ||
        mark.next_rising_seconds <= 0.0F || mark.cleared) {
      continue;
    }
    for (unsigned i = 0; i < m_stones.size(); ++i) {
      if ((mark.broken_stones & (1U << i)) != 0U) {
        continue;
      }
      auto& at = m_stones[i];
      at.setY(terrain.resolve_surface_world_y(at.x(), at.z()));
      bool working = false;
      for (auto [id, unit, tr] : world.view<const UnitComponent,
                                            const TransformComponent>()) {
        if (unit.owner_id == owner && unit.health > 0 &&
            !world.has<PendingRemovalComponent>(id) &&
            (world.has<CommanderComponent>(id) ||
             Game::Units::is_combatant_spawn(unit.spawn_type)) &&
            std::hypot(tr.position.x - at.x(), tr.position.z - at.z()) <= 3.5F) {
          working = true;
          break;
        }
      }
      m_work[i] = working ? m_work[i] + step : 0.0F;
      if (m_work[i] >= 1.0F && dead->break_burial_stone(mark.zone_id, i)) {
        shatter(world, at);
        audio.append(QString::fromLatin1(Game::Audio::Cue::k_combat_siege_impact));
        continue;
      }
      auto marker = point(at);
      marker.insert("work", m_work[i]);
      stones.append(marker);
    }
  }

  // The rally command itself sounds the horn and sends troops to the flag.
  // Resume escort duty as the arriving men reach the Iron Way.
  if (gathering) {
    m_muster.setY(terrain.resolve_surface_world_y(m_muster.x(), m_muster.z()));
    std::vector<EntityID> arrivals;
    for (auto [id, unit, tr] : world.view<const UnitComponent,
                                          const TransformComponent>()) {
      if (unit.owner_id != owner || unit.health <= 0 ||
          world.has<PendingRemovalComponent>(id)) {
        continue;
      }
      const float range =
          std::hypot(tr.position.x - m_muster.x(), tr.position.z - m_muster.z());
      if (const auto* commander = world.try_get<CommanderComponent>(id)) {
        at_horn = range <= 8.0F;
        if (commander->flag_rally_in_progress) {
          m_arrived.clear();
          m_mustered = false;
        }
        if (commander->flag_rally_flag_active &&
            std::hypot(commander->flag_rally_flag_x - m_muster.x(),
                       commander->flag_rally_flag_z - m_muster.z()) <= 8.0F) {
          m_mustered = true;
        }
      } else if (Game::Units::is_troop_spawn(unit.spawn_type)) {
        ++total;
        if (range <= 11.0F) {
          ++present;
          arrivals.push_back(id);
        }
      }
    }
    if (m_mustered && at_horn) {
      for (const auto id : arrivals) {
        // Once a squad has reported, respect any subsequent order to move out.
        if (!m_arrived.insert(id).second) {
          continue;
        }
        const auto* guard = world.try_get<GuardModeComponent>(id);
        if (!guard || !guard->active) {
          (void)join_commander(world, id, owner);
        }
      }
    }
  }
  m_status = {{"stones", stones},
              {"silenced", static_cast<int>(m_silenced)},
              {"muster", gathering ? point(m_muster) : QVariantMap{}},
              {"atHorn", at_horn},
              {"sounded", m_mustered},
              {"present", present},
              {"total", total}};
}

} // namespace Game::Mission
