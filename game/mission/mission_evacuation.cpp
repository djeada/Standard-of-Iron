#include "game/mission/mission_evacuation.h"

#include <QCoreApplication>
#include <QJsonArray>

#include <algorithm>
#include <cmath>

#include "game/core/component_core.h"
#include "game/core/component_economy.h"
#include "game/core/component_gameplay.h"
#include "game/core/component_structures.h"
#include "game/core/world.h"
#include "game/map/map_transformer.h"
#include "game/mission/mission_setup_coordinator.h"
#include "game/mission/spawn_placement.h"
#include "game/session/session_context.h"
#include "game/systems/mission_wave_query.h"
#include "game/systems/movement/order_service.h"
#include "game/systems/nation_registry.h"
#include "game/units/factory.h"

namespace Game::Mission {
namespace {

using namespace Engine::Core;
using Game::Units::SpawnType;

auto distance_to(const TransformComponent& at, const QVector3D& point) -> float {
  return std::hypot(at.position.x - point.x(), at.position.z - point.z());
}

} // namespace

void MissionEvacuation::reset() {
  *this = MissionEvacuation{};
}

void MissionEvacuation::bind(const EvacuationDefinition& definition,
                             Engine::Core::World& world,
                             const Game::Systems::LevelSnapshot& level,
                             int owner_id,
                             const Game::Systems::MissionWaveQuery& risings) {
  reset();
  m_world = &world;
  m_risings = &risings;
  m_owner = owner_id;
  const auto to_world = make_mission_position_to_world(level);
  m_gate_position = to_world(definition.gate);
  // Wall placement snaps the authored location to the grid.
  float nearest = 2.0F * level.tile_size;
  for (auto [id, unit, at] :
       world.view<const UnitComponent, const TransformComponent>()) {
    if (unit.owner_id == owner_id && unit.spawn_type == SpawnType::WallGate &&
        distance_to(at, m_gate_position) < nearest) {
      nearest = distance_to(at, m_gate_position);
      m_gate = id;
    }
  }
  if (auto* gate = world.try_get<BuildingComponent>(m_gate)) {
    gate->mission_stake = true;
  }
  m_destination = to_world(definition.destination);
  m_radius = definition.radius;
  m_reward = definition.bonus;
  for (const auto& place : definition.civilians) {
    m_shelters.push_back(to_world(place));
  }
}

auto MissionEvacuation::gate_stands() const -> bool {
  if (!active() || m_breached) {
    return false;
  }
  const auto* gate = m_world->try_get<UnitComponent>(m_gate);
  return gate != nullptr && gate->owner_id == m_owner && gate->health > 0 &&
         gate->spawn_type == SpawnType::WallGate &&
         !m_world->has<PendingRemovalComponent>(m_gate);
}

auto MissionEvacuation::alive(EntityID civilian) const -> bool {
  const auto* unit = m_world->try_get<UnitComponent>(civilian);
  return unit != nullptr && unit->owner_id == m_owner && unit->health > 0 &&
         m_world->has<TransformComponent>(civilian) &&
         !m_world->has<PendingRemovalComponent>(civilian);
}

auto MissionEvacuation::safe_count() const -> int {
  if (m_waiting.empty() || !m_risings->all_broken()) {
    return m_safe;
  }
  // Once the enemy is beaten nobody has to run any more.
  return m_safe + static_cast<int>(std::ranges::count_if(
                      m_waiting, [this](EntityID id) { return alive(id); }));
}

auto MissionEvacuation::bonus() const -> int {
  return m_breached && !m_failed && m_total > 0 && safe_count() == m_total ? m_reward
                                                                           : 0;
}

void MissionEvacuation::call_out_civilians() {
  m_breached = true;
  const auto factory = Game::Map::MapTransformer::get_factory_registry();
  const auto& nations = Game::Session::session_for(*m_world).nations();
  const auto* nation = nations.get_nation_for_player(m_owner);
  for (const auto& place : m_shelters) {
    Game::Units::SpawnParams params;
    params.spawn_type = SpawnType::Civilian;
    params.player_id = m_owner;
    params.nation_id = nation != nullptr ? nation->id : nations.default_nation_id();
    params.position = place;
    const auto unit =
        factory ? factory->create(params.spawn_type, *m_world, params) : nullptr;
    if (!unit) {
      m_failed = true;
      continue;
    }
    if (!place_clear_of_units(
            *m_world, unit->id(), place, BuildingFootprints::Refuse)) {
      m_world->destroy_entity(unit->id());
      m_failed = true;
    }
  }

  // Take a single roll call. Further recruitment cannot change the denominator
  // or replace a dead civilian. The player chooses when and how to move them.
  for (auto [id, unit] : m_world->view<const UnitComponent>()) {
    if (unit.owner_id == m_owner && unit.spawn_type == SpawnType::Civilian &&
        unit.health > 0 && !m_world->has<PendingRemovalComponent>(id)) {
      m_waiting.push_back(id);
    }
  }
  std::ranges::sort(m_waiting);
  m_total = static_cast<int>(m_waiting.size());
  for (const auto id : m_waiting) {
    auto* entity = m_world->get_entity(id);
    Game::Systems::OrderService::clear_civilian_delivery(entity);
    Game::Systems::OrderService::apply_stop(entity);
    if (auto* resident = m_world->try_get<SettlementResidentComponent>(id)) {
      resident->evacuating = true;
    }
  }
}

auto MissionEvacuation::advance(QStringList& announcements) -> bool {
  if (!active() || gate_stands() || (m_breached && m_waiting.empty())) {
    return false;
  }
  const bool first = !m_breached;
  const bool failed = m_failed;
  if (first) {
    call_out_civilians();
    announcements.append(
        QCoreApplication::translate("MissionEvacuation",
                                    "The gate has fallen. Move all civilians to the "
                                    "south road for %1 bonus points.")
            .arg(m_reward));
  }
  const auto arrived = std::erase_if(m_waiting, [this](EntityID id) {
    if (!alive(id)) {
      m_failed = true;
      return true;
    }
    if (distance_to(*m_world->try_get<TransformComponent>(id), m_destination) >
        m_radius) {
      return false;
    }
    // They leave the field alive, without generating a kill or reserve credit.
    ++m_safe;
    m_world->destroy_entity(id);
    return true;
  });
  if (!failed && m_failed) {
    announcements.append(QCoreApplication::translate(
        "MissionEvacuation", "The evacuation bonus is lost. Keep defending the camp."));
  } else if (bonus() > 0) {
    announcements.append(QCoreApplication::translate(
                             "MissionEvacuation", "All civilians are safe. +%1 points.")
                             .arg(bonus()));
  }
  return first || arrived != 0;
}

void MissionEvacuation::publish(QVariantMap& status) const {
  if (!active()) {
    return;
  }
  status["gate_breached"] = m_breached;
  status["gate_x"] = m_gate_position.x();
  status["gate_z"] = m_gate_position.z();
  status["evacuation_total"] = m_total;
  status["evacuation_safe"] = safe_count();
  status["evacuation_waiting"] = static_cast<int>(m_waiting.size());
  status["evacuation_failed"] = m_failed;
  status["evacuation_bonus"] = bonus();
  status["evacuation_reward"] = m_reward;
  status["evacuation_x"] = m_destination.x();
  status["evacuation_z"] = m_destination.z();
  status["evacuation_radius"] = m_radius;
}

auto MissionEvacuation::serialize() const -> QJsonObject {
  QJsonArray waiting;
  for (const auto id : m_waiting) {
    waiting.append(static_cast<qint64>(id));
  }
  return {{"gate", static_cast<qint64>(m_gate)},
          {"breached", m_breached},
          {"failed", m_failed},
          {"total", m_total},
          {"safe", m_safe},
          {"waiting", waiting}};
}

void MissionEvacuation::restore(const QJsonObject& state) {
  if (state.isEmpty()) {
    return;
  }
  m_gate = state["gate"].toVariant().toULongLong();
  m_breached = state["breached"].toBool();
  m_failed = state["failed"].toBool();
  m_total = state["total"].toInt();
  m_safe = state["safe"].toInt();
  m_waiting.clear();
  for (const auto id : state["waiting"].toArray()) {
    m_waiting.push_back(id.toVariant().toULongLong());
  }
}

} // namespace Game::Mission
