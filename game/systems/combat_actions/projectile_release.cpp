#include "projectile_release.h"

#include <qvectornd.h>

#include <algorithm>
#include <cmath>
#include <numbers>

#include "../../core/component_gameplay.h"
#include "../../core/world.h"
#include "../../units/iron_dragon_geometry.h"
#include "../../visuals/team_colors.h"
#include "../combat_rules.h"
#include "../combat_system/arrow_volley.h"
#include "../combat_system/combat_types.h"
#include "../combat_system/combat_utils.h"
#include "../combat_system/structure_combat.h"
#include "../combat_system/target_rules.h"
#include "../formation_combat_geometry.h"
#include "../projectile_system.h"

namespace Game::Systems::CombatActions {

namespace {

[[nodiscard]] auto projectile_color_for_kind(Game::Systems::ProjectileKind kind,
                                             const QVector3D& team_color) -> QVector3D {
  switch (kind) {
  case Game::Systems::ProjectileKind::Fireball:
    return {1.0F, 0.45F, 0.10F};
  case Game::Systems::ProjectileKind::Thunderbolt:
    return {0.55F, 0.75F, 1.0F};
  case Game::Systems::ProjectileKind::CursedArrow:
    return {0.58F, 0.20F, 0.82F};
  case Game::Systems::ProjectileKind::Arrow:
  case Game::Systems::ProjectileKind::Stone:
  default:
    return team_color;
  }
}

[[nodiscard]] auto
projectile_speed_for_kind(Game::Systems::ProjectileKind kind) -> float {
  switch (kind) {
  case Game::Systems::ProjectileKind::Fireball:
    return Game::Systems::Combat::Constants::k_arrow_speed * 0.72F;
  case Game::Systems::ProjectileKind::Thunderbolt:
    return Game::Systems::Combat::Constants::k_arrow_speed * 1.15F;
  case Game::Systems::ProjectileKind::CursedArrow:
    return Game::Systems::Combat::Constants::k_arrow_speed * 0.92F;
  case Game::Systems::ProjectileKind::Arrow:
  case Game::Systems::ProjectileKind::Stone:
  default:
    return Game::Systems::Combat::Constants::k_arrow_speed;
  }
}

[[nodiscard]] auto
resolve_target(Engine::Core::World* world,
               Engine::Core::Entity& attacker,
               Engine::Core::EntityID target_hint_id) -> Engine::Core::Entity* {
  if (world == nullptr || target_hint_id == 0) {
    return nullptr;
  }

  auto const* attacker_unit = attacker.get_component<Engine::Core::UnitComponent>();
  auto* target = world->get_entity(target_hint_id);
  if (attacker_unit == nullptr ||
      !Game::Systems::Combat::may_attack(
          attacker_unit,
          target,
          {.intent = Game::Systems::Combat::EngagementIntent::Ordered,
           .allow_buildings = true})) {
    return nullptr;
  }
  return target;
}

} // namespace

auto release_projectile_for_action(Engine::Core::World* world,
                                   Engine::Core::Entity& attacker,
                                   const CombatActionDefinition& definition,
                                   Engine::Core::EntityID target_hint_id,
                                   int explicit_damage) -> ProjectileReleaseResult {
  ProjectileReleaseResult result;
  if (world == nullptr || !definition.requires_projectile_release) {
    return result;
  }
  result.attempted = true;

  auto* projectile_system = world->get_system<Game::Systems::ProjectileSystem>();
  auto* target = resolve_target(world, attacker, target_hint_id);
  if (projectile_system == nullptr || target == nullptr) {
    return result;
  }

  auto* attacker_transform = attacker.get_component<Engine::Core::TransformComponent>();
  auto* target_transform = target->get_component<Engine::Core::TransformComponent>();
  auto* attacker_unit = attacker.get_component<Engine::Core::UnitComponent>();
  auto* attack = attacker.get_component<Engine::Core::AttackComponent>();
  if (attacker_transform == nullptr || target_transform == nullptr ||
      attacker_unit == nullptr || attack == nullptr) {
    return result;
  }

  QVector3D const attacker_pos(attacker_transform->position.x,
                               attacker_transform->position.y,
                               attacker_transform->position.z);
  QVector3D const target_pos(target_transform->position.x,
                             target_transform->position.y,
                             target_transform->position.z);
  bool const target_is_structure =
      target->has_component<Engine::Core::BuildingComponent>();
  auto const structure_profile =
      Game::Systems::Combat::structure_attack_profile(&attacker);
  QVector3D const aim_point =
      target_is_structure
          ? Game::Systems::Combat::structure_impact_point(
                *target, attacker_pos, 0.0F, structure_profile.impact_height)
          : target_pos;
  QVector3D direction = aim_point - attacker_pos;
  if (direction.lengthSquared() <= 0.000001F) {
    direction = QVector3D(0.0F, 0.0F, 1.0F);
  } else {
    direction.normalize();
  }

  auto const* special_attack =
      attacker.get_component<Engine::Core::SpecialAttackComponent>();
  Game::Systems::ProjectileKind projectile_kind = Game::Systems::ProjectileKind::Arrow;
  float splash_radius = 0.0F;
  float splash_damage_multiplier = 0.6F;
  bool friendly_fire = false;
  if (special_attack != nullptr && special_attack->use_projectile_system) {
    projectile_kind = special_attack->projectile_kind;
    splash_radius = special_attack->splash_radius;
    splash_damage_multiplier = special_attack->splash_damage_multiplier;
    friendly_fire = special_attack->friendly_fire;
  }

  int const damage = Game::Systems::Combat::volley_damage_on_target(
      attacker,
      *target,
      explicit_damage > 0
          ? explicit_damage
          : std::max(
                1,
                static_cast<int>(std::round(
                    static_cast<float>(definition.weapon_family == WeaponFamily::Bow &&
                                               attack->can_ranged
                                           ? attack->damage
                                           : attack->get_current_damage()) *
                    definition.damage.base_multiplier))));
  QVector3D const team_color =
      Game::Visuals::team_colorForOwner(attacker_unit->owner_id);
  bool const dragon_fire =
      attacker_unit->spawn_type == Game::Units::SpawnType::IronDragon &&
      projectile_kind == ProjectileKind::Fireball;
  QVector3D start = attacker_pos + QVector3D(0.0F, 1.15F, 0.0F) +
                    direction * Game::Systems::Combat::Constants::k_arrow_start_offset;
  if (dragon_fire) {
    // Fire leaves the jaws even when the target has run underneath the dragon.
    namespace Dragon = Game::Units::IronDragonGeometry;
    float const yaw =
        attacker_transform->rotation.y * std::numbers::pi_v<float> / 180.0F;
    start = attacker_pos + QVector3D(std::sin(yaw) * Dragon::k_mouth_forward,
                                     Dragon::k_mouth_height,
                                     std::cos(yaw) * Dragon::k_mouth_forward);
  }
  // A dragon commits when it inhales. Infantry may have cleared the marked
  // ground by release, even while the original target is still alive.
  auto const* mark = dragon_fire && special_attack && special_attack->breath_target
                         ? &*special_attack->breath_target
                         : nullptr;
  QVector3D const struck =
      mark != nullptr ? *mark
      : Game::Systems::is_area_spell_kind(projectile_kind)
          ? FormationCombat::man_in_the_middle(*target, target_pos.y())
                .value_or(target_pos)
          : target_pos;
  float const height = Combat::missile_target_height(target, 0.85F);
  float const offset = dragon_fire ? 0.0F : Combat::Constants::k_arrow_target_offset;
  QVector3D end = target_is_structure
                      ? aim_point
                      : struck + QVector3D(0.0F, height, 0.0F) + direction * offset;
  QVector3D meant_for = mark != nullptr ? *mark : target_pos;
  float const speed = projectile_speed_for_kind(projectile_kind);
  if (Game::Systems::is_shieldable_missile(projectile_kind) &&
      CombatRules::uses_rpg_combat_rules(target)) {
    auto const aim = Combat::aim_at_a_man(attacker, *target, speed);
    start = aim.loosed_from;
    end = aim.contact;
    meant_for = aim.stands_at;
  }

  projectile_system->spawn_arrow(start,
                                 end,
                                 projectile_color_for_kind(projectile_kind, team_color),
                                 speed,
                                 false,
                                 projectile_kind,
                                 true,
                                 damage,
                                 attacker.get_id(),
                                 target->get_id(),
                                 splash_radius,
                                 splash_damage_multiplier,
                                 friendly_fire,
                                 Game::Systems::ArrowVisualStyle::Focused,
                                 meant_for,
                                 dragon_fire ? 0.08F : 1.0F,
                                 dragon_fire ? 1.5F : 1.0F);

  result.released = true;
  result.target_id = target->get_id();
  result.damage = damage;
  return result;
}

} // namespace Game::Systems::CombatActions
