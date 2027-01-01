#include "arrow_volley.h"

#include <qvectornd.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../core/component.h"
#include "../../core/duellist.h"
#include "../../units/commander_catalog.h"
#include "../../units/troop_config.h"
#include "../../visuals/team_colors.h"
#include "../combat_actions/combat_action_definition.h"
#include "../combat_rules.h"
#include "../defensive_unit_layout_service.h"
#include "../projectile_system.h"
#include "../rpg_combat_system/rpg_commander_damage.h"
#include "../rpg_combat_system/rpg_targeting.h"
#include "combat_random.h"
#include "combat_types.h"
#include "combat_utils.h"
#include "structure_combat.h"

namespace Game::Systems::Combat {

namespace {

constexpr float k_volley_share_on_hero = 0.45F;

struct VolleyStyle {
  ArrowVisualStyle style = ArrowVisualStyle::Volley;
  float lateral_scale = 1.0F;
  int arrow_count = 1;
};

struct VolleyGeometry {
  QVector3D attacker_pos;
  QVector3D target_pos;
  QVector3D direction;
  QVector3D color;
  std::optional<float> shield_y;
  float airborne_height = 0.0F;
  bool target_is_structure = false;
  StructureAttackProfile structure_profile;
};

auto volley_color(const Engine::Core::UnitComponent* attacker_unit) -> QVector3D {
  return attacker_unit != nullptr
             ? Game::Visuals::team_colorForOwner(attacker_unit->owner_id)
             : QVector3D(0.8F, 0.9F, 1.0F);
}

struct MissileProfile {
  ProjectileKind kind{ProjectileKind::Arrow};
  ArrowVisualStyle style{ArrowVisualStyle::Focused};
  float speed{Constants::k_arrow_speed};
  float arc_scale{1.0F};
};

auto missile_profile(const Engine::Core::Entity& attacker,
                     ArrowVisualStyle style) -> MissileProfile {
  auto const* registry = attacker.registry();
  auto const* unit =
      registry == nullptr
          ? nullptr
          : registry->try_get<Engine::Core::UnitComponent>(attacker.get_id());
  if (unit != nullptr && unit->spawn_type == Game::Units::SpawnType::Slinger) {
    return {ProjectileKind::SlingStone, ArrowVisualStyle::Focused, 18.0F, 0.18F};
  }
  if (unit != nullptr && unit->spawn_type == Game::Units::SpawnType::Velites) {
    return {ProjectileKind::Javelin, ArrowVisualStyle::Javelin, 12.0F, 1.0F};
  }
  return {ProjectileKind::Arrow, style, Constants::k_arrow_speed, 1.0F};
}

// A champion looses at the place his man is walking to. Whoever keeps his step is hit,
// and whoever changes it, or leaps aside as the string goes, is not.
auto where_he_will_be(const Engine::Core::Registry& people,
                      Engine::Core::EntityID man,
                      const QVector3D& from,
                      const QVector3D& stands_at,
                      float missile_speed) -> QVector3D {
  auto const* movement = people.try_get<Engine::Core::MovementComponent>(man);
  auto const* commander = people.try_get<Engine::Core::CommanderComponent>(man);
  if (movement == nullptr || (commander != nullptr && commander->dodge_active)) {
    return stands_at;
  }
  float const flight = (stands_at - from).length() / missile_speed;
  return stands_at + QVector3D(movement->get_vx(), 0.0F, movement->get_vz()) * flight;
}

void spawn_focused_arrow_at_rpg_target(Engine::Core::Entity* attacker,
                                       Engine::Core::Entity* target,
                                       ProjectileSystem* projectile_sys,
                                       const QVector3D& color,
                                       int damage) {
  auto const missile = missile_profile(*attacker, ArrowVisualStyle::Focused);
  auto const aim = aim_at_a_man(*attacker, *target, missile.speed);
  int const landed_damage = volley_damage_on_target(*attacker, *target, damage);
  projectile_sys->spawn_arrow(aim.loosed_from,
                              aim.contact,
                              color,
                              missile.speed,
                              false,
                              missile.kind,
                              true,
                              std::max(1, landed_damage),
                              attacker->get_id(),
                              target->get_id(),
                              0.0F,
                              0.0F,
                              false,
                              missile.style,
                              aim.stands_at,
                              missile.arc_scale);
}

auto crowd_arrow_count(const Engine::Core::Entity* attacker,
                       const Engine::Core::Entity* target,
                       const Engine::Core::UnitComponent* attacker_unit) -> int {
  int arrow_count = 1;
  if (attacker_unit != nullptr) {
    int const troop_size =
        Game::Units::TroopConfig::instance().get_individuals_per_unit(
            attacker_unit->spawn_type);

    int const max_arrows = std::max(2, (troop_size * 2) / 3);

    std::uint32_t const seed =
        static_cast<std::uint32_t>(attacker->get_id() * 2246822519U) ^
        static_cast<std::uint32_t>(target->get_id() * 3266489917U) ^
        static_cast<std::uint32_t>(troop_size * 0x9E37U);
    int const min_arrows = max_arrows / 2;
    int const range = std::max(1, max_arrows - min_arrows + 1);
    arrow_count =
        min_arrows + std::min(range - 1,
                              static_cast<int>(deterministic_unit_roll(seed, 3U) *
                                               static_cast<float>(range)));
  }
  return std::min(arrow_count, Constants::k_max_visual_arrows_per_volley);
}

auto resolve_volley_style(const Engine::Core::Entity* attacker,
                          const Engine::Core::Entity* target,
                          const Engine::Core::UnitComponent* attacker_unit)
    -> VolleyStyle {
  VolleyStyle volley;
  volley.arrow_count = crowd_arrow_count(attacker, target, attacker_unit);
  if (auto const* commander =
          attacker->get_component<Engine::Core::CommanderComponent>();
      commander != nullptr && !commander->fpv_controlled) {
    bool const signature_shot = CombatActions::running_signature(
        attacker->get_component<Engine::Core::RpgCommanderActionComponent>());
    bool const volley_signature =
        signature_shot &&
        commander->signature_move ==
            static_cast<std::uint8_t>(
                Game::Units::CommanderSignatureMove::PointBlankVolley);
    volley.style = signature_shot ? ArrowVisualStyle::CommanderSignature
                                  : ArrowVisualStyle::Commander;
    volley.arrow_count = volley_signature ? 3 : 1;
    volley.lateral_scale = 0.55F;
  }
  return volley;
}

void spawn_volley_arrow(Engine::Core::Entity* attacker,
                        Engine::Core::Entity* target,
                        ProjectileSystem* projectile_sys,
                        const VolleyGeometry& geometry,
                        const VolleyStyle& volley,
                        int index,
                        int damage) {
  QVector3D const& a_pos = geometry.attacker_pos;
  QVector3D const& t_pos = geometry.target_pos;
  QVector3D const& dir = geometry.direction;
  QVector3D const perpendicular(-dir.z(), 0.0F, dir.x());
  QVector3D const up_vector(0.0F, 1.0F, 0.0F);
  int const wave_count = std::max(1, Constants::k_arrow_volley_wave_count);
  int const rank_count =
      std::max(1, (volley.arrow_count + wave_count - 1) / wave_count);
  int const i = index;

  std::uint32_t const spread_seed =
      static_cast<std::uint32_t>(attacker->get_id() * 2246822519U) ^
      static_cast<std::uint32_t>(target->get_id() * 3266489917U) ^
      static_cast<std::uint32_t>((i + 1) * 0x85EBCA6BU);
  float const spread_a = deterministic_range(
      spread_seed, 11U, Constants::k_arrow_spread_min, Constants::k_arrow_spread_max);
  float const spread_b = deterministic_range(
      spread_seed, 12U, Constants::k_arrow_spread_min, Constants::k_arrow_spread_max);
  float const spread_c = deterministic_range(
      spread_seed, 13U, Constants::k_arrow_spread_min, Constants::k_arrow_spread_max);
  int const wave_index = i % wave_count;
  int const rank_index = i / wave_count;
  float const centered_wave =
      static_cast<float>(wave_index) - (static_cast<float>(wave_count - 1) * 0.5F);
  float const centered_rank =
      static_cast<float>(rank_index) - (static_cast<float>(rank_count - 1) * 0.5F);

  float const base_lateral = centered_rank * Constants::k_arrow_volley_rank_spacing;
  float const launch_lateral = (base_lateral + spread_a * 0.60F) * volley.lateral_scale;
  float const target_lateral =
      ((base_lateral * 0.95F) + spread_b * 0.45F) * volley.lateral_scale;
  float const wave_height =
      (1.0F - 0.18F * std::abs(centered_wave)) * Constants::k_arrow_volley_wave_height;
  float const launch_height =
      wave_height +
      std::abs(spread_b) * (Constants::k_arrow_vertical_spread_factor * 0.48F);
  float const target_height =
      (wave_height * 0.5F) +
      std::abs(spread_c) * (Constants::k_arrow_vertical_spread_factor * 0.22F);
  float const wave_depth = centered_wave * Constants::k_arrow_volley_wave_depth;
  float const depth_offset =
      wave_depth + spread_c * (Constants::k_arrow_depth_spread_factor * 0.55F);

  QVector3D const start_offset =
      perpendicular * launch_lateral + up_vector * launch_height;
  QVector3D const end_offset =
      perpendicular * target_lateral + up_vector * target_height + dir * depth_offset;

  QVector3D const start = a_pos +
                          QVector3D(0.0F, Constants::k_arrow_start_height, 0.0F) +
                          dir * Constants::k_arrow_start_offset + start_offset;
  QVector3D end =
      geometry.target_is_structure
          ? structure_impact_point(*target,
                                   a_pos,
                                   target_lateral,
                                   geometry.structure_profile.impact_height +
                                       target_height * 0.35F)
          : t_pos + dir * Constants::k_arrow_target_offset +
                QVector3D(0.0F, Constants::k_arrow_target_offset, 0.0F) + end_offset;

  if (geometry.shield_y) {
    end.setY(*geometry.shield_y);
  } else if (geometry.airborne_height > 0.0F) {
    // Converge on one body instead of scattering across a whole formation.
    end = t_pos + QVector3D(0.0F, geometry.airborne_height, 0.0F) + end_offset * 0.25F;
  }

  bool const damage_carrier = i == volley.arrow_count / 2;
  auto const missile = missile_profile(*attacker, volley.style);
  projectile_sys->spawn_arrow(start,
                              end,
                              geometry.color,
                              missile.speed,
                              false,
                              missile.kind,
                              damage_carrier,
                              damage_carrier ? std::max(1, damage) : 0,
                              attacker->get_id(),
                              target->get_id(),
                              0.0F,
                              0.0F,
                              false,
                              missile.style,
                              t_pos,
                              missile.arc_scale);
}

} // namespace

auto aim_at_a_man(Engine::Core::Entity& archer,
                  Engine::Core::Entity& man,
                  float missile_speed) -> AimAtAMan {
  constexpr float k_bow_hand = 1.18F;
  constexpr float k_chest = 1.25F;
  constexpr float k_near_side = 0.42F;
  auto const& people = *archer.registry();
  auto const place = [&people](const Engine::Core::Entity& entity) {
    auto const* body =
        people.try_get<Engine::Core::TransformComponent>(entity.get_id());
    return body != nullptr
               ? QVector3D(body->position.x, body->position.y, body->position.z)
               : QVector3D();
  };
  auto const bowman =
      Game::Systems::RpgCombat::resolve_damage_carrier(archer, man.get_id());
  auto const struck = Game::Systems::RpgCombat::resolve_soldier_target(
      man, Engine::Core::RpgCommanderTargetComponent::k_no_soldier_slot);
  QVector3D const from = bowman ? bowman->position : place(archer);
  AimAtAMan aim{.stands_at = place(man)};
  if (people.has<Engine::Core::DuellistComponent>(archer.get_id())) {
    aim.stands_at =
        where_he_will_be(people, man.get_id(), from, aim.stands_at, missile_speed);
  }
  QVector3D way = aim.stands_at - from;
  if (way.lengthSquared() <= 1.0e-6F) {
    way = QVector3D(0.0F, 0.0F, 1.0F);
  }
  way.normalize();
  float const bow_hand = k_bow_hand * (bowman ? bowman->scale : 1.0F);
  float const chest = k_chest * (struck ? struck->scale : 1.0F);
  aim.loosed_from =
      from + QVector3D(0.0F, bow_hand, 0.0F) + way * Constants::k_arrow_start_offset;
  aim.contact = aim.stands_at + QVector3D(0.0F, chest, 0.0F) - way * k_near_side;
  return aim;
}

auto volley_damage_on_target(const Engine::Core::Entity& attacker,
                             const Engine::Core::Entity& target,
                             int damage) -> int {
  if (!Game::Systems::CombatRules::uses_rpg_combat_rules(&target) ||
      attacker.has_component<Engine::Core::CommanderComponent>()) {
    return damage;
  }
  return std::max(1,
                  static_cast<int>(std::lround(static_cast<float>(damage) *
                                               k_volley_share_on_hero)));
}

void spawn_rts_arrow_volley(Engine::Core::Entity* attacker,
                            Engine::Core::Entity* target,
                            ProjectileSystem* projectile_sys,
                            int damage) {
  if (projectile_sys == nullptr) {
    return;
  }

  auto* att_t = attacker->get_component<Engine::Core::TransformComponent>();
  auto* tgt_t = target->get_component<Engine::Core::TransformComponent>();
  auto* att_u = attacker->get_component<Engine::Core::UnitComponent>();

  if ((att_t == nullptr) || (tgt_t == nullptr)) {
    return;
  }

  VolleyGeometry geometry;
  geometry.attacker_pos =
      QVector3D(att_t->position.x, att_t->position.y, att_t->position.z);
  geometry.target_pos =
      QVector3D(tgt_t->position.x, tgt_t->position.y, tgt_t->position.z);
  geometry.target_is_structure = is_building(target);
  geometry.color = volley_color(att_u);

  if (Game::Systems::CombatRules::uses_rpg_combat_rules(target)) {
    spawn_focused_arrow_at_rpg_target(
        attacker, target, projectile_sys, geometry.color, damage);
    return;
  }

  geometry.shield_y = DefensiveUnitLayoutService::shield_surface_y(*target);
  geometry.airborne_height = missile_target_height(target, 0.0F);
  geometry.structure_profile = structure_attack_profile(attacker);
  QVector3D const central_aim =
      geometry.target_is_structure
          ? structure_impact_point(*target,
                                   geometry.attacker_pos,
                                   0.0F,
                                   geometry.structure_profile.impact_height)
          : geometry.target_pos;
  geometry.direction = (central_aim - geometry.attacker_pos).normalized();

  VolleyStyle const volley = resolve_volley_style(attacker, target, att_u);
  for (int i = 0; i < volley.arrow_count; ++i) {
    spawn_volley_arrow(attacker, target, projectile_sys, geometry, volley, i, damage);
  }
}

} // namespace Game::Systems::Combat
