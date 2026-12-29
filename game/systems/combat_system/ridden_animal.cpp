#include "ridden_animal.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "../../audio/cue_ids.h"
#include "../../core/component_gameplay.h"
#include "../../core/fighter_cue.h"
#include "../../core/world.h"
#include "../../util/planar_math.h"
#include "../../util/turned_box.h"
#include "../combat_actions/combat_action_definition.h"
#include "../combat_actions/combat_action_events.h"
#include "../combat_rules.h"
#include "../formation_combat_geometry.h"
#include "../rpg_combat_system/rpg_targeting.h"
#include "combat_hit_resolver.h"
#include "combat_utils.h"
#include "damage_processor.h"
#include "target_rules.h"

namespace Game::Systems::Combat {

namespace {

namespace CA = Game::Systems::CombatActions;
using Engine::Core::Mount;
using RpgCombat::SoldierTarget;

// Where the breast of the animal is.
auto front_of(const Mount& mount) -> QVector3D {
  return mount.stands + (mount.ahead() * mount.half_length());
}

// A lone body that has just been knocked over.
auto is_down(const SoldierTarget& foe) -> bool {
  return !foe.has_soldier_slot() &&
         foe.entity->has_component<Engine::Core::StaggerComponent>();
}

// The enemies before an animal, up to this far from its body, that are slighter than
// itself. It leaves alone whoever keeps out of the fight.
auto men_before(Engine::Core::World& world,
                const Engine::Core::Entity& rider,
                const Mount& mount,
                float reach) -> std::vector<SoldierTarget> {
  auto const* unit = rider.get_component<Engine::Core::UnitComponent>();
  auto const body = box_facing({mount.stands.x(), mount.stands.z()},
                               mount.yaw,
                               mount.half_width(),
                               mount.half_length());
  auto men = RpgCombat::nearby_melee_foes(
      world, rider, mount.stands, mount.half_length() + mount.half_width() + reach);
  std::erase_if(men, [&](const SoldierTarget& foe) {
    PlanarPoint const at{foe.position.x(), foe.position.z()};
    return foe.body_radius >= mount.half_width() || is_down(foe) ||
           body.local(at).z <= 0.0F || body.distance_to(at) > foe.body_radius + reach ||
           !may_attack(unit, foe.entity, {.allow_buildings = false});
  });
  return men;
}

void knock_over(Engine::Core::Entity& body) {
  using Tier = Engine::Core::StaggerTier;
  add_or_extend_stagger(
      &body, Engine::Core::stagger_seconds(Tier::Knockdown), Tier::Knockdown);
}

// One of a company falls under it. A body that takes more than a man is thrown over and
// hurt by its weight.
void go_over(Engine::Core::World& world,
             Engine::Core::Entity& rider,
             const Mount& mount,
             const SoldierTarget& foe,
             float pace) {
  auto const& unit = *foe.entity->get_component<Engine::Core::UnitComponent>();
  bool const in_ranks = foe.has_soldier_slot();
  int const a_man = unit.max_health /
                    std::max(1, FormationCombat::resolve_definition(unit).total_count);
  int const damage = in_ranks ? std::max(1, a_man) : mount.build().weight_damage;
  HitManner const manner{
      .contact_point = RpgCombat::hurt_body_contact_point(foe, front_of(mount)),
      .soldier_slot = in_ranks ? std::optional(foe.soldier_slot) : std::nullopt,
      .weapon_speed = pace,
      .reaction = Engine::Core::HitReactionKind::Stagger,
      .direct_attack = true,
      .trampled = true};
  if (!in_ranks) {
    deal_damage(&world, foe.entity, damage, rider.get_id(), manner);
    knock_over(*foe.entity);
    return;
  }
  auto const blow =
      apply_unit_damage(&world, foe.entity, damage, rider.get_id(), manner);
  if (is_infantry_spawn(unit.spawn_type)) {
    // Forwards, and to the side he stands on.
    constexpr float k_aside = 0.8F;
    float const across =
        QVector3D::dotProduct(foe.position - mount.stands, mount.aside());
    auto const way = mount.ahead() + (mount.aside() * std::copysign(k_aside, across));
    launch_new_casualties_along(world,
                                foe.entity->get_id(),
                                way.x(),
                                way.z(),
                                blow.queued_soldier_casualties,
                                pace,
                                mount.build().throws);
  }
}

auto levels_a_spear(const SoldierTarget& foe, const Mount& mount, float pace) -> bool {
  constexpr float k_covers = 0.6F;
  auto const* brace = foe.entity->get_component<Engine::Core::SpearBraceComponent>();
  if (brace == nullptr || !brace->active || pace < brace->min_interrupt_speed) {
    return false;
  }
  auto const [x, z] = direction_from_yaw_degrees(foe.yaw_degrees);
  auto toward = mount.stands - foe.position;
  toward.setY(0.0F);
  return QVector3D::dotProduct({x, 0.0F, z}, toward.normalized()) > k_covers;
}

} // namespace

auto run_down(Engine::Core::World& world,
              Engine::Core::Entity& rider,
              const Mount& mount,
              float pace) -> int {
  constexpr float k_touches = 0.05F;
  auto const& build = mount.build();
  if (pace < build.tramples_from) {
    return 0;
  }
  int men = 0;
  for (auto const& foe : men_before(world, rider, mount, k_touches)) {
    if (build.astride && levels_a_spear(foe, mount, pace)) {
      knock_over(rider);
      break;
    }
    go_over(world, rider, mount, foe, pace);
    ++men;
    pace -= build.pace_per_man;
    if (pace < build.tramples_from) {
      break;
    }
  }
  return men;
}

auto begin_stamp(Engine::Core::World& world, Engine::Core::EntityID elephant) -> bool {
  using Action = Engine::Core::RpgCommanderActionComponent;
  auto* action = Engine::Core::get_or_add_component<Action>(world.get_entity(elephant));
  if (action == nullptr || CA::running_blow(action) != nullptr) {
    return false;
  }
  auto const id = CA::CombatActionId::RtsElephantStomp;
  action->phase = Engine::Core::RpgCommanderActionPhase::Strike;
  action->combat_action_id = static_cast<std::uint8_t>(id);
  action->active_target_id = 0;
  action->active_target_soldier_slot =
      Engine::Core::RpgCommanderTargetComponent::k_no_soldier_slot;
  action->action_duration = CA::find_combat_action_definition(id)->duration_seconds;
  CA::reset_combat_action_event_runtime(*action);
  return true;
}

void land_stamp(Engine::Core::World& world,
                Engine::Core::Entity& rider,
                const Mount& elephant) {
  constexpr float k_reach = 1.3F;
  constexpr std::size_t k_most = 5;
  constexpr float k_throws = 4.5F;
  auto men = men_before(world, rider, elephant, k_reach);
  auto const breast = front_of(elephant);
  std::ranges::stable_sort(men, {}, [&](const SoldierTarget& foe) {
    return RpgCombat::horizontal_distance(breast, foe.position);
  });
  men.resize(std::min(men.size(), k_most));
  for (auto const& foe : men) {
    go_over(world, rider, elephant, foe, k_throws);
  }
}

auto finds_the_animal(const Mount& mount,
                      const Engine::Core::Entity* attacker,
                      const HitManner& manner) -> bool {
  // Planks feel nothing.
  if (mount.build().afloat) {
    return false;
  }
  float const seat = mount.stands.y() + (mount.build().saddle_height * mount.scale);
  if (manner.projectile_multiplier.has_value()) {
    return manner.contact_point && manner.contact_point->y() < seat;
  }
  auto const* unit = attacker != nullptr
                         ? attacker->get_component<Engine::Core::UnitComponent>()
                         : nullptr;
  using Family = Engine::Core::CombatAttackFamily;
  bool const reaches_a_saddle =
      unit == nullptr || Engine::Core::is_on_horseback(*attacker) ||
      Engine::Core::attack_family_of(
          *attacker,
          unit->spawn_type,
          Engine::Core::AttackComponent::CombatMode::Melee) == Family::Spear;
  return !mount.build().astride || !reaches_a_saddle;
}

auto strike_animal(Engine::Core::World& world,
                   const Engine::Core::Entity& rider,
                   const Mount& mount,
                   int damage,
                   Engine::Core::Entity* attacker,
                   const HitManner& manner) -> int {
  auto* animal = world.get_entity(mount.id);
  auto* horse = world.try_get<Engine::Core::SaddleHorseComponent>(mount.id);
  if (horse == nullptr) {
    return apply_unit_damage(&world,
                             animal,
                             damage,
                             attacker != nullptr ? attacker->get_id() : 0,
                             manner)
        .applied_damage;
  }
  int const taken = std::min(horse->health, damage);
  horse->health -= taken;
  Engine::Core::publish_cue(
      rider, Game::Audio::Cue::k_combat_struck, manner.contact_point);
  if (horse->health <= 0) {
    spawn_blood_stain(&world, animal, 0.0F, 0U, manner.contact_point);
    begin_death_sequence(animal, attacker);
  }
  return taken;
}

} // namespace Game::Systems::Combat
