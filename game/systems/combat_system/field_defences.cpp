#include "field_defences.h"

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

#include "../../audio/cue_ids.h"
#include "../../core/ambient_session.h"
#include "../../core/component_core.h"
#include "../../core/component_gameplay.h"
#include "../../core/component_structures.h"
#include "../../core/event_manager.h"
#include "../../core/world.h"
#include "../../map/terrain_service.h"
#include "../../units/spawn_type.h"
#include "../formation_combat_geometry.h"
#include "../owner_registry.h"
#include "../projectile_kind.h"
#include "../projectile_system.h"
#include "combat_utils.h"
#include "damage_application.h"

namespace Game::Systems::Combat {

namespace {

using namespace Engine::Core;
using Game::Units::SpawnType;

// An armed work looks around it this often.
constexpr float k_look_interval = 0.1F;
constexpr float k_snare_seconds = 5.0F;
constexpr float k_snare_slow = 0.7F;
constexpr float k_chest_height = 0.45F;

struct GroundFire {
  float radius{0.0F};
  float seconds{0.0F};
  int damage_per_tick{0};
};

struct Work {
  // An enemy this near sets it off.
  float trip{2.0F};
  // Everyone this near suffers together with him.
  float reach{2.0F};
  int damage{0};
  GroundFire fire{};
  // Seconds until it is ready again. A work without them is used up.
  float rearm{0.0F};
};

[[nodiscard]] auto work_of(SpawnType type) -> Work {
  switch (type) {
  case SpawnType::BurningOil:
    return {.trip = 5.0F,
            .reach = 5.0F,
            .fire = {.radius = 2.5F, .seconds = 6.0F, .damage_per_tick = 9},
            .rearm = 18.0F};
  case SpawnType::Spikes:
    return {.damage = 32, .rearm = 1.5F};
  case SpawnType::IncendiaryBarrel:
    return {.reach = 3.5F,
            .damage = 95,
            .fire = {.radius = 3.5F, .seconds = 4.0F, .damage_per_tick = 12}};
  default:
    return {};
  }
}

// A troop in reach, and where the nearest of its men stands.
struct Victim {
  EntityID id{NULL_ENTITY};
  QVector3D at;
  float distance{0.0F};
};

[[nodiscard]] auto sets_off_traps(const World& world, EntityID id) -> bool {
  const auto* unit = world.try_get<UnitComponent>(id);
  return unit != nullptr && unit->health > 0 &&
         Game::Units::is_troop_spawn(unit->spawn_type) &&
         !Game::Units::is_flying(unit->spawn_type) &&
         !world.has<PendingRemovalComponent>(id);
}

[[nodiscard]] auto enemies_in_reach(World& world,
                                    const OwnerRegistry& owners,
                                    int owner,
                                    const QVector3D& site,
                                    float reach) -> std::vector<Victim> {
  std::vector<EntityID> nearby;
  collect_unit_ids_near(world,
                        site.x(),
                        site.z(),
                        reach + FormationCombat::k_furthest_man +
                            k_combat_query_stale_margin,
                        nearby);
  std::vector<Victim> victims;
  for (const auto id : nearby) {
    const auto* base = world.try_get<TransformComponent>(id);
    if (base == nullptr || !sets_off_traps(world, id) ||
        !owners.are_enemies(owner, world.try_get<UnitComponent>(id)->owner_id)) {
      continue;
    }
    const QVector3D middle(base->position.x, base->position.y, base->position.z);
    QVector3D at =
        FormationCombat::man_nearest_to(*world.get_entity(id), site).value_or(middle);
    at.setY(middle.y());
    const float distance = std::hypot(at.x() - site.x(), at.z() - site.z());
    if (distance <= reach) {
      victims.push_back({.id = id, .at = at, .distance = distance});
    }
  }
  return victims;
}

void light_ground(World& world,
                  const GroundFire& fire,
                  const QVector3D& at,
                  EntityID source,
                  int owner,
                  float seconds_in_the_air) {
  auto* entity = world.create_entity();
  if (entity == nullptr) {
    return;
  }
  world.emplace<TransformComponent>(entity->get_id(), at.x(), at.y(), at.z());
  auto& patch = *world.emplace<FirePatchComponent>(entity->get_id());
  patch.attacker_owner_id = owner;
  patch.attacker_id = source;
  patch.radius = fire.radius;
  patch.duration = fire.seconds;
  patch.remaining_duration = fire.seconds + seconds_in_the_air;
  patch.burn_damage_per_tick = fire.damage_per_tick;
}

void sound(World& world, const char* cue_id, const QVector3D& at) {
  if (auto* events = Game::Session::services_for(world).events) {
    AudioCueEvent cue(cue_id);
    cue.at(at.x(), at.y(), at.z());
    events->publish(cue);
  }
}

void show(World& world,
          ProjectileKind look,
          const QVector3D& at,
          float scale,
          bool on_a_man = false) {
  if (auto* missiles = world.get_system<ProjectileSystem>()) {
    missiles->add_burst(look, at, scale, on_a_man);
  }
}

void snare(World& world, EntityID id) {
  auto* hold = get_or_add_component<ChilledStatusComponent>(world.get_entity(id));
  if (hold == nullptr) {
    return;
  }
  // What already holds them longer or harder keeps doing so.
  hold->duration = std::max(hold->duration, k_snare_seconds);
  hold->remaining_duration = std::max(hold->remaining_duration, k_snare_seconds);
  hold->slow = std::max(hold->slow, k_snare_slow);
  hold->snared = true;
}

void show_and_sound(World& world,
                    SpawnType type,
                    const QVector3D& site,
                    const std::vector<Victim>& victims) {
  using namespace Game::Audio;
  switch (type) {
  case SpawnType::BurningOil:
    sound(world, Cue::k_combat_fireball_impact, victims.front().at);
    return;
  case SpawnType::IncendiaryBarrel:
    // Staves and earth first, the ball of fire through them.
    show(world, ProjectileKind::FlamingStone, site, 1.6F);
    show(world, ProjectileKind::Fireball, site, 2.2F);
    sound(world, Cue::k_combat_siege_impact, site);
    sound(world, Cue::k_combat_fireball_impact, site);
    return;
  case SpawnType::SnareTrap:
    show(world, ProjectileKind::Stone, site, 0.55F);
    sound(world, Cue::k_combat_bow_loose_heavy, site);
    return;
  case SpawnType::Spikes:
    for (const auto& victim : victims) {
      show(world,
           ProjectileKind::Arrow,
           victim.at + QVector3D(0.0F, k_chest_height, 0.0F),
           1.0F,
           true);
    }
    sound(world, Cue::k_combat_hit_spear, site);
    return;
  default:
    return;
  }
}

void go_off_if_tripped(World& world, const OwnerRegistry& owners, EntityID id) {
  const auto* base = world.try_get<TransformComponent>(id);
  const auto* unit = world.try_get<UnitComponent>(id);
  if (base == nullptr || unit == nullptr) {
    return;
  }
  const auto type = unit->spawn_type;
  const int owner = unit->owner_id;
  const QVector3D site(base->position.x, base->position.y, base->position.z);
  const Work work = work_of(type);

  auto victims = enemies_in_reach(world, owners, owner, site, work.reach);
  std::ranges::sort(victims, {}, [](const Victim& victim) {
    return std::pair(victim.distance, victim.id);
  });
  if (victims.empty() || victims.front().distance > work.trip) {
    return;
  }

  show_and_sound(world, type, site, victims);
  if (type == SpawnType::BurningOil) {
    light_ground(world,
                 work.fire,
                 victims.front().at,
                 id,
                 owner,
                 victims.front().distance / k_thrown_oil_speed);
  } else if (type == SpawnType::IncendiaryBarrel) {
    // The barrel is gone before its fire is, so the fire answers to the player.
    light_ground(world, work.fire, site, NULL_ENTITY, owner, 0.0F);
  }
  for (const auto& victim : victims) {
    if (type == SpawnType::SnareTrap) {
      snare(world, victim.id);
    } else if (work.damage > 0) {
      apply_unit_damage(&world,
                        world.get_entity(victim.id),
                        work.damage,
                        id,
                        {.contact_point = victim.at});
    }
  }

  if (work.rearm > 0.0F) {
    world.try_get<BuildingComponent>(id)->defence_cooldown = work.rearm;
  } else {
    world.destroy_entity(id);
  }
}

} // namespace

void advance_field_defences(World& world, float delta_time) {
  const auto* services = Game::Session::services_for_or_null(world);
  if (services == nullptr || services->owners == nullptr ||
      services->terrain == nullptr || !services->terrain->field_defences() ||
      services->rules.is_skirmish() || delta_time <= 0.0F) {
    return;
  }

  // Going off can kill, and what dies leaves the view, so the ready ones are listed
  // first.
  std::vector<EntityID> ready;
  for (auto [id, building, unit] :
       world.view<BuildingComponent, const UnitComponent>()) {
    if (unit.health <= 0 || !Game::Units::is_field_defence(unit.spawn_type) ||
        unit.spawn_type == SpawnType::Barricade ||
        world.has<PendingRemovalComponent>(id)) {
      continue;
    }
    building.defence_cooldown = std::max(0.0F, building.defence_cooldown - delta_time);
    if (building.defence_cooldown == 0.0F) {
      building.defence_cooldown = k_look_interval;
      ready.push_back(id);
    }
  }
  std::ranges::sort(ready);
  for (const auto id : ready) {
    go_off_if_tripped(world, *services->owners, id);
  }
}

} // namespace Game::Systems::Combat
