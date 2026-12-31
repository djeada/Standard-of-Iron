#include "game/commander/rampage_system.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string_view>
#include <vector>

#include "game/audio/cue_ids.h"
#include "game/core/ambient_session.h"
#include "game/core/commander_climb.h"
#include "game/core/component.h"
#include "game/core/event_manager.h"
#include "game/core/height_over_ground.h"
#include "game/core/rampager.h"
#include "game/core/scrambler.h"
#include "game/core/world.h"
#include "game/systems/combat_actions/combat_action_definition.h"
#include "game/systems/combat_system/rts_commander_attack.h"
#include "game/systems/formation_combat_geometry.h"
#include "game/systems/movement/body_profile.h"
#include "game/systems/navigation/arena_gates.h"
#include "game/systems/owner_registry.h"
#include "game/util/planar_math.h"

namespace Game::Commander {

namespace {

namespace CA = Game::Systems::CombatActions;
using Engine::Core::EntityID;
using Engine::Core::RampagerComponent;
using Engine::Core::TransformComponent;
using Engine::Core::UnitComponent;
using Game::Systems::PlanarPoint;

// Any higher than this and there are people around him.
constexpr float k_among_the_people = 1.3F;

struct Stand {
  PlanarPoint middle;
  // Along its benches, and up them.
  PlanarPoint along;
  PlanarPoint up;
};

struct Fighter {
  PlanarPoint at;
  int owner;
};

[[nodiscard]] auto place_of(const TransformComponent& transform) -> PlanarPoint {
  return {.x = transform.position.x, .z = transform.position.z};
}

[[nodiscard]] auto
stands_of_the_arena(Engine::Core::World& world) -> std::vector<Stand> {
  std::vector<Stand> stands;
  for (auto [id, building, transform] :
       world.view<Engine::Core::BuildingComponent, TransformComponent>()) {
    if (!std::string_view(building.visual_style).starts_with("colosseum")) {
      continue;
    }
    auto const up = Game::Systems::direction_from_yaw_degrees(transform.rotation.y);
    stands.push_back(
        {.middle = place_of(transform), .along = {.x = up.z, .z = -up.x}, .up = up});
  }
  return stands;
}

[[nodiscard]] auto fighters(Engine::Core::World& world) -> std::vector<Fighter> {
  std::vector<Fighter> alive;
  for (auto [id, unit, transform] : world.view<UnitComponent, TransformComponent>()) {
    if (unit.health > 0 && Game::Units::is_troop_spawn(unit.spawn_type)) {
      alive.push_back({.at = place_of(transform), .owner = unit.owner_id});
    }
  }
  return alive;
}

// One man of the dead on his own feet.
[[nodiscard]] auto may_run_amok(const Engine::Core::World& world,
                                const Engine::Core::Entity& man,
                                const UnitComponent& unit) -> bool {
  return unit.health > 0 && unit.nation_id == Game::Systems::NationID::IronSepulcher &&
         Game::Systems::has_soft_body(unit) &&
         !Game::Systems::FormationCombat::has_formation_slots(man) &&
         !world.has<Engine::Core::PortalArrivalComponent>(man.get_id());
}

[[nodiscard]] auto share(std::uint32_t seed, std::uint32_t salt) -> float {
  std::uint32_t mixed = (seed + salt) * 0x9e3779b9U;
  mixed ^= mixed >> 15U;
  mixed *= 0x85ebca6bU;
  mixed ^= mixed >> 13U;
  return static_cast<float>(mixed & 0xFFFFU) / 65536.0F;
}

// Where he goes for the people next: somewhere on the lower benches of a stand close
// by. With every blow he picks another place.
[[nodiscard]] auto next_prey(const std::vector<Stand>& stands,
                             PlanarPoint from,
                             std::uint32_t seed) -> PlanarPoint {
  constexpr std::size_t k_close_by = 4;
  constexpr float k_half_width = 1.6F;
  // From the middle of the building to its lowest bench, and how far up he goes.
  constexpr float k_front = -6.7F;
  constexpr float k_benches = 3.4F;
  auto near_first = stands;
  auto const shown = std::min(k_close_by, near_first.size());
  std::ranges::partial_sort(near_first,
                            near_first.begin() + static_cast<std::ptrdiff_t>(shown),
                            {},
                            [&](const Stand& stand) {
                              return Game::Systems::planar_length(stand.middle - from);
                            });
  auto const& stand =
      near_first[static_cast<std::size_t>(share(seed, 1U) * static_cast<float>(shown))];
  float const aside = ((share(seed, 2U) * 2.0F) - 1.0F) * k_half_width;
  float const up = k_front + (share(seed, 3U) * k_benches);
  return stand.middle + (stand.along * aside) + (stand.up * up);
}

struct Dead {
  Engine::Core::World& world;
  Engine::Core::Entity& entity;
  TransformComponent& transform;

