#include "app/commander/champion_foe.h"

#include <algorithm>
#include <cmath>

#include "app/world/unit_queries.h"
#include "game/core/component_commander.h"
#include "game/core/component_gameplay.h"
#include "game/core/world.h"
#include "game/core/world_spatial_index.h"
#include "game/map/visibility_service.h"
#include "game/session/session_context.h"
#include "game/systems/owner_registry.h"
#include "game/units/commander_epithet.h"
#include "game/util/asset_text.h"

namespace App::Core {

namespace {

constexpr float k_notice_radius = 17.0F;
// Once blows have been traded he is not forgotten for stepping back.
constexpr float k_struck_radius = 26.0F;

auto epithet_of(const Engine::Core::CommanderComponent& commander) -> QString {
  auto const* text = Game::Units::commander_epithet(commander.commander_id);
  return *text == '\0' ? QString()
                       : Game::Util::tr_asset(Game::Util::k_commanders_context,
                                              QString::fromUtf8(text));
}

auto describe(const Engine::Core::World& world,
              Engine::Core::EntityID id,
              float distance) -> std::optional<ChampionFoe> {
  App::World::UnitDescription unit;
  if (!App::World::describe_unit(&world, id, unit) || unit.max_health <= 0) {
    return std::nullopt;
  }
  ChampionFoe foe;
  foe.id = id;
  foe.name = unit.name;
  foe.nation = unit.nation;
  foe.health = std::max(unit.health, 0);
  foe.max_health = unit.max_health;
  foe.distance = distance;
  if (auto const* commander = world.try_get<Engine::Core::CommanderComponent>(id)) {
    if (!commander->display_name.empty()) {
      foe.name = Game::Util::tr_asset(Game::Util::k_commanders_context,
                                      commander->display_name);
    }
    foe.epithet = epithet_of(*commander);
    if (commander->posture_max > 0.0F) {
      foe.poise =
          1.0F - std::clamp(commander->posture / commander->posture_max, 0.0F, 1.0F);
    }
  }
  if (auto const* personal = world.try_get<Engine::Core::PersonalFoeComponent>(id);
      personal != nullptr && !personal->name.empty()) {
    foe.name = Game::Util::tr_asset(Game::Util::k_missions_context, personal->name);
  }
  auto const* stagger = world.try_get<Engine::Core::StaggerComponent>(id);
  foe.staggered = stagger != nullptr && stagger->off_balance();
  auto const* guard = world.try_get<Engine::Core::CommanderGuardComponent>(id);
  foe.guard_broken = guard != nullptr && guard->guard_break_remaining > 0.0F;
  return foe;
}

} // namespace

auto is_champion(const Engine::Core::World& world, Engine::Core::EntityID id) -> bool {
  if (id == 0) {
    return false;
  }
  if (world.has<Engine::Core::CommanderComponent>(id) ||
      world.has<Engine::Core::PersonalFoeComponent>(id)) {
    return true;
  }
  auto const* unit = world.try_get<Engine::Core::UnitComponent>(id);
  return unit != nullptr && (unit->spawn_type == Game::Units::SpawnType::Elephant ||
                             unit->spawn_type == Game::Units::SpawnType::IronDragon ||
                             unit->spawn_type == Game::Units::SpawnType::GravePriest);
}

auto find_champion_foe(const Engine::Core::World& world,
                       Engine::Core::EntityID commander_id)
    -> std::optional<ChampionFoe> {
  auto const* own = world.try_get<Engine::Core::TransformComponent>(commander_id);
  auto const* self = world.try_get<Engine::Core::UnitComponent>(commander_id);
  if (own == nullptr || self == nullptr) {
    return std::nullopt;
  }
  auto const distance_to = [own](float x, float z) {
    return std::hypot(x - own->position.x, z - own->position.z);
  };

  if (auto const* targets =
          world.try_get<Engine::Core::RpgCommanderTargetComponent>(commander_id)) {
    for (auto const id :
         {targets->explicit_lock_target_id, targets->recent_hit_target_id}) {
      auto const* there = is_champion(world, id)
                              ? world.try_get<Engine::Core::TransformComponent>(id)
                              : nullptr;
      if (there == nullptr) {
        continue;
      }
      float const distance = distance_to(there->position.x, there->position.z);
      if (distance <= k_struck_radius) {
        return describe(world, id, distance);
      }
    }
  }

  auto const& session = Game::Session::session_for(world);
  auto const& visibility = session.visibility();
  using Index = Engine::Core::WorldSpatialIndex;
  Engine::Core::EntityID nearest = 0;
  float nearest_distance = k_notice_radius;
  world.spatial_index().for_each_in_radius(
      own->position.x,
      own->position.z,
      k_notice_radius,
      [&](const Index::Entry& entry) {
        if (entry.id == commander_id || entry.health <= 0 ||
            !entry.is(Index::k_alive) ||
            entry.is(Index::k_building | Index::k_wildlife |
                     Index::k_pending_removal) ||
            !session.owners().are_enemies(self->owner_id, entry.owner_id) ||
            !is_champion(world, entry.id)) {
          return;
        }
        float const distance = distance_to(entry.x, entry.z);
        if (distance < nearest_distance &&
            (!visibility.is_initialized() ||
             visibility.is_visible_world(entry.x, entry.z))) {
          nearest = entry.id;
          nearest_distance = distance;
        }
      });
  return nearest != 0 ? describe(world, nearest, nearest_distance) : std::nullopt;
}

} // namespace App::Core
