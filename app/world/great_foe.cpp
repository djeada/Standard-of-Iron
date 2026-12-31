#include "app/world/great_foe.h"

#include <QCoreApplication>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <tuple>
#include <unordered_map>
#include <utility>

#include "app/world/focus_target.h"
#include "app/world/unit_queries.h"
#include "game/core/component_commander.h"
#include "game/core/component_gameplay.h"
#include "game/core/component_structures.h"
#include "game/core/world.h"
#include "game/core/world_spatial_index.h"
#include "game/map/visibility_service.h"
#include "game/session/session_context.h"
#include "game/systems/combat_system/iron_dragon_breath.h"
#include "game/systems/owner_registry.h"
#include "game/units/commander_epithet.h"
#include "game/units/spawn_type.h"
#include "game/util/asset_text.h"

namespace App::World {

namespace {

using Engine::Core::EntityID;
using Engine::Core::NULL_ENTITY;
using Engine::Core::UnitComponent;
using Game::Units::SpawnType;

constexpr float k_noticed_within = 17.0F;
// Once he has been noticed he is not forgotten for stepping back.
constexpr float k_followed_to = 26.0F;
constexpr float k_wall_at_hand = 14.0F;
constexpr float k_named_after_the_fight = 3.0F;
// How long the fallen keeps the next one waiting.
constexpr float k_verdict_stands = 1.4F;

// What speaks for naming a foe. An order of the player outweighs what happens by
// itself, and of what happens by itself a man outweighs a wall.
constexpr int k_ordered = 100;
constexpr int k_in_person = 10;
constexpr int k_dragon = 1000;

auto fights_alone(const Engine::Core::World& world,
                  EntityID id,
                  const UnitComponent& unit) -> bool {
  return unit.spawn_type == SpawnType::IronDragon ||
         unit.spawn_type == SpawnType::GravePriest ||
         world.has<Engine::Core::CommanderComponent>(id) ||
         world.has<Engine::Core::PersonalFoeComponent>(id);
}

auto is_house(const UnitComponent& unit) -> bool {
  auto const type = unit.spawn_type;
  return Game::Units::is_building_spawn(type) && type != SpawnType::WallSegment &&
         type != SpawnType::WallLadder && !Game::Units::is_field_defence(type);
}

auto living(const Engine::Core::World& world, EntityID id) -> const UnitComponent* {
  auto const* unit = world.try_get<UnitComponent>(id);
  return unit != nullptr && unit->health > 0 ? unit : nullptr;
}

auto distance_between(const Engine::Core::World& world,
                      EntityID one,
                      EntityID other) -> float {
  auto const* here = world.try_get<Engine::Core::TransformComponent>(one);
  auto const* there = world.try_get<Engine::Core::TransformComponent>(other);
  return here == nullptr || there == nullptr
             ? std::numeric_limits<float>::max()
             : std::hypot(there->position.x - here->position.x,
                          there->position.z - here->position.z);
}

auto in_sight(const Engine::Core::World& world, EntityID id) -> bool {
  auto const& visibility = Game::Session::session_for(world).visibility();
  auto const* at = world.try_get<Engine::Core::TransformComponent>(id);
  return at != nullptr && (!visibility.is_initialized() ||
                           visibility.is_visible_world(at->position.x, at->position.z));
}

auto nearest_champion(const Engine::Core::World& world,
                      EntityID commander,
                      int owner_id) -> EntityID {
  using Index = Engine::Core::WorldSpatialIndex;
  auto const* own = world.try_get<Engine::Core::TransformComponent>(commander);
  if (own == nullptr) {
    return NULL_ENTITY;
  }
  auto const& owners = Game::Session::session_for(world).owners();
  EntityID nearest = NULL_ENTITY;
  float shortest = k_noticed_within;
  world.spatial_index().for_each_in_radius(
      own->position.x,
      own->position.z,
      k_noticed_within,
      [&](const Index::Entry& entry) {
        if (entry.id == commander || entry.health <= 0 || !entry.is(Index::k_alive) ||
            entry.is(Index::k_building | Index::k_wildlife |
                     Index::k_pending_removal) ||
            !owners.are_enemies(owner_id, entry.owner_id) ||
            !is_champion(world, entry.id)) {
          return;
        }
        float const distance =
            std::hypot(entry.x - own->position.x, entry.z - own->position.z);
        if (distance < shortest && in_sight(world, entry.id)) {
          nearest = entry.id;
          shortest = distance;
        }
      });
  return nearest;
}

// The man he has locked, else the champion he struck last, else the nearest one in
// view, else the building he is beating on.
auto foe_of_commander(const FoeViewer& viewer, EntityID standing) -> EntityID {
  auto const& world = viewer.world;
  auto const commander = viewer.led_commander;
  auto const* targets =
      world.try_get<Engine::Core::RpgCommanderTargetComponent>(commander);
  auto const locked = targets != nullptr ? targets->explicit_lock_target_id : 0;
  if (living(world, locked) != nullptr) {
    return locked;
  }
  auto const struck = targets != nullptr ? targets->recent_hit_target_id : 0;
  for (auto const id : {struck, standing}) {
    if (living(world, id) != nullptr && is_champion(world, id) &&
        distance_between(world, commander, id) <= k_followed_to) {
      return id;
    }
  }
  if (auto const nearest = nearest_champion(world, commander, viewer.owner_id);
      nearest != NULL_ENTITY) {
    return nearest;
  }
  auto const* wall = living(world, struck);
  return wall != nullptr && is_house(*wall) &&
                 distance_between(world, commander, struck) <= k_wall_at_hand
             ? struck
             : NULL_ENTITY;
}

// What his troops are fighting: first of all what the selected ones were sent against.
auto foe_of_army(const FoeViewer& viewer, EntityID standing) -> EntityID {
  auto const& world = viewer.world;
  auto const& owners = Game::Session::session_for(world).owners();
  std::unordered_map<EntityID, int> claims;
  auto const claim = [&](EntityID foe, int weight) {
    auto const* unit = living(world, foe);
    if (unit == nullptr || unit->owner_id == viewer.owner_id ||
        owners.are_allies(viewer.owner_id, unit->owner_id)) {
      return;
    }
    bool const in_person = fights_alone(world, foe, *unit);
    if (in_person ? in_sight(world, foe) : is_house(*unit)) {
      claims[foe] += weight + (in_person ? k_in_person : 0);
    }
  };

  for (auto const [id, order, unit] :
       world.view<const Engine::Core::AttackTargetComponent, const UnitComponent>()) {
    if (unit.health <= 0) {
      continue;
    }
    if (unit.owner_id == viewer.owner_id) {
      bool const selected =
          std::ranges::find(viewer.selection, id) != viewer.selection.end();
      claim(order.target_id, selected ? k_ordered : 1);
    } else if (auto const* prey = living(world, order.target_id);
               prey != nullptr && prey->owner_id == viewer.owner_id &&
               fights_alone(world, id, unit)) {
      claim(id, 1);
    }
  }
  for (auto const [id, undead] : world.view<const Engine::Core::UndeadComponent>()) {
    if (undead.warden_phase > 0) {
      claim(id, k_dragon);
    }
  }

  auto const heaviest = std::ranges::max_element(
      claims, {}, [standing](const std::pair<const EntityID, int>& entry) {
        // Of two that weigh the same he stays who is on the tablet, or the older one.
        return std::tuple(entry.second, entry.first == standing, ~entry.first);
      });
  return heaviest != claims.end() ? heaviest->first : NULL_ENTITY;
}

auto fought_by(const FoeViewer& viewer, EntityID standing) -> EntityID {
  return viewer.led_commander != NULL_ENTITY ? foe_of_commander(viewer, standing)
                                             : foe_of_army(viewer, standing);
}

auto epithet_of(const Engine::Core::CommanderComponent& commander) -> QString {
  auto const* text = Game::Units::commander_epithet(commander.commander_id);
  return *text == '\0' ? QString()
                       : Game::Util::tr_asset(Game::Util::k_commanders_context,
                                              QString::fromUtf8(text));
}

void describe_commander(const Engine::Core::CommanderComponent& commander,
                        GreatFoe& foe) {
  if (!commander.display_name.empty()) {
    foe.name =
        Game::Util::tr_asset(Game::Util::k_commanders_context, commander.display_name);
  }
  foe.epithet = epithet_of(commander);
  if (commander.posture_max > 0.0F) {
    foe.guard =
        1.0F - std::clamp(commander.posture / commander.posture_max, 0.0F, 1.0F);
  }
}

void describe_warden(const Engine::Core::World& world, int phase, GreatFoe& foe) {
  foe.name = QCoreApplication::translate("FocusTarget", "Cinder Warden");
  foe.phase = phase;
  foe.joints = {2.0F / 3.0F, 1.0F / 3.0F};
  if (auto const* action =
          world.try_get<Engine::Core::RpgCommanderActionComponent>(foe.id)) {
    foe.breath_in = Game::Systems::Combat::dragon_warning_seconds(*action);
  }
}

} // namespace

auto is_champion(const Engine::Core::World& world, EntityID id) -> bool {
  auto const* unit = world.try_get<UnitComponent>(id);
  return unit != nullptr &&
         (fights_alone(world, id, *unit) || unit->spawn_type == SpawnType::Elephant);
}

auto describe_foe(const Engine::Core::World& world,
                  EntityID id) -> std::optional<GreatFoe> {
  UnitDescription described;
  auto const* unit = world.try_get<UnitComponent>(id);
  if (unit == nullptr || unit->max_health <= 0 ||
      !describe_unit(&world, id, described)) {
    return std::nullopt;
  }
  GreatFoe foe{.id = id,
               .name = described.name,
               .nation = described.nation,
               .building = described.is_building,
               .health = std::max(described.health, 0),
               .max_health = described.max_health};
  (void)unit_type_key(&world, id, foe.kind);
  if (foe.building) {
    if (auto const name = App::Core::building_display_name(*unit); !name.isEmpty()) {
      foe.name = name;
    }
    return foe;
  }
  if (auto const* commander = world.try_get<Engine::Core::CommanderComponent>(id)) {
    describe_commander(*commander, foe);
  }
  if (auto const* personal = world.try_get<Engine::Core::PersonalFoeComponent>(id);
      personal != nullptr && !personal->name.empty()) {
    foe.name = Game::Util::tr_asset(Game::Util::k_missions_context, personal->name);
  }
  if (auto const* undead = world.try_get<Engine::Core::UndeadComponent>(id);
      undead != nullptr && undead->warden_phase > 0) {
    describe_warden(world, undead->warden_phase, foe);
  }
  auto const* stagger = world.try_get<Engine::Core::StaggerComponent>(id);
  foe.staggered = stagger != nullptr && stagger->off_balance();
  auto const* guard = world.try_get<Engine::Core::CommanderGuardComponent>(id);
  foe.guard_broken = guard != nullptr && guard->guard_break_remaining > 0.0F;
  return foe;
}

auto to_variant(const GreatFoe& foe) -> QVariantMap {
  QVariantList joints;
  std::ranges::copy(foe.joints, std::back_inserter(joints));
  return {{QStringLiteral("id"), QVariant::fromValue<qulonglong>(foe.id)},
          {QStringLiteral("name"), foe.name},
          {QStringLiteral("epithet"), foe.epithet},
          {QStringLiteral("nation"), foe.nation},
          {QStringLiteral("kind"), foe.kind},
          {QStringLiteral("building"), foe.building},
          {QStringLiteral("health"), foe.health},
          {QStringLiteral("max_health"), foe.max_health},
          {QStringLiteral("ratio"),
           static_cast<double>(foe.health) / static_cast<double>(foe.max_health)},
          {QStringLiteral("guard"), static_cast<double>(foe.guard)},
          {QStringLiteral("guard_broken"), foe.guard_broken},
          {QStringLiteral("staggered"), foe.staggered},
          {QStringLiteral("joints"), joints},
          {QStringLiteral("phase"), foe.phase},
          {QStringLiteral("breath_tenths"),
           static_cast<int>(std::ceil(foe.breath_in * 10.0F))}};
}

auto great_foe_of(const FoeViewer& viewer) -> std::optional<GreatFoe> {
  return describe_foe(viewer.world, fought_by(viewer, NULL_ENTITY));
}

auto GreatFoeWatch::look(const FoeViewer& viewer,
                         float dt) -> const std::optional<GreatFoe>& {
  auto const standing = m_named ? m_named->id : NULL_ENTITY;
  bool const was_alive = m_named && m_named->health > 0;
  bool const lives = living(viewer.world, standing) != nullptr;
  if (was_alive && !lives) {
    // The verdict comes before whoever is next.
    m_named->health = 0;
    m_rested = 0.0F;
    return m_named;
  }
  m_rested += dt;
  auto const fought = fought_by(viewer, standing);
  if (fought != NULL_ENTITY && (!m_named || was_alive || m_rested > k_verdict_stands)) {
    m_named = describe_foe(viewer.world, fought);
    m_rested = 0.0F;
  } else if (m_rested > k_named_after_the_fight) {
    m_named.reset();
  } else if (was_alive) {
    m_named = describe_foe(viewer.world, standing);
  }
  return m_named;
}

} // namespace App::World
