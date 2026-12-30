#include "game/mission/mission_haunting.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QVariantMap>

#include <algorithm>
#include <cmath>
#include <iterator>

#include "game/core/component_combat.h"
#include "game/core/component_core.h"
#include "game/core/component_gameplay.h"
#include "game/core/component_structures.h"
#include "game/core/world.h"
#include "game/map/map_transformer.h"
#include "game/map/terrain_service.h"
#include "game/mission/spawn_placement.h"
#include "game/session/session_context.h"
#include "game/systems/movement/command_service.h"
#include "game/systems/nation_id.h"
#include "game/systems/nation_registry.h"
#include "game/systems/projectile_system.h"
#include "game/systems/undead_awakening_system.h"
#include "game/units/combat_role.h"
#include "game/units/factory.h"
#include "game/units/troop_config.h"
#include "game/util/asset_text.h"

namespace Game::Mission {
namespace {

constexpr float k_arrival_distance = 24.0F;
constexpr float k_reach_radius = 2.2F;
// A name is called from the ground around the commander, never from under his feet.
constexpr float k_nearest_name = 9.0F;
constexpr float k_farthest_name = 45.0F;
constexpr std::size_t k_most_remembered = 12;
// One body to a spot: a squad cut down together is one name, not twenty.
constexpr float k_grave_spacing = 5.0F;
constexpr float k_caller_stature = 1.35F;
constexpr float k_recall_seconds = 10.0F;
const QVector3D k_grave_fire(0.26F, 0.58F, 1.00F);

auto text(const QString& authored) -> QString {
  return Game::Util::tr_asset(Game::Util::k_missions_context, authored);
}

auto flat_distance(const QVector3D& a, const QVector3D& b) -> float {
  return std::hypot(a.x() - b.x(), a.z() - b.z());
}

auto row(const QString& name,
         const QString& brief,
         const QVector3D& place,
         std::optional<float> seconds = std::nullopt) -> QVariantMap {
  return {{"name", text(name)},
          {"brief", text(brief)},
          {"gold", 0},
          {"running", seconds.has_value()},
          {"seconds", static_cast<int>(std::ceil(seconds.value_or(0.0F)))},
          {"x", place.x()},
          {"y", place.y()},
          {"z", place.z()}};
}

} // namespace

void MissionHaunting::bind(const HauntingDefinition& definition,
                           Engine::Core::World& world,
                           int owner_id) {
  reset();
  m_world = &world;
  m_definition = definition;
  m_owner_id = owner_id;
  m_health = definition.health;
  m_visit_in = definition.first_visit;
  m_roll_clock = definition.call_every;
}

void MissionHaunting::reset() {
  *this = MissionHaunting{};
}

auto MissionHaunting::place_of(Engine::Core::EntityID id) const
    -> std::optional<QVector3D> {
  auto const* at = m_world->try_get<Engine::Core::TransformComponent>(id);
  auto const* unit = m_world->try_get<Engine::Core::UnitComponent>(id);
  if (at == nullptr || unit == nullptr || unit->health <= 0 ||
      m_world->has<Engine::Core::PendingRemovalComponent>(id)) {
    return std::nullopt;
  }
  return QVector3D(at->position.x, at->position.y, at->position.z);
}

auto MissionHaunting::health_share() const -> float {
  auto const* unit = m_world->try_get<Engine::Core::UnitComponent>(m_caller_id);
  return unit != nullptr ? static_cast<float>(unit->health) /
                               static_cast<float>(m_definition.health)
                         : 0.0F;
}

void MissionHaunting::bury(const Grave& grave) {
  bool const known = std::ranges::any_of(m_fallen, [&grave](const Grave& other) {
    return flat_distance(other.place, grave.place) < k_grave_spacing;
  });
  if (known) {
    return;
  }
  if (m_fallen.size() == k_most_remembered) {
    m_fallen.erase(m_fallen.begin());
  }
  m_fallen.push_back(grave);
}

void MissionHaunting::remember_the_fallen() {
  using namespace Engine::Core;
  auto const& sizes = Game::Units::TroopConfig::instance();
  auto before = std::exchange(m_companies, {});
  for (auto [id, unit, at] :
       m_world->view<const UnitComponent, const TransformComponent>()) {
    if (unit.owner_id != m_owner_id || unit.health <= 0 ||
        !Game::Units::is_combatant_spawn(unit.spawn_type)) {
      continue;
    }
    QVector3D const place(at.position.x, at.position.y, at.position.z);
    int const men = resolve_surviving_individual_count(
        unit.health, unit.max_health, sizes.get_individuals_per_unit(unit.spawn_type));
    Kit kit = Kit::None;
    if (unit.nation_id == Game::Systems::NationID::RomanRepublic) {
      kit = unit.spawn_type == Game::Units::SpawnType::Archer ? Kit::Light
                                                            : Kit::Legionary;
    }
    Grave const grave{place, kit};
    auto const known = before.find(id);
    if (known != before.end()) {
      if (men < known->second.men) {
        bury(grave);
      }
      before.erase(known);
    }
    m_companies[id] = {.men = men, .grave = grave};
  }
  // Whoever is missing now fell where he was last seen.
  for (auto const& [id, company] : before) {
    (void)id;
    bury(company.grave);
  }
}

auto MissionHaunting::spawn(const QString& type,
                            const QVector3D& place) const -> Engine::Core::EntityID {
  auto const factory = Game::Map::MapTransformer::get_factory_registry();
  Game::Units::SpawnParams params;
  if (factory == nullptr ||
      !Game::Units::try_parse_spawn_type(type, params.spawn_type)) {
    return 0;
  }
  params.position = place;
  params.player_id = m_definition.owner_id;
  params.nation_id = Game::Systems::authored_nation_or(
      m_definition.nation,
      Game::Session::session_for(*m_world).nations().default_nation_id());
  params.is_initial_spawn = false;
  auto const unit = factory->create(params.spawn_type, *m_world, params);
  if (unit == nullptr) {
    return 0;
  }
  (void)place_clear_of_units(*m_world, unit->id(), place);
  return unit->id();
}

auto MissionHaunting::raise_fallen(const Grave& grave) const -> bool {
  using namespace Engine::Core;
  auto const id = spawn(m_definition.risen, grave.place);
  if (id == 0) {
    return false;
  }
  auto const* unit = m_world->try_get<UnitComponent>(id);
  auto* visual = m_world->try_get<RenderableComponent>(id);
  if (unit && visual && grave.kit != Kit::None &&
      unit->spawn_type == Game::Units::SpawnType::SkeletonSwordsman) {
    // Restore only the old livery. It is still an enemy in every other respect.
    visual->uniform_owner_id = m_owner_id;
    visual->renderer_id = grave.kit == Kit::Light
                              ? "troops/iron_sepulcher/skeleton_legionary_bare"
                              : "troops/iron_sepulcher/skeleton_legionary";
  }
  return true;
}

auto MissionHaunting::arrive(const LedCommander& commander) -> bool {
  auto const* at = m_world->try_get<Engine::Core::TransformComponent>(commander.id);
  if (at == nullptr) {
    return false;
  }
  // From behind, where a man alone in the dark least wants to look.
  float const heading = qDegreesToRadians(at->rotation.y);
  QVector3D const behind =
      commander.feet -
      QVector3D(std::sin(heading), 0.0F, std::cos(heading)) * k_arrival_distance;
  m_caller_id = spawn(
      m_definition.caller,
      find_hidden_arrival(*m_world, behind, commander.feet, m_definition.owner_id));
  if (m_caller_id == 0) {
    return false;
  }
  auto* unit = m_world->try_get<Engine::Core::UnitComponent>(m_caller_id);
  unit->max_health = m_definition.health;
  unit->health = m_health;
  unit->render_individuals_per_unit_override = 1;
  unit->squad_strength = 1;
  auto* body = m_world->try_get<Engine::Core::TransformComponent>(m_caller_id);
  body->scale.x *= k_caller_stature;
  body->scale.y *= k_caller_stature;
  body->scale.z *= k_caller_stature;
  auto* foe = m_world->emplace<Engine::Core::PersonalFoeComponent>(m_caller_id);
  foe->quarry = commander.id;
  foe->name = m_definition.name.toStdString();
  if (auto* attack = m_world->try_get<Engine::Core::AttackComponent>(m_caller_id)) {
    attack->melee_damage = m_definition.blow;
    attack->damage = m_definition.blow;
  }
  return true;
}

void MissionHaunting::hunt(const LedCommander& commander) const {
  auto const* target =
      m_world->try_get<Engine::Core::AttackTargetComponent>(m_caller_id);
  if (target == nullptr || target->target_id != commander.id) {
    Game::Systems::CommandService::attack_target(
        *m_world, {m_caller_id}, commander.id, true);
  }
}

void MissionHaunting::vanish(const QVector3D& place) {
  // The grave takes him back with one bolt of its own fire.
  if (auto* bolts = m_world->get_system<Game::Systems::ProjectileSystem>()) {
    bolts->spawn_arrow(place + QVector3D(0.0F, 3.0F, 0.0F),
                       place + QVector3D(0.0F, 0.6F, 0.0F),
                       k_grave_fire,
                       14.0F,
                       false,
                       Game::Systems::ProjectileKind::Fireball);
  }
  m_health = m_world->try_get<Engine::Core::UnitComponent>(m_caller_id)->health;
  m_world->destroy_entity(m_caller_id);
  m_caller_id = 0;
  m_caller = Caller::Away;
  m_visit_in = m_definition.returns_after;
  ++m_visits;
}

auto MissionHaunting::advance_caller(float dt,
                                     const LedCommander& commander) -> Update {
  if (m_caller == Caller::AtRest) {
    return {};
  }
  if (m_caller == Caller::Away) {
    m_visit_in -= dt;
    if (m_visit_in > 0.0F || !arrive(commander)) {
      return {};
    }
    m_caller = Caller::Hunting;
    return {.announcement = text(m_definition.arrives)};
  }

  auto const place = place_of(m_caller_id);
  if (!place.has_value()) {
    m_caller = Caller::AtRest;
    m_called.reset();
    return {.announcement = text(m_definition.ends), .gold = m_definition.gold};
  }
  if (m_visits < m_definition.leaves_at.size() &&
      health_share() <= m_definition.leaves_at[m_visits]) {
    vanish(*place);
    return {.announcement = text(m_definition.leaves)};
  }
  hunt(commander);
  return {};
}

auto MissionHaunting::advance_roll(float dt, const LedCommander& commander) -> Update {
  // He calls nobody before he has come, and nobody once he lies still.
  bool const has_come = m_caller != Caller::Away || m_visits > 0;
  if (!has_come || m_caller == Caller::AtRest) {
    return {};
  }
  m_roll_clock -= dt;
  if (m_called.has_value()) {
    if (flat_distance(m_called->place, commander.feet) <= k_reach_radius) {
      m_called.reset();
      m_roll_clock = m_definition.call_every;
      return {.announcement = text(m_definition.laid_to_rest)};
    }
    if (m_roll_clock > 0.0F) {
      return {};
    }
    bool const raised = raise_fallen(*m_called);
    m_called.reset();
    m_roll_clock = m_definition.call_every;
    return {.announcement = raised ? text(m_definition.answers) : QString{}};
  }
  if (m_roll_clock > 0.0F) {
    return {};
  }
  auto const within_call = [&commander](const Grave& grave) {
    float const distance = flat_distance(grave.place, commander.feet);
    return distance >= k_nearest_name && distance <= k_farthest_name;
  };
  // The latest to fall is the first he remembers.
  auto const latest = std::find_if(m_fallen.rbegin(), m_fallen.rend(), within_call);
  if (latest == m_fallen.rend()) {
    return {};
  }
  m_called = *latest;
  m_fallen.erase(std::next(latest).base());
  m_roll_clock = m_definition.reach_seconds;
  return {.announcement = text(m_definition.called)};
}

auto MissionHaunting::advance(float dt) -> Update {
  if (!active() || m_caller == Caller::AtRest) {
    return {};
  }
  remember_the_fallen();
  auto const commander = led_commander(*m_world, m_owner_id, CommanderView::Either);
  if (!commander.has_value()) {
    return {};
  }
  auto* shrines = m_world->get_system<Game::Systems::UndeadAwakeningSystem>();
  bool const dragon_alive =
      m_recall_clock != 0.0F && shrines &&
      !shrines->dragon_shrine(*m_world, m_definition.owner_id).isEmpty();
  if (dragon_alive && m_caller == Caller::Away && m_recall_clock < 0.0F) {
    // Even a commander who reached the dragon early gets a chance to stop him.
    m_visit_in = 0.0F;
  }
  auto update = advance_caller(dt, *commander);
  if (m_recall_clock > 0.0F && (!dragon_alive || m_caller != Caller::Hunting)) {
    m_recall_clock = 0.0F;
  }
  if (dragon_alive && m_caller == Caller::Hunting) {
    if (m_recall_clock < 0.0F) {
      m_recall_clock = k_recall_seconds;
      update.announcement = QCoreApplication::translate(
          "MissionHaunting",
          "The Roll-Caller is calling the dragon’s fallen guard. Drive him off!");
    } else {
      m_recall_clock = std::max(0.0F, m_recall_clock - dt);
      if (m_recall_clock == 0.0F &&
          shrines->recall_guardians(*m_world, m_definition.owner_id)) {
        update.announcement = QCoreApplication::translate(
            "MissionHaunting", "The dragon’s fallen guard answers the roll.");
      }
    }
  }
  if (update.announcement.isEmpty()) {
    return advance_roll(dt, *commander);
  }
  // An interruption must not buy an extra tick on a rescue already in progress.
  if (m_called) {
    auto const rescue = advance_roll(dt, *commander);
    if (!rescue.announcement.isEmpty()) {
      update.announcement += QStringLiteral(" ") + rescue.announcement;
    }
  }
  return update;
}

auto MissionHaunting::status() const -> QVariantList {
  QVariantList rows;
  if (!active()) {
    return rows;
  }
  if (m_called.has_value()) {
    rows.append(row(m_definition.call_name,
                    m_definition.called,
                    m_called->place,
                    m_roll_clock));
  }
  if (auto const place = place_of(m_caller_id)) {
    auto caller = row(m_definition.name, m_definition.brief, *place);
    if (m_recall_clock > 0.0F) {
      caller["brief"] = QCoreApplication::translate(
          "MissionHaunting", "Drive him off before the guardians rise again.");
      caller["running"] = true;
      caller["seconds"] = static_cast<int>(std::ceil(m_recall_clock));
    }
    caller.insert("foe", true);
    rows.append(caller);
  }
  return rows;
}

auto MissionHaunting::serialize() const -> QJsonObject {
  auto const point = [](const Grave& grave) {
    return QJsonArray{grave.place.x(),
                      grave.place.y(),
                      grave.place.z(),
                      static_cast<int>(grave.kit)};
  };
  QJsonArray fallen;
  for (auto const& grave : m_fallen) {
    fallen.append(point(grave));
  }
  return {{"caller", static_cast<int>(m_caller)},
          {"caller_id", static_cast<qint64>(m_caller_id)},
          {"visits", static_cast<int>(m_visits)},
          {"health", m_health},
          {"visit_in", m_visit_in},
          {"roll_clock", m_roll_clock},
          {"recall_clock", m_recall_clock},
          {"called", m_called.has_value() ? point(*m_called) : QJsonArray{}},
          {"fallen", fallen}};
}

void MissionHaunting::restore(const QJsonObject& state) {
  if (!active() || state.isEmpty()) {
    return;
  }
  auto const point = [](const QJsonValue& value) {
    auto const at = value.toArray();
    // Older saves record only the position, without a kit.
    int const kit =
        at.size() > 3 ? at[3].toInt() : static_cast<int>(Kit::Legionary);
    return Grave{{static_cast<float>(at[0].toDouble()),
                  static_cast<float>(at[1].toDouble()),
                  static_cast<float>(at[2].toDouble())},
                 static_cast<Kit>(std::clamp(kit, 0, static_cast<int>(Kit::Light)))};
  };
  m_caller = static_cast<Caller>(
      std::clamp(state["caller"].toInt(), 0, static_cast<int>(Caller::AtRest)));
  m_caller_id =
      static_cast<Engine::Core::EntityID>(state["caller_id"].toVariant().toULongLong());
  m_visits = static_cast<std::size_t>(std::max(0, state["visits"].toInt()));
  m_health = std::clamp(state["health"].toInt(m_health), 1, m_definition.health);
  m_visit_in = static_cast<float>(state["visit_in"].toDouble());
  m_roll_clock = static_cast<float>(state["roll_clock"].toDouble());
  m_recall_clock = std::clamp(static_cast<float>(state["recall_clock"].toDouble(-1)),
                              -1.0F,
                              k_recall_seconds);
  m_called.reset();
  m_companies.clear();
  if (!state["called"].toArray().isEmpty()) {
    m_called = point(state["called"]);
  }
  m_fallen.clear();
  for (auto const grave : state["fallen"].toArray()) {
    m_fallen.push_back(point(grave));
  }
}

} // namespace Game::Mission
