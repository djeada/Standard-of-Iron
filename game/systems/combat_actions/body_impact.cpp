#include "body_impact.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

#include "../../core/component_core.h"
#include "../../core/world.h"
#include "../../core/world_spatial_index.h"
#include "../combat_system/combat_utils.h"
#include "../combat_system/target_rules.h"
#include "../formation_combat_geometry.h"

namespace Game::Systems::CombatActions {

namespace {

struct LocalBodySample {
  Engine::Core::Entity* entity{nullptr};
  QVector3D world_position{0.0F, 0.0F, 0.0F};
  float forward{0.0F};
  float right{0.0F};
  float distance{0.0F};
  float radius{0.0F};
};

[[nodiscard]] auto
make_local_body_sample(Engine::Core::Entity& attacker,
                       Engine::Core::Entity& target) -> LocalBodySample {
  LocalBodySample sample;
  sample.entity = &target;

  auto* attacker_transform = attacker.get_component<Engine::Core::TransformComponent>();
  auto* target_transform = target.get_component<Engine::Core::TransformComponent>();
  if (attacker_transform == nullptr || target_transform == nullptr) {
    sample.entity = nullptr;
    return sample;
  }

  float const yaw =
      attacker_transform->rotation.y * (std::numbers::pi_v<float> / 180.0F);
  QVector3D const forward(std::sin(yaw), 0.0F, std::cos(yaw));
  QVector3D const right(-forward.z(), 0.0F, forward.x());
  QVector3D const origin(attacker_transform->position.x,
                         attacker_transform->position.y,
                         attacker_transform->position.z);
  sample.world_position = QVector3D(target_transform->position.x,
                                    target_transform->position.y,
                                    target_transform->position.z);
  QVector3D const to_target = sample.world_position - origin;
  sample.forward = QVector3D::dotProduct(to_target, forward);
  sample.right = QVector3D::dotProduct(to_target, right);
  sample.distance =
      std::sqrt(sample.forward * sample.forward + sample.right * sample.right);
  sample.radius = Game::Systems::Combat::combat_radius(&target);
  return sample;
}

[[nodiscard]] auto
body_contact_score(Engine::Core::Entity& attacker,
                   const LocalBodySample& sample,
                   const CombatActionDefinition& definition) -> float {
  if (sample.entity == nullptr || !std::isfinite(sample.forward) ||
      !std::isfinite(sample.right) || !std::isfinite(sample.distance)) {
    return std::numeric_limits<float>::infinity();
  }

  // Test the first occupied rank of a wall, including any gaps left by
  // casualties. Squad centres can still be several metres apart.
  if (FormationCombat::holds_spears(*sample.entity) && sample.forward > 0.0F &&
      std::abs(sample.right) <= sample.forward) {
    auto const geometry = FormationCombat::contact_geometry(attacker, *sample.entity);
    if (geometry.uses_formation_slots) {
      float const reach = definition.hit_shape.reach - Combat::combat_radius(&attacker);
      return geometry.surface_gap <= reach
                 ? std::max(0.0F, geometry.surface_gap) + std::abs(sample.right) * 0.35F
                 : std::numeric_limits<float>::infinity();
    }
  }

  float const sample_radius =
      std::isfinite(sample.radius) ? std::max(0.0F, sample.radius) : 0.0F;
  float const target_radius = std::min(sample_radius, definition.hit_shape.radius);
  float const reach = definition.hit_shape.reach + target_radius;
  float const lateral_limit = definition.hit_shape.radius + target_radius;
  if (sample.forward < -target_radius || sample.forward > reach ||
      std::abs(sample.right) > lateral_limit) {
    return std::numeric_limits<float>::infinity();
  }

  return std::max(0.0F, sample.forward) + std::abs(sample.right) * 0.35F;
}

} // namespace

auto find_body_impact_contact(
    Engine::Core::World& world,
    Engine::Core::Entity& attacker,
    const CombatActionDefinition& definition,
    Engine::Core::EntityID target_hint_id,
    std::span<const Engine::Core::EntityID> ignored_target_ids) -> BodyImpactContact {
  BodyImpactContact contact;
  contact.attacker_id = attacker.get_id();

  auto const* attacker_unit = attacker.get_component<Engine::Core::UnitComponent>();
  if (attacker_unit == nullptr || definition.weapon_family != WeaponFamily::Mount) {
    return contact;
  }

  auto const* attacker_transform =
      attacker.get_component<Engine::Core::TransformComponent>();
  float const hit_radius = std::max(0.0F, definition.hit_shape.radius);
  float const max_forward =
      std::max(definition.hit_shape.reach + hit_radius, hit_radius);
  float const max_lateral = 2.0F * hit_radius;
  float const reach_squared = (max_forward * max_forward) + (max_lateral * max_lateral);

  auto consider = [&](Engine::Core::Entity* candidate,
                      float& best_score,
                      BodyImpactContact& best_contact) {
    if (candidate == nullptr || candidate == &attacker ||
        Combat::is_airborne(candidate)) {
      return;
    }
    if (attacker_transform != nullptr) {
      auto const* candidate_transform =
          candidate->get_component<Engine::Core::TransformComponent>();
      if (candidate_transform == nullptr) {
        return;
      }
      float const dx = candidate_transform->position.x - attacker_transform->position.x;
      float const dz = candidate_transform->position.z - attacker_transform->position.z;
      if ((dx * dx) + (dz * dz) > reach_squared * 1.0001F + 1.0e-4F &&
          !FormationCombat::holds_spears(*candidate)) {
        return;
      }
    }
    if (!Game::Systems::Combat::may_attack(
            attacker_unit,
            candidate,
            {.intent = Game::Systems::Combat::EngagementIntent::Ordered,
             .allow_buildings = false})) {
      return;
    }
    if (std::find(ignored_target_ids.begin(),
                  ignored_target_ids.end(),
                  candidate->get_id()) != ignored_target_ids.end()) {
      return;
    }

    auto const sample = make_local_body_sample(attacker, *candidate);
    float const score = body_contact_score(attacker, sample, definition);
    if (!std::isfinite(score) || score >= best_score) {
      return;
    }

    best_score = score;
    best_contact.target_id = candidate->get_id();
    best_contact.contact_point = sample.world_position;
    best_contact.distance = sample.distance;
    best_contact.local_forward = sample.forward;
    best_contact.local_right = sample.right;
  };

  float best_score = std::numeric_limits<float>::infinity();
  if (target_hint_id != 0) {
    consider(world.get_entity(target_hint_id), best_score, contact);
    if (contact.target_id != 0) {
      return contact;
    }
  }

  if (attacker_transform == nullptr) {
    for (auto [candidate, candidate_unit] :
         world.entity_view<Engine::Core::UnitComponent>()) {
      (void)candidate_unit;
      consider(&candidate, best_score, contact);
    }
    return contact;
  }

  // Only bodies within reach can be struck, so ask the tick's spatial index
  // rather than every unit in the world (a city map has thousands of homes).
  // The index holds positions from the start of the tick; the slack covers
  // what anyone can move since, and `consider` still measures the live
  // transforms, so the bodies examined and the one chosen are the same.
  constexpr float k_index_slack = 4.0F;
  auto& index = world.spatial_index();
  index.refresh(world);
  index.for_each_in_radius(attacker_transform->position.x,
                           attacker_transform->position.z,
                           std::sqrt(reach_squared) + k_index_slack,
                           [&](const Engine::Core::WorldSpatialIndex::Entry& entry) {
                             consider(world.get_entity(entry.id), best_score, contact);
                           });

  return contact;
}

} // namespace Game::Systems::CombatActions
