#include "game/mission/mission_convoy.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QVariantList>

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <limits>
#include <numbers>
#include <unordered_map>

#include "game/core/component_commander.h"
#include "game/core/component_gameplay.h"
#include "game/core/event_manager.h"
#include "game/core/world.h"
#include "game/map/terrain_service.h"
#include "game/session/session_context.h"
#include "game/systems/nation_registry.h"
#include "game/units/combat_role.h"
#include "game/util/asset_text.h"

namespace Game::Mission {
namespace {

constexpr float k_turn_lookahead = 1.4F;
constexpr float k_escort_radius = 15.0F;
constexpr float k_recent_hit_seconds = 2.5F;
constexpr float k_signal_radius = 4.0F;
// Close enough to see the tents for what they are.
constexpr float k_camp_sight = 16.0F;
// Far enough off that only the smoke of its fires shows.
constexpr float k_smoke_sight = 40.0F;
constexpr float k_hurry_factor = 1.7F;
// What a metre at a trot costs a wagon, and the share of it a driver keeps back.
constexpr int k_wear_per_metre = 4;
constexpr float k_wear_floor = 0.35F;
constexpr std::array<const char*, 3> k_pace_names{"walk", "halt", "hurry"};

auto as_world_position(const Engine::Core::TransformComponent& transform) -> QVector3D {
  return {transform.position.x, transform.position.y, transform.position.z};
}

} // namespace

void MissionConvoy::bind(const ConvoyDefinition& definition,
                         Engine::Core::World& world,
                         const Game::Systems::LevelSnapshot& level,
                         int owner_id) {
  reset();
  if (definition.route.size() < 2 || definition.wagons.empty()) {
    return;
  }
  m_world = &world;
  m_owner_id = owner_id;
  m_speed = definition.speed;
  m_spacing = definition.wagon_spacing;
  m_max_health = definition.wagon_health;
  m_signal_seconds = definition.signal_seconds;
  m_delivery_report =
      Game::Util::tr_asset(Game::Util::k_missions_context, definition.delivery_report);
  const auto to_world = make_mission_position_to_world(level);
  for (const auto& point : definition.route) {
    const QVector3D position = to_world(point.position);
    const float distance =
        m_route.empty()
            ? 0.0F
            : m_route.back().distance + position.distanceToPoint(m_route.back().world);
    m_route.push_back(
        {.world = position,
         .id = point.id,
         .name = Game::Util::tr_asset(Game::Util::k_missions_context, point.name),
         .distance = distance});
    if (point.signal) {
      m_route.back().signal = to_world(*point.signal);
    }
  }
  for (const auto& wagon : definition.wagons) {
    m_wagons.push_back(
        {.name = Game::Util::tr_asset(Game::Util::k_missions_context, wagon.name),
         .cargo = wagon.cargo,
         .repair_fraction = wagon.repair_fraction,
         .loss_report =
             Game::Util::tr_asset(Game::Util::k_missions_context, wagon.loss_report)});
  }
  m_departure_distance = m_spacing * static_cast<float>(m_wagons.size() - 1);
  m_distance = m_departure_distance;
}

void MissionConvoy::reset() {
  *this = MissionConvoy{};
}

void MissionConvoy::spawn_wagons() {
  if (!active()) {
    return;
  }
  using namespace Engine::Core;
  const auto& nations = Game::Session::session_for(*m_world).nations();
  const auto* player_nation = nations.get_nation_for_player(m_owner_id);
  const auto nation =
      player_nation != nullptr ? player_nation->id : nations.default_nation_id();
  for (std::size_t i = 0; i < m_wagons.size(); ++i) {
    auto& wagon = m_wagons[i];
    auto* entity = m_world->create_entity();
    wagon.id = entity->get_id();
    wagon.last_health = m_max_health;
    m_world->emplace<TransformComponent>(wagon.id);
    m_world->emplace<RenderableComponent>(wagon.id)->renderer_id =
        wagon.cargo.isEmpty() ? "supply_wagon"
                              : "supply_wagon/" + wagon.cargo.toStdString();
    auto* unit = m_world->emplace<UnitComponent>(
        wagon.id, m_max_health, m_max_health, 0.0F, 12.0F);
    unit->owner_id = m_owner_id;
    unit->nation_id = nation;
    unit->spawn_type = Game::Units::SpawnType::SupplyWagon;
    unit->death_sequence_override =
        static_cast<std::uint8_t>(DeathSequenceProfile::SiegeEngine);
    place_wagon(wagon.id, m_distance - m_spacing * static_cast<float>(i));
    EventManager::instance().publish(
        UnitSpawnedEvent(wagon.id, m_owner_id, unit->spawn_type, true));
  }

  for (auto [id, unit] : m_world->view<const UnitComponent>()) {
    if (unit.owner_id == m_owner_id && unit.health > 0 &&
        !m_world->has<CommanderComponent>(id) &&
        (Game::Units::is_combatant_spawn(unit.spawn_type) ||
         unit.spawn_type == Game::Units::SpawnType::Healer)) {
      assign_escort(id);
    }
  }
}

auto MissionConvoy::position_at(float distance) const -> QVector3D {
  const auto to = std::upper_bound(
      m_route.begin(), m_route.end(), distance, [](float at, const Waypoint& point) {
        return at < point.distance;
      });
  if (to == m_route.end()) {
    return m_route.back().world;
  }
  if (to == m_route.begin()) {
    return m_route.front().world;
  }
  const auto& from = *std::prev(to);
  const float fraction = (distance - from.distance) / (to->distance - from.distance);
  return from.world + (to->world - from.world) * fraction;
}

void MissionConvoy::place_wagon(Engine::Core::EntityID id, float distance) {
  auto* transform = m_world->try_get<Engine::Core::TransformComponent>(id);
  if (transform == nullptr) {
    return;
  }
  const auto front = position_at(distance + k_turn_lookahead);
  const auto rear = position_at(distance - k_turn_lookahead);
  const auto point = position_at(distance);
  const auto& terrain = Game::Session::session_for(*m_world).terrain();
  transform->position = {
      point.x(), terrain.resolve_surface_world_y(point.x(), point.z()), point.z()};
  if (front != rear) {
    const auto direction = front - rear;
    transform->rotation.y =
        std::atan2(direction.x(), direction.z()) * (180.0F / std::numbers::pi_v<float>);
  }
  // A commander the wagon rolls into is pushed clear by his own motor
  // (rigid_bodies.h); the convoy only places the wagon.
}

auto MissionConvoy::last_travel_distance() const -> float {
  return m_route.back().distance + m_departure_distance;
}

auto MissionConvoy::wagon_health(const Wagon& wagon) const -> int {
  const auto* unit = m_world->try_get<Engine::Core::UnitComponent>(wagon.id);
  if (unit == nullptr || unit->spawn_type != Game::Units::SpawnType::SupplyWagon ||
      m_world->has<Engine::Core::PendingRemovalComponent>(wagon.id)) {
    return 0;
  }
  return std::max(0, unit->health);
}

auto MissionConvoy::delivered_wagons() const -> int {
  return static_cast<int>(
      std::count_if(m_wagons.begin(), m_wagons.end(), [](const Wagon& wagon) {
        return wagon.delivered;
      }));
}

auto MissionConvoy::available_wagons() const -> int {
  return static_cast<int>(
      std::count_if(m_wagons.begin(), m_wagons.end(), [this](const Wagon& wagon) {
        return wagon.delivered || wagon_health(wagon) > 0;
      }));
}

auto MissionConvoy::wagon_for_escort(const QVector3D& from) const
    -> Engine::Core::EntityID {
  Engine::Core::EntityID best = 0;
  // Fill gaps in the column first. When coverage is even, use the nearer wagon.
  std::unordered_map<Engine::Core::EntityID, int> coverage;
  for (auto [id, unit, guard] :
       m_world->view<const Engine::Core::UnitComponent,
                     const Engine::Core::GuardModeComponent>()) {
    if (unit.owner_id == m_owner_id && unit.health > 0 && guard.active &&
        guard.has_guard_target) {
      ++coverage[guard.guarded_entity_id];
    }
  }
  int fewest = std::numeric_limits<int>::max();
  float nearest = std::numeric_limits<float>::infinity();
  for (const auto& wagon : m_wagons) {
    if (wagon.delivered || wagon_health(wagon) <= 0) {
      continue;
    }
    const auto* transform =
        m_world->try_get<Engine::Core::TransformComponent>(wagon.id);
    if (transform == nullptr) {
      continue;
    }
    const float distance = (as_world_position(*transform) - from).lengthSquared();
    const int escorts = coverage[wagon.id];
    if (escorts < fewest || (escorts == fewest && distance < nearest)) {
      fewest = escorts;
      best = wagon.id;
      nearest = distance;
    }
  }
  return best;
}

void MissionConvoy::assign_escort(Engine::Core::EntityID escort_id) const {
  if (!active()) {
    return;
  }
  using namespace Engine::Core;
  auto* escort = m_world->get_entity(escort_id);
  const auto* transform = m_world->try_get<TransformComponent>(escort_id);
  if (escort == nullptr || transform == nullptr) {
    return;
  }
  const auto wagon_id = wagon_for_escort(as_world_position(*transform));
  const auto* anchor = m_world->try_get<TransformComponent>(wagon_id);
  if (anchor == nullptr) {
    return;
  }
  auto* guard = get_or_add_component<GuardModeComponent>(*escort);
  guard->active = true;
  guard->has_guard_target = true;
  guard->guarded_entity_id = wagon_id;
  guard->guard_position_x = anchor->position.x;
  guard->guard_position_z = anchor->position.z;
  guard->guard_radius = k_escort_radius;
  guard->returning_to_guard_position = false;
  guard->has_reach_center = false;
}

void MissionConvoy::reassign_stranded_escorts() const {
  for (const auto& wagon : m_wagons) {
    if (!wagon.delivered && wagon_health(wagon) > 0) {
      continue;
    }
    for (auto [id, unit, guard] :
         m_world->view<const Engine::Core::UnitComponent,
                       const Engine::Core::GuardModeComponent>()) {
      if (unit.owner_id == m_owner_id && unit.health > 0 && guard.active &&
          wagon.id != 0 && guard.guarded_entity_id == wagon.id) {
        assign_escort(id);
      }
    }
  }
}

auto MissionConvoy::commander_at(const QVector3D& place, float radius) const -> bool {
  using namespace Engine::Core;
  for (auto [id, commander, unit, position] :
       m_world->view<const CommanderComponent,
                     const UnitComponent,
                     const TransformComponent>()) {
    (void)commander;
    if (unit.owner_id != m_owner_id || unit.health <= 0 ||
        m_world->has<PendingRemovalComponent>(id)) {
      continue;
    }
    const float dx = position.position.x - place.x();
    const float dz = position.position.z - place.z();
    if (dx * dx + dz * dz <= radius * radius) {
      return true;
    }
  }
  return false;
}

auto MissionConvoy::pace() const -> Engine::Core::WagonPace {
  for (auto [id, commander, unit] :
       m_world->view<const Engine::Core::CommanderComponent,
                     const Engine::Core::UnitComponent>()) {
    (void)id;
    if (unit.owner_id == m_owner_id && unit.health > 0) {
      return commander.wagon_pace;
    }
  }
  return Engine::Core::WagonPace::Walk;
}

auto MissionConvoy::spring_camps(
    float elapsed, std::vector<PendingMissionWave>& waves) const -> QString {
  const auto found =
      std::find_if(waves.begin(), waves.end(), [this](const PendingMissionWave& wave) {
        return wave.camp_lies_in_wait() && commander_at(*wave.camp, k_camp_sight);
      });
  if (found == waves.end()) {
    return {};
  }
  found->camp_found_at = elapsed;
  bool horn_missed = false;
  for (auto& wave : waves) {
    if (wave.waits_for_horn && !wave.spawned &&
        wave.convoy_checkpoint == found->convoy_checkpoint) {
      // Nobody is left to call them in, so the director counts them as beaten.
      wave.spawned = true;
      wave.warned = true;
      horn_missed = true;
    }
  }
  return horn_missed
             ? QCoreApplication::translate(
                   "MissionConvoy",
                   "Raider camp found! Their riders will wait all day for the horn.")
             : QCoreApplication::translate(
                   "MissionConvoy",
                   "Raider camp found! They come for you, not the wagons.");
}

void MissionConvoy::wear_wagons(float from, float to) {
  const int metres =
      static_cast<int>(std::floor(to)) - static_cast<int>(std::floor(from));
  const int floor =
      static_cast<int>(std::lround(static_cast<float>(m_max_health) * k_wear_floor));
  for (auto& wagon : m_wagons) {
    const int health = wagon_health(wagon);
    if (wagon.delivered || health <= floor || metres <= 0) {
      continue;
    }
    const int worn = std::max(floor, health - metres * k_wear_per_metre);
    m_world->try_get<Engine::Core::UnitComponent>(wagon.id)->health = worn;
    // Wear is not a hit: the tracker must not cry ambush over a loose axle.
    wagon.last_health -= health - worn;
  }
}

auto MissionConvoy::repair_capacity() const -> int {
  float fraction = 0.0F;
  for (const auto& wagon : m_wagons) {
    if (wagon.repair_fraction > fraction && !wagon.delivered &&
        wagon_health(wagon) > 0) {
      fraction = wagon.repair_fraction;
    }
  }
  return static_cast<int>(std::lround(static_cast<float>(m_max_health) * fraction));
}

auto MissionConvoy::repair_after_ambush() const -> QString {
  const int capacity = repair_capacity();
  if (capacity <= 0) {
    return {};
  }
  const Wagon* damaged = nullptr;
  int lowest = m_max_health;
  for (const auto& wagon : m_wagons) {
    const int health = wagon_health(wagon);
    if (!wagon.delivered && health > 0 && health < lowest) {
      lowest = health;
      damaged = &wagon;
    }
  }
  if (damaged == nullptr) {
    return {};
  }
  auto* unit = m_world->try_get<Engine::Core::UnitComponent>(damaged->id);
  unit->health += std::min(capacity, m_max_health - lowest);
  return QCoreApplication::translate("MissionConvoy", "%1 wagon repaired. Moving out.")
      .arg(damaged->name);
}

auto MissionConvoy::route_fraction(float distance) const -> float {
  // The head starts one column length along the road and stops at the post.
  const float length = m_route.back().distance - m_departure_distance;
  return length > 0.0F
             ? std::clamp((distance - m_departure_distance) / length, 0.0F, 1.0F)
             : 1.0F;
}

auto MissionConvoy::advance(float dt,
                            float elapsed,
                            std::vector<PendingMissionWave>& waves) -> Update {
  if (!active()) {
    return {};
  }
  Update update;
  // The road is authored for the convoy. Infantry occupying a tile should never
  // stop the column from leaving a checkpoint after the ambush has been broken.
  update.found_camp = spring_camps(elapsed, waves);
  const auto called = pace();
  const float speed = called == Engine::Core::WagonPace::Halt ? 0.0F
                      : called == Engine::Core::WagonPace::Hurry
                          ? m_speed * k_hurry_factor
                          : m_speed;
  float next_distance = std::min(last_travel_distance(), m_distance + speed * dt);
  while (m_next_point < m_route.size() &&
         m_route[m_next_point].distance <= next_distance) {
    auto& point = m_route[m_next_point];
    if (point.reached_at < 0.0F) {
      point.reached_at = elapsed;
    }
    if (!point.id.isEmpty()) {
      bool ambush = false;
      bool blocked = false;
      bool incoming = false;
      for (const auto& wave : waves) {
        if (!wave.reinforcement && wave.convoy_checkpoint == point.id) {
          ambush = true;
          blocked |= !wave.cleared;
          incoming |= !wave.spawned;
        }
      }
      if (blocked) {
        // The entire ambush must arrive before the officer can wave the teams
        // through. Bypassed attackers stay alive and keep their assault orders.
        const bool signalling =
            !incoming && point.signal && commander_at(*point.signal, k_signal_radius);
        m_signal_held = signalling ? m_signal_held + dt : 0.0F;
        if (m_signal_held < m_signal_seconds) {
          next_distance = std::max(m_distance, point.distance);
          break;
        }
        update.departure = QCoreApplication::translate(
            "MissionConvoy", "Signal given. Cover the rear wagon!");
      } else if (ambush) {
        update.departure = repair_after_ambush();
        if (update.departure.isEmpty()) {
          update.departure = QCoreApplication::translate(
              "MissionSetupCoordinator", "The road is clear. The wagons are moving.");
        }
      }
      m_signal_held = 0.0F;
    }
    ++m_next_point;
  }
  const bool moved = next_distance > m_distance;
  if (called == Engine::Core::WagonPace::Hurry) {
    wear_wagons(m_distance, next_distance);
  }
  m_distance = next_distance;
  // The column is home once its lead wagon reaches the last route point. Every
  // wagon still rolling is delivered there and stays parked in column on the
  // road, rather than vanishing as it crosses the line.
  const bool column_arrived =
      m_next_point == m_route.size() && m_distance >= m_route.back().distance;
  bool wagon_retired = false;
  for (std::size_t i = 0; i < m_wagons.size(); ++i) {
    auto& wagon = m_wagons[i];
    if (wagon.delivered) {
      continue;
    }
    const int health = wagon_health(wagon);
    if (health < wagon.last_health) {
      wagon.last_hit_at = elapsed;
      if (health == 0) {
        wagon_retired = true;
        update.losses.append(
            wagon.repair_fraction > 0.0F && repair_capacity() == 0
                ? QCoreApplication::translate("MissionConvoy",
                                              "%1 wagon lost. No more repairs.")
                      .arg(wagon.name)
                : QCoreApplication::translate("MissionConvoy", "%1 wagon lost.")
                      .arg(wagon.name));
      }
    }
    wagon.last_health = health;
    if (health <= 0) {
      continue;
    }
    const float offset = m_spacing * static_cast<float>(i);
    if (moved) {
      place_wagon(wagon.id, std::min(m_distance, m_route.back().distance) - offset);
    }
    if (column_arrived) {
      wagon.delivered = true;
      wagon_retired = true;
    }
  }
  if (wagon_retired) {
    reassign_stranded_escorts();
  }
  update_wave_checkpoints(waves);
  return update;
}

void MissionConvoy::update_wave_checkpoints(
    std::vector<PendingMissionWave>& waves) const {
  for (auto& wave : waves) {
    if (wave.convoy_checkpoint.isEmpty() || wave.spawned) {
      continue;
    }
    const auto point = std::find_if(
        m_route.begin(), m_route.end(), [&wave](const Waypoint& candidate) {
          return candidate.id == wave.convoy_checkpoint;
        });
    if (point != m_route.end()) {
      wave.checkpoint_reached_at = point->reached_at;
      wave.defense_reference_world_position = point->world;
    }
  }
}

auto MissionConvoy::status(
    float elapsed, const std::vector<PendingMissionWave>& waves) const -> QVariantMap {
  if (!active()) {
    return {};
  }
  QVariantList wagons;
  for (const auto& wagon : m_wagons) {
    const int health = wagon.delivered ? wagon.last_health : wagon_health(wagon);
    QVariantMap row{{"name", wagon.name},
                    {"cargo", wagon.cargo},
                    {"health", health / static_cast<double>(m_max_health)},
                    {"state",
                     wagon.delivered ? QStringLiteral("safe")
                     : health > 0    ? QStringLiteral("moving")
                                     : QStringLiteral("lost")},
                    {"under_fire",
                     health > 0 && !wagon.delivered &&
                         elapsed - wagon.last_hit_at < k_recent_hit_seconds}};
    if (health > 0 && !wagon.delivered) {
      if (const auto* transform =
              m_world->try_get<Engine::Core::TransformComponent>(wagon.id)) {
        row.insert("world_x", transform->position.x);
        row.insert("world_z", transform->position.z);
      }
    }
    wagons.push_back(row);
  }

  const auto named =
      std::find_if(m_route.begin() + m_next_point,
                   m_route.end(),
                   [](const Waypoint& point) { return !point.name.isEmpty(); });
  const bool holding =
      m_next_point < m_route.size() && m_route[m_next_point].reached_at >= 0.0F;
  QVariantList checkpoints;
  for (const auto& point : m_route) {
    if (!point.id.isEmpty()) {
      checkpoints.append(route_fraction(point.distance));
    }
  }
  QVariantMap status{{"wagons", wagons},
                     {"checkpoints", checkpoints},
                     {"available", available_wagons()},
                     {"delivered", delivered_wagons()},
                     {"fraction", route_fraction(m_distance)},
                     {"holding", holding},
                     {"pace", k_pace_names[static_cast<std::size_t>(pace())]}};
  QVariantList smoke;
  for (const auto& wave : waves) {
    if (wave.camp_lies_in_wait() && commander_at(*wave.camp, k_smoke_sight)) {
      smoke.append(QVariantMap{{"x", wave.camp->x()}, {"z", wave.camp->z()}});
    }
  }
  status.insert("smoke", smoke);
  if (delivered_wagons() > 0) {
    QStringList reports;
    for (const auto& wagon : m_wagons) {
      if (!wagon.delivered && !wagon.loss_report.isEmpty()) {
        reports.append(wagon.loss_report);
      }
    }
    status["report"] = delivered_wagons() == static_cast<int>(m_wagons.size())
                           ? m_delivery_report
                           : reports.join(' ');
  }
  const auto& target = named == m_route.end() ? m_route.back() : *named;
  status.insert("target_x", target.world.x());
  status.insert("target_z", target.world.z());
  status.insert("destination", target.name);

  if (holding && target.signal) {
    const auto& signal = *target.signal;
    status["target_x"] = signal.x();
    status["target_y"] = signal.y();
    status["target_z"] = signal.z();
    status["signal"] = true;
    status["signal_ready"] = true;
    status["signal_seconds"] = m_signal_seconds;
    status["signal_held"] = m_signal_held;
    status["can_repair"] = repair_capacity() > 0;
  }
  for (const auto& wave : waves) {
    if (holding && !wave.reinforcement && wave.convoy_checkpoint == target.id) {
      status["phase"] = wave.phase_index;
      if (!wave.spawned) {
        status["signal_ready"] = false;
        const int remaining = static_cast<int>(std::ceil(wave.ready_at - elapsed));
        status["signal_eta"] = std::max(status.value("signal_eta").toInt(), remaining);
      }
    }
    if (!wave.reinforcement || wave.spawned || wave.ready_at < 0.0F) {
      continue;
    }
    const auto seconds =
        static_cast<int>(std::ceil(std::max(0.0F, wave.ready_at - elapsed)));
    if (!status.contains("relief_eta") || seconds < status["relief_eta"].toInt()) {
      status.insert("relief_eta", seconds);
      status.insert("relief_name",
                    Game::Util::tr_asset(Game::Util::k_missions_context, wave.label));
    }
  }
  return status;
}

auto MissionConvoy::serialize() const -> QJsonObject {
  if (!active()) {
    return {};
  }
  QJsonArray wagons;
  for (const auto& wagon : m_wagons) {
    wagons.append(QJsonObject{{"id", static_cast<qint64>(wagon.id)},
                              {"health", wagon.last_health},
                              {"delivered", wagon.delivered}});
  }
  QJsonArray reached;
  for (const auto& point : m_route) {
    reached.append(point.reached_at);
  }
  return {{"distance", m_distance},
          {"signal_held", m_signal_held},
          {"next_point", static_cast<int>(m_next_point)},
          {"reached", reached},
          {"wagons", wagons}};
}

void MissionConvoy::restore(const QJsonObject& state) {
  if (!active()) {
    return;
  }
  m_distance = std::clamp(static_cast<float>(state["distance"].toDouble()),
                          m_departure_distance,
                          last_travel_distance());
  m_next_point = static_cast<std::size_t>(
      std::clamp(state["next_point"].toInt(), 0, static_cast<int>(m_route.size())));
  if (m_next_point < m_route.size() && m_route[m_next_point].signal) {
    m_signal_held = std::clamp(
        static_cast<float>(state["signal_held"].toDouble()), 0.0F, m_signal_seconds);
  }
  const auto reached = state["reached"].toArray();
  for (qsizetype i = 0;
       i < reached.size() && i < static_cast<qsizetype>(m_route.size());
       ++i) {
    m_route[static_cast<std::size_t>(i)].reached_at =
        static_cast<float>(reached[i].toDouble(-1.0));
  }
  const auto wagons = state["wagons"].toArray();
  for (qsizetype i = 0;
       i < wagons.size() && i < static_cast<qsizetype>(m_wagons.size());
       ++i) {
    auto& wagon = m_wagons[static_cast<std::size_t>(i)];
    const auto saved = wagons[i].toObject();
    wagon.id =
        static_cast<Engine::Core::EntityID>(saved["id"].toVariant().toULongLong());
    wagon.delivered = saved["delivered"].toBool();
    wagon.last_health =
        wagon.delivered ? saved["health"].toInt(m_max_health) : wagon_health(wagon);
  }
  reassign_stranded_escorts();
}

} // namespace Game::Mission