  [[nodiscard]] auto id() const -> EntityID { return entity.get_id(); }
};

// True in the one tick in which his weapon comes down.
[[nodiscard]] auto
comes_down(const Engine::Core::RpgCommanderActionComponent& action) -> bool {
  auto const* blow = CA::running_blow(&action);
  if (blow == nullptr) {
    return false;
  }
  float const strike = CA::action_timing(*blow).strike;
  return action.previous_normalized_action_time < strike &&
         action.normalized_action_time >= strike;
}

void cry(const char* cue, const RampagerComponent& rage) {
  Engine::Core::AudioCueEvent event(cue);
  event.at(rage.x, rage.y, rage.z);
  Engine::Core::EventManager::instance().publish(event);
}

// The people are no units and nobody counts their wounds. What it looks and sounds like
// is all there is to it.
void strike_the_people(Dead& he, RampagerComponent& rage) {
  constexpr float k_ahead = 0.55F;
  constexpr float k_at_the_neck = 0.72F;
  auto const way = Game::Systems::direction_from_yaw_degrees(he.transform.rotation.y);
  ++rage.blows;
  rage.x = he.transform.position.x + (way.x * k_ahead);
  rage.y = he.transform.position.y;
  rage.z = he.transform.position.z + (way.z * k_ahead);
  auto* shown =
      Engine::Core::get_or_add_component<Engine::Core::RpgContactPresentationComponent>(
          &he.entity);
  if (shown != nullptr) {
    shown->add({.x = rage.x,
                .y = rage.y + k_at_the_neck,
                .z = rage.z,
                .way_x = way.x * 0.9F,
                .way_y = 0.44F,
                .way_z = way.z * 0.9F,
                .height = k_at_the_neck,
                .lifetime = 0.85F,
                .intensity = 1.2F,
                .outcome = Engine::Core::RpgContactOutcome::Damage,
                .matter = Engine::Core::StruckMatter::Flesh});
  }
  cry(Game::Audio::Cue::k_combat_death, rage);
  cry(Game::Audio::Cue::k_arena_panic, rage);
}

// Up there and with his weapon at rest he strikes at whoever sits next to him.
[[nodiscard]] auto is_ready_to_strike(const Dead& he) -> bool {
  auto const* attack = he.world.try_get<Engine::Core::AttackComponent>(he.id());
  return attack != nullptr && attack->time_since_last >= attack->melee_cooldown &&
         Engine::Core::height_over_ground(he.world.registry(), he.id()) >
             k_among_the_people &&
         !he.world.has<Engine::Core::CommanderClimbComponent>(he.id()) &&
         !he.world.has<Engine::Core::StaggerComponent>(he.id());
}

// From one place on the stands to the next, with a blow at every one of them.
void go_for_the_people(Dead& he,
                       RampagerComponent& rage,
                       const std::vector<Stand>& stands) {
  constexpr float k_near_enough = 0.5F;
  auto* how = he.world.try_get<Engine::Core::ScramblerComponent>(he.id());
  if (how == nullptr) {
    how = he.world.emplace<Engine::Core::ScramblerComponent>(he.id());
    if (auto* legs = he.world.try_get<Engine::Core::MovementComponent>(he.id())) {
      legs->stop();
    }
  }
  if (rage.on_the_way_to != rage.blows) {
    rage.on_the_way_to = rage.blows;
    auto const prey = next_prey(stands,
                                place_of(he.transform),
                                (static_cast<std::uint32_t>(he.id()) * 7919U) +
                                    static_cast<std::uint32_t>(rage.blows));
    how->goal_x = prey.x;
    how->goal_z = prey.z;
  }
  how->send_to(how->goal_x, how->goal_z, k_near_enough);
}

// True as long as somebody is left whom he would rather fight.
[[nodiscard]] auto has_a_fight(const Dead& he,
                               int owner,
                               const std::vector<Fighter>& fighters,
                               float within) -> bool {
  auto const& owners = *Game::Session::services_for(he.world).owners;
  auto const at = place_of(he.transform);
  return std::ranges::any_of(fighters, [&](const Fighter& other) {
    return owners.are_enemies(owner, other.owner) &&
           Game::Systems::planar_length(other.at - at) <= within;
  });
}

void lead(Dead& he,
          const std::vector<Fighter>& fighters,
          const std::vector<Stand>& stands,
          float dt) {
  // A man this close is worth more to him than the people.
  constexpr float k_at_arms_length = 2.4F;
  constexpr float k_anywhere = 1000.0F;
  int const owner = he.world.try_get<UnitComponent>(he.id())->owner_id;
  auto* rage = he.world.try_get<RampagerComponent>(he.id());
  auto const* action =
      he.world.try_get<Engine::Core::RpgCommanderActionComponent>(he.id());
  if (CA::running_blow(action) != nullptr) {
    if (rage != nullptr && comes_down(*action)) {
      strike_the_people(he, *rage);
    }
    return;
  }
  bool const hunts = !stands.empty() && !has_a_fight(he, owner, fighters, k_anywhere);
  bool const strikes =
      is_ready_to_strike(he) && !has_a_fight(he, owner, fighters, k_at_arms_length);
  if (!hunts && !strikes) {
    if (rage != nullptr) {
      he.world.remove<RampagerComponent>(he.id());
    }
    return;
  }
  if (rage == nullptr) {
    rage = he.world.emplace<RampagerComponent>(he.id());
    he.world.remove<Engine::Core::AttackTargetComponent>(he.id());
  }
  // Nobody else keeps the time of his blows now.
  if (auto* attack = he.world.try_get<Engine::Core::AttackComponent>(he.id())) {
    attack->time_since_last += dt;
  }
  if (hunts) {
    go_for_the_people(he, *rage, stands);
  }
  if (strikes) {
    Game::Systems::Combat::begin_blow_at_the_people(he.world, he.entity);
  }
}

} // namespace

void RampageSystem::update(Engine::Core::World* world, float delta_time) {
  if (world == nullptr || delta_time <= 0.0F) {
    return;
  }
  if (!Game::Systems::ArenaGates::middle_of_the_sand(*world)) {
    return;
  }
  std::vector<EntityID> dead;
  for (auto [entity, unit, transform] :
       world->entity_view<UnitComponent, TransformComponent>()) {
    if (may_run_amok(*world, entity, unit)) {
      dead.push_back(entity.get_id());
    }
  }
  if (dead.empty()) {
    return;
  }
  auto const alive = fighters(*world);
  auto const stands = stands_of_the_arena(*world);
  for (auto const id : dead) {
    Dead he{*world, *world->get_entity(id), *world->try_get<TransformComponent>(id)};
    lead(he, alive, stands, delta_time);
  }
}

auto the_dead_run_amok(const Engine::Core::World& world) -> bool {
  for (auto [id, rage, unit] :
       world.view<const RampagerComponent, const UnitComponent>()) {
    if (unit.health > 0) {
      return true;
    }
  }
  return false;
}

auto scene_of_the_rampage(const Engine::Core::World& world,
                          const QVector3D& seen_from) -> std::optional<RampageScene> {
  auto const middle = Game::Systems::ArenaGates::middle_of_the_sand(world);
  if (!middle) {
    return std::nullopt;
  }
  constexpr float k_still_on_the_sand = 1000.0F;
  std::optional<RampageScene> scene;
  float nearest = std::numeric_limits<float>::max();
  for (auto [id, rage, unit, transform] : world.view<const RampagerComponent,
                                                     const UnitComponent,
                                                     const TransformComponent>()) {
    auto const& at = transform.position;
    bool const up_there =
        Engine::Core::height_over_ground(world.registry(), id) > k_among_the_people;
    float const off = std::hypot(at.x - seen_from.x(), at.z - seen_from.z()) +
                      (up_there ? 0.0F : k_still_on_the_sand);
    if (unit.health <= 0 || off >= nearest) {
      continue;
    }
    nearest = off;
    scene = RampageScene{
        .place = {at.x, at.y, at.z},
        .up_the_stands =
            QVector3D(at.x - middle->x, 0.0F, at.z - middle->z).normalized()};
  }
  return scene;
}

} // namespace Game::Commander
