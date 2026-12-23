#include "game/mission/mission_errands.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QVariantMap>

#include <algorithm>
#include <cmath>
#include <utility>

#include "game/core/component_core.h"
#include "game/core/component_economy.h"
#include "game/core/component_gameplay.h"
#include "game/core/ownership_constants.h"
#include "game/core/world.h"
#include "game/map/map_transformer.h"
#include "game/map/terrain_service.h"
#include "game/mission/led_commander.h"
#include "game/session/session_context.h"
#include "game/systems/commander_loot_system.h"
#include "game/systems/movement/command_service.h"
#include "game/systems/nation_registry.h"
#include "game/units/factory.h"
#include "game/util/asset_text.h"

namespace Game::Mission {
namespace {

constexpr float k_place_radius = 2.0F;
// A thief knows a general bearing down on him from this far off.
constexpr float k_thief_sight = 9.0F;
constexpr float k_catch_radius = 1.6F;
constexpr float k_corner_radius = 1.5F;

auto text(const QString& authored) -> QString {
  return Game::Util::tr_asset(Game::Util::k_missions_context, authored);
}

} // namespace

void MissionErrands::bind(const std::vector<ErrandDefinition>& definitions,
                          const QString& mission_id,
                          Engine::Core::World& world,
                          const Game::Systems::LevelSnapshot& level,
                          int owner_id) {
  reset();
  m_world = &world;
  m_mission_id = mission_id;
  m_owner_id = owner_id;
  const auto to_world = make_mission_position_to_world(level);
  auto const& terrain = Game::Session::session_for(world).terrain();
  for (const auto& definition : definitions) {
    Errand errand{.definition = definition};
    for (const auto& point : definition.route) {
      QVector3D place = to_world(point);
      place.setY(terrain.resolve_surface_world_y(place.x(), place.z()) +
                 definition.height);
      errand.route.push_back(place);
    }
    m_errands.push_back(std::move(errand));
  }
}

void MissionErrands::reset() {
  *this = MissionErrands{};
}

auto MissionErrands::prize_key(const Errand& errand) const -> std::string {
  return QStringLiteral("errand/%1/%2")
      .arg(m_mission_id, errand.definition.id)
      .toStdString();
}

void MissionErrands::set_out() {
  auto* loot =
      active() ? m_world->get_system<Game::Systems::CommanderLootSystem>() : nullptr;
  for (auto& errand : m_errands) {
    if (errand.definition.thief) {
      set_out_thief(errand);
    } else if (loot != nullptr && !errand.definition.weapon.isEmpty()) {
      (void)loot->lay(errand.definition.weapon.toStdString(),
                      prize_key(errand),
                      errand.route.front());
    }
  }
}

void MissionErrands::set_out_thief(Errand& errand) const {
  auto const factory = Game::Map::MapTransformer::get_factory_registry();
  if (factory == nullptr) {
    return;
  }
  auto const& nations = Game::Session::session_for(*m_world).nations();
  auto const* nation = nations.get_nation_for_player(m_owner_id);
  Game::Units::SpawnParams params;
  params.position = errand.route.front();
  params.player_id = Game::Core::NEUTRAL_OWNER_ID;
  params.spawn_type = Game::Units::SpawnType::Civilian;
  params.nation_id = nation != nullptr ? nation->id : nations.default_nation_id();
  auto const unit = factory->create(params.spawn_type, *m_world, params);
  if (unit == nullptr) {
    return;
  }
  errand.thief = unit->id();
  // He keeps no house here, so the town does not set him to its errands.
  m_world->emplace<Engine::Core::SettlementResidentComponent>(errand.thief)->released =
      true;
  if (!m_world->has<Engine::Core::StaminaComponent>(errand.thief)) {
    m_world->emplace<Engine::Core::StaminaComponent>(errand.thief);
  }
}

auto MissionErrands::thief_at_large(const Errand& errand) const -> bool {
  auto const* unit = m_world->try_get<Engine::Core::UnitComponent>(errand.thief);
  return unit != nullptr && unit->health > 0 &&
         !m_world->has<Engine::Core::PendingRemovalComponent>(errand.thief);
}

auto MissionErrands::goal(const Errand& errand) const -> QVector3D {
  if (errand.definition.thief) {
    auto const* thief =
        m_world->try_get<Engine::Core::TransformComponent>(errand.thief);
    return thief != nullptr
               ? QVector3D(thief->position.x, thief->position.y, thief->position.z)
               : errand.route.front();
  }
  return errand.state == State::Running ? errand.route.back() : errand.route.front();
}

auto MissionErrands::reached(const Errand& errand) const -> bool {
  auto const commander = led_commander(*m_world, m_owner_id);
  if (!commander.has_value()) {
    return false;
  }
  float const reach = !errand.definition.thief         ? k_place_radius
                      : errand.state == State::Running ? k_catch_radius
                                                       : k_thief_sight;
  QVector3D const place = goal(errand);
  return (place - commander->feet).length() <= reach;
}

void MissionErrands::run_thief(Errand& errand) const {
  auto const* at = m_world->try_get<Engine::Core::TransformComponent>(errand.thief);
  auto const* movement =
      m_world->try_get<Engine::Core::MovementComponent>(errand.thief);
  auto* stamina = m_world->try_get<Engine::Core::StaminaComponent>(errand.thief);
  if (at == nullptr || movement == nullptr || stamina == nullptr) {
    return;
  }
  // He runs until he is winded, and that is when a patient man has him.
  stamina->run_requested = errand.state == State::Running;
  if (errand.state != State::Running) {
    return;
  }
  QVector3D const& corner = errand.route[errand.thief_corner];
  bool const rounded = std::hypot(corner.x() - at->position.x,
                                  corner.z() - at->position.z) <= k_corner_radius;
  if (movement->get_has_target() && !rounded) {
    return;
  }
  errand.thief_corner = (errand.thief_corner + 1) % errand.route.size();
  Game::Systems::CommandService::MoveOptions options;
  options.kind = Game::Systems::MoveOrderKind::ScriptedMove;
  Game::Systems::CommandService::move_unit(
      *m_world, errand.thief, errand.route[errand.thief_corner], options);
}

auto MissionErrands::pay(Errand& errand) const -> Update {
  errand.state = State::Closed;
  return {.announcement = text(errand.definition.done), .gold = errand.definition.gold};
}

auto MissionErrands::advance(float dt) -> Update {
  auto const* loot =
      active() ? m_world->get_system<Game::Systems::CommanderLootSystem>() : nullptr;
  for (auto& errand : m_errands) {
    if (errand.state == State::Closed) {
      continue;
    }
    if (errand.definition.thief) {
      if (!thief_at_large(errand)) {
        errand.state = State::Closed;
        continue;
      }
      run_thief(errand);
    }
    if (!errand.definition.weapon.isEmpty()) {
      // Once it is off the roof, whoever has it, the search is over.
      if (loot != nullptr && !loot->lies_on_the_ground(prize_key(errand))) {
        return pay(errand);
      }
      continue;
    }
    if (reached(errand)) {
      if (errand.state == State::Running) {
        return pay(errand);
      }
      errand.state = State::Running;
      errand.remaining = errand.definition.seconds;
      return {.announcement = text(errand.definition.started)};
    }
    if (errand.state != State::Running) {
      continue;
    }
    errand.remaining -= dt;
    if (errand.remaining <= 0.0F) {
      errand.state = State::Open;
      return {.announcement = text(errand.definition.late)};
    }
  }
  return {};
}

auto MissionErrands::status() const -> QVariantList {
  QVariantList rows;
  for (const auto& errand : m_errands) {
    if (errand.state == State::Closed) {
      continue;
    }
    bool const running = errand.state == State::Running;
    QVector3D const place = goal(errand);
    rows.append(QVariantMap{
        {"name", text(errand.definition.name)},
        {"brief", text(running ? errand.definition.started : errand.definition.brief)},
        {"gold", errand.definition.gold},
        {"running", running},
        {"seconds", running ? static_cast<int>(std::ceil(errand.remaining)) : 0},
        {"x", place.x()},
        {"y", place.y()},
        {"z", place.z()}});
  }
  return rows;
}

auto MissionErrands::serialize() const -> QJsonObject {
  QJsonObject saved;
  for (const auto& errand : m_errands) {
    saved.insert(errand.definition.id,
                 QJsonObject{{"state", static_cast<int>(errand.state)},
                             {"remaining", errand.remaining},
                             {"thief", static_cast<qint64>(errand.thief)},
                             {"corner", static_cast<int>(errand.thief_corner)}});
  }
  return saved;
}

void MissionErrands::restore(const QJsonObject& state) {
  for (auto& errand : m_errands) {
    auto const saved = state[errand.definition.id].toObject();
    errand.state = static_cast<State>(
        std::clamp(saved["state"].toInt(), 0, static_cast<int>(State::Closed)));
    errand.remaining = static_cast<float>(saved["remaining"].toDouble());
    errand.thief =
        static_cast<Engine::Core::EntityID>(saved["thief"].toVariant().toULongLong());
    errand.thief_corner =
        static_cast<std::size_t>(std::max(0, saved["corner"].toInt())) %
        errand.route.size();
  }
}

} // namespace Game::Mission
