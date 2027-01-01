#include "rpg_bow_aim.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "../../core/ambient_session.h"
#include "../../core/component_gameplay.h"
#include "../../core/own_feet.h"
#include "../../core/world.h"
#include "../../map/terrain_service.h"
#include "../building_line_of_sight.h"
#include "../camera_obstruction.h"
#include "../combat_system/combat_utils.h"
#include "../combat_system/target_rules.h"
#include "../navigation/gate_service.h"
#include "../rigid_bodies.h"
#include "rpg_bow_draw.h"

namespace Game::Systems::RpgCombat {

namespace {

constexpr float k_degrees_to_radians = std::numbers::pi_v<float> / 180.0F;

constexpr float k_terrain_probe_step = 0.75F;
constexpr int k_terrain_refine_steps = 6;

auto bow_feet(const Engine::Core::Entity& commander,
              const Engine::Core::TransformComponent& transform) -> float {
  auto const* registry = commander.registry();
  auto const own = registry != nullptr
                       ? Engine::Core::own_feet(*registry, commander.get_id())
                       : std::nullopt;
  return transform.position.y + own.value_or(0.0F);
}

// Who aims for himself shoots over whatever is lower than the line of his arrow.
auto bow_cover(const Engine::Core::World& world,
               const Engine::Core::Entity& commander) -> CameraObstructionField {
  auto const& services = Game::Session::services_for(world);
  if (!Engine::Core::own_feet(world.registry(), commander.get_id())) {
    return {.buildings = services.building_collision};
  }
  return {.buildings = services.building_collision,
          .terrain = services.terrain,
          .shut_gates = GateService::blockers()};
}

auto arrow_clear_fraction(const CameraObstructionField& cover,
                          const QVector3D& from,
                          const QVector3D& to) -> float {
  if (cover.terrain == nullptr) {
    return first_building_intersection_fraction(*cover.buildings, from, to);
  }
  return building_clear_fraction(cover, from, to);
}

[[nodiscard]] auto
view_direction(const Engine::Core::RpgCommanderAimComponent& aim) -> QVector3D {
  if (aim.camera_forward_valid) {

    QVector3D const forward(
        aim.camera_forward_x, aim.camera_forward_y, aim.camera_forward_z);
    if (forward.lengthSquared() > 1.0e-6F) {
      return forward.normalized();
    }
  }
  float const yaw = aim.view_yaw_degrees * k_degrees_to_radians;
  float const pitch = aim.view_pitch_degrees * k_degrees_to_radians;
  float const pitch_cos = std::cos(pitch);
  return QVector3D(
             std::sin(yaw) * pitch_cos, std::sin(pitch), std::cos(yaw) * pitch_cos)
      .normalized();
}

[[nodiscard]] auto hash_to_unit(std::uint32_t seed) -> float {
  std::uint32_t value = seed * 0x9e3779b9U;
  value ^= value >> 16U;
  value *= 0x7feb352dU;
  value ^= value >> 15U;
  value *= 0x846ca68bU;
  value ^= value >> 16U;
  return static_cast<float>(value & 0xffffffU) / 16777215.0F;
}

[[nodiscard]] auto ray_cylinder_distance(const AimRay& ray,
                                         const QVector3D& base,
                                         float radius,
                                         float height,
                                         float max_distance) -> std::optional<float> {
  float const dx = ray.direction.x();
  float const dz = ray.direction.z();
  float const ox = ray.origin.x() - base.x();
  float const oz = ray.origin.z() - base.z();

  // Intersect the horizontal disc and vertical interval. A steep shot
  // can enter through the top without ever crossing a side at body height.
  float entry = 0.0F;
  float exit = max_distance;
  float const a = dx * dx + dz * dz;
  float const c = ox * ox + oz * oz - radius * radius;
  if (a > 1.0e-8F) {
    float const b = ox * dx + oz * dz;
    float const discriminant = b * b - a * c;
    if (discriminant < 0.0F) {
      return std::nullopt;
    }
    float const root = std::sqrt(discriminant);
    entry = std::max(entry, (-b - root) / a);
    exit = std::min(exit, (-b + root) / a);
  } else if (c > 0.0F) {
    return std::nullopt;
  }
  float const y = ray.origin.y() - base.y();
  float const dy = ray.direction.y();
  if (std::abs(dy) > 1.0e-6F) {
    float const bottom = -y / dy;
    float const top = (height - y) / dy;
    entry = std::max(entry, std::min(bottom, top));
    exit = std::min(exit, std::max(bottom, top));
  } else if (y < 0.0F || y > height) {
    return std::nullopt;
  }
  return entry <= exit ? std::optional<float>(entry) : std::nullopt;
}

[[nodiscard]] auto terrain_distance_along(const Engine::Core::World& world,
                                          const AimRay& ray,
                                          float max_distance) -> std::optional<float> {
  auto const& terrain = *Game::Session::services_for(world).terrain;
  if (!terrain.is_initialized()) {
    return std::nullopt;
  }

  auto height_above_ground = [&](float distance) {
    QVector3D const point = ray.origin + (ray.direction * distance);
    return point.y() - terrain.get_terrain_height(point.x(), point.z());
  };

  if (height_above_ground(0.0F) <= 0.0F) {
    return 0.0F;
  }

  float previous = 0.0F;
  while (previous < max_distance) {
    float const distance = std::min(previous + k_terrain_probe_step, max_distance);
    if (height_above_ground(distance) > 0.0F) {
      previous = distance;
      continue;
    }
    float low = previous;
    float high = distance;
    for (int step = 0; step < k_terrain_refine_steps; ++step) {
      float const mid = 0.5F * (low + high);
      if (height_above_ground(mid) > 0.0F) {
        low = mid;
      } else {
        high = mid;
      }
    }
    return high;
  }
  return std::nullopt;
}

} // namespace

auto default_weapon_stance(const Engine::Core::Entity& commander)
    -> Engine::Core::FpvWeaponStance {
  auto const* attack = commander.get_component<Engine::Core::AttackComponent>();
  auto const* unit = commander.get_component<Engine::Core::UnitComponent>();
  if (attack == nullptr || unit == nullptr || !attack->can_ranged) {
    return Engine::Core::FpvWeaponStance::Melee;
  }
  if (Engine::Core::resolve_combat_attack_family(
          unit->spawn_type, Engine::Core::AttackComponent::CombatMode::Ranged) !=
      Engine::Core::CombatAttackFamily::Bow) {
    return Engine::Core::FpvWeaponStance::Melee;
  }
  if (!attack->can_melee || attack->damage >= attack->melee_damage) {
    return Engine::Core::FpvWeaponStance::Bow;
  }
  return Engine::Core::FpvWeaponStance::Melee;
}

auto sync_commander_aim(Engine::Core::Entity& commander, const FpvAimInput& input)
    -> Engine::Core::RpgCommanderAimComponent* {
  auto* aim =
      Engine::Core::get_or_add_component<Engine::Core::RpgCommanderAimComponent>(
          &commander);
  if (aim == nullptr) {
    return nullptr;
  }
  if (!aim->stance_resolved) {
    aim->stance = default_weapon_stance(commander);
    aim->stance_resolved = true;
  }
  aim->view_yaw_degrees = input.view_yaw_degrees;
  aim->view_pitch_degrees = input.view_pitch_degrees;
  aim->move_speed = input.move_speed;
  aim->running = input.running;
  aim->draw_held = input.primary_held;
  aim->camera_origin_x = input.camera_origin.x();
  aim->camera_origin_y = input.camera_origin.y();
  aim->camera_origin_z = input.camera_origin.z();
  aim->camera_origin_valid = input.camera_origin_valid;
  aim->camera_forward_x = input.camera_forward.x();
  aim->camera_forward_y = input.camera_forward.y();
  aim->camera_forward_z = input.camera_forward.z();
  aim->camera_forward_valid = input.camera_forward_valid;
  aim->camera_fov_degrees = input.camera_fov_degrees;
  if (!input.primary_held) {
    aim->relaxed_from_overhold = false;
  }
  return aim;
}

auto toggle_weapon_stance(Engine::Core::Entity& commander) -> bool {
  auto const* attack = commander.get_component<Engine::Core::AttackComponent>();
  auto* aim = commander.get_component<Engine::Core::RpgCommanderAimComponent>();
  if (aim == nullptr || attack == nullptr || !attack->can_ranged ||
      !attack->can_melee) {
    return false;
  }
  if (default_weapon_stance(commander) == Engine::Core::FpvWeaponStance::Melee &&
      aim->stance == Engine::Core::FpvWeaponStance::Melee) {

    auto const* unit = commander.get_component<Engine::Core::UnitComponent>();
    if (unit != nullptr && Engine::Core::attack_family_of(
                               commander,
                               unit->spawn_type,
                               Engine::Core::AttackComponent::CombatMode::Ranged) !=
                               Engine::Core::CombatAttackFamily::Bow) {
      return false;
    }
  }
  aim->stance = aim->stance == Engine::Core::FpvWeaponStance::Bow
                    ? Engine::Core::FpvWeaponStance::Melee
                    : Engine::Core::FpvWeaponStance::Bow;
  aim->stance_resolved = true;
  if (auto* data = commander.get_component<Engine::Core::CommanderComponent>()) {
    data->break_combo();
  }
  clear_bow_draw(*aim);
  return true;
}

auto crosshair_ray(const Engine::Core::Entity& commander,
                   const Engine::Core::RpgCommanderAimComponent& aim) -> AimRay {
  AimRay ray;
  ray.direction = view_direction(aim);

  if (aim.camera_origin_valid) {
    ray.origin =
        QVector3D(aim.camera_origin_x, aim.camera_origin_y, aim.camera_origin_z);
    return ray;
  }
  auto const* transform = commander.get_component<Engine::Core::TransformComponent>();
  if (transform != nullptr) {
    ray.origin = QVector3D(transform->position.x,
                           bow_feet(commander, *transform) + aim.eye_height,
                           transform->position.z);
  }
  return ray;
}

auto bow_muzzle(const Engine::Core::Entity& commander,
                const Engine::Core::RpgCommanderAimComponent& aim) -> QVector3D {
  auto const* transform = commander.get_component<Engine::Core::TransformComponent>();
  if (transform == nullptr) {
    return {};
  }
  float const yaw = aim.view_yaw_degrees * k_degrees_to_radians;
  QVector3D const forward(std::sin(yaw), 0.0F, std::cos(yaw));
  QVector3D const right(-forward.z(), 0.0F, forward.x());

  // Pitch the arrow rest about the same spine/chest pivot as the drawn bow.
  constexpr float k_pivot_height = 1.16F;
  constexpr float rise = k_bow_hand_height - k_pivot_height;
  float const pitch = bow_pitch_degrees(aim) * k_degrees_to_radians;
  float const height =
      k_pivot_height + rise * std::cos(pitch) + k_bow_hand_forward * std::sin(pitch);
  float const reach = k_bow_hand_forward * std::cos(pitch) - rise * std::sin(pitch);
  float const drawn = std::max(0.05F, transform->scale.y);
  return QVector3D(transform->position.x,
                   bow_feet(commander, *transform) + height * drawn,
                   transform->position.z) +
         ((forward * reach) - (right * k_bow_hand_lateral)) * drawn;
}

auto commander_aim_ray(const Engine::Core::Entity& commander,
                       const Engine::Core::RpgCommanderAimComponent& aim) -> AimRay {

  AimRay ray = crosshair_ray(commander, aim);
  auto const* transform = commander.get_component<Engine::Core::TransformComponent>();
  if (transform == nullptr) {
    return ray;
  }

  QVector3D const eye(transform->position.x,
                      bow_feet(commander, *transform) + aim.eye_height,
                      transform->position.z);
  float const advance = QVector3D::dotProduct(eye - ray.origin, ray.direction);
  if (advance > 0.0F) {
    ray.origin += ray.direction * advance;
  }
  return ray;
}

auto raycast_enemy_bodies(Engine::Core::World& world,
                          Engine::Core::Entity& commander,
                          const AimRay& ray,
                          float max_range,
                          float forgiveness) -> std::optional<AimHit> {
  auto const* commander_unit = commander.get_component<Engine::Core::UnitComponent>();
  if (commander_unit == nullptr || max_range <= 0.0F) {
    return std::nullopt;
  }

  auto const cover = bow_cover(world, commander);
  std::optional<AimHit> best;
  auto& spatial = world.spatial_index();
  spatial.refresh(world);
  float const half_range = 0.5F * max_range;
  auto const centre = ray.origin + ray.direction * half_range;
  spatial.for_each_in_radius(
      centre.x(),
      centre.z(),
      half_range + k_formation_reach,
      [&](const Engine::Core::WorldSpatialIndex::Entry& entry) {
        if (entry.id == commander.get_id() || entry.health <= 0) {
          return;
        }
        auto* candidate = world.get_entity(entry.id);
        if (candidate == nullptr ||
            !Game::Systems::Combat::may_attack(
                commander_unit,
                candidate,
                {.intent = Game::Systems::Combat::EngagementIntent::Ordered,
                 .allow_buildings = false})) {
          return;
        }

        for (auto const& target : live_soldier_targets(*candidate)) {
          auto const distance = ray_cylinder_distance(ray,
                                                      target.position,
                                                      target.body_radius + forgiveness,
                                                      k_aim_body_height * target.scale,
                                                      max_range);
          if (!distance.has_value()) {
            continue;
          }
          if (best.has_value() && best->distance <= *distance) {
            continue;
          }
          QVector3D const point = ray.origin + (ray.direction * *distance);
          if (building_clear_fraction(cover, ray.origin, point) < 1.0F ||
              first_rigid_body_intersection_fraction(
                  &world, ray.origin, point, 0.0F, target.entity_id) < 1.0F) {
            continue;
          }
          best = AimHit{.entity_id = target.entity_id,
                        .soldier_slot = target.soldier_slot,
                        .point = point,
                        .distance = *distance};
        }
      });
  return best;
}

auto scatter_ray(const AimRay& ray,
                 float spread_degrees,
                 std::uint32_t seed) -> AimRay {
  if (spread_degrees <= 0.0F) {
    return ray;
  }

  float const angle = hash_to_unit(seed) * 2.0F * std::numbers::pi_v<float>;

  float const magnitude = std::sqrt(hash_to_unit(seed ^ 0x5bf03635U)) * spread_degrees *
                          k_degrees_to_radians;

  QVector3D const world_up(0.0F, 1.0F, 0.0F);
  QVector3D right = QVector3D::crossProduct(ray.direction, world_up);
  if (right.lengthSquared() <= 1.0e-6F) {
    right = QVector3D(1.0F, 0.0F, 0.0F);
  }
  right.normalize();
  QVector3D const up = QVector3D::crossProduct(right, ray.direction).normalized();

  QVector3D const offset =
      (right * std::cos(angle) + up * std::sin(angle)) * std::tan(magnitude);
  return AimRay{.origin = ray.origin,
                .direction = (ray.direction + offset).normalized()};
}

auto resolve_bow_shot(Engine::Core::World& world,
                      Engine::Core::Entity& commander,
                      const Engine::Core::RpgCommanderAimComponent& aim,
                      const AimRay& sight,
                      float max_range) -> BowShot {
  BowShot shot;
  max_range = std::max(1.0F, max_range);

  constexpr float k_shot_forgiveness = 0.04F;
  auto const cover = bow_cover(world, commander);
  float travel = max_range;
  if (auto const hit = raycast_enemy_bodies(
          world, commander, sight, max_range, k_shot_forgiveness)) {
    shot.hit = *hit;
    shot.hit_body = true;
    travel = hit->distance;
  } else {
    const auto end = sight.origin + sight.direction * travel;
    const float wall = arrow_clear_fraction(cover, sight.origin, end);
    const float wagon =
        first_rigid_body_intersection_fraction(&world, sight.origin, end, 0.0F);
    travel *= std::min(wall, wagon);
  }

  if (auto const ground = terrain_distance_along(world, sight, travel)) {
    travel = *ground;
    shot.hit_body = false;
    shot.hit = {};
  }
  shot.impact = sight.origin + (sight.direction * std::max(travel, 0.25F));

  shot.start = bow_muzzle(commander, aim);
  float muzzle_clear =
      std::min(arrow_clear_fraction(cover, shot.start, shot.impact),
               first_rigid_body_intersection_fraction(
                   &world, shot.start, shot.impact, 0.0F, shot.hit.entity_id));
  auto const flight = shot.impact - shot.start;
  float const length = flight.length();
  if (length > 0.001F) {
    if (auto const ground =
            terrain_distance_along(world, {shot.start, flight / length}, length)) {
      muzzle_clear = std::min(muzzle_clear, *ground / length);
    }
  }
  if (muzzle_clear < 1.0F) {
    shot.impact = shot.start + (shot.impact - shot.start) * muzzle_clear;
    shot.hit_body = false;
    shot.hit = {};
  }
  shot.end = shot.impact;
  return shot;
}

} // namespace Game::Systems::RpgCombat
