#include "rigid_bodies.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "animation/death_pose_manifest.h"
#include "game/core/component.h"
#include "game/core/world.h"
#include "game/systems/render_effects_frame.h"
#include "game/units/rigid_body.h"
#include "game/util/planar_math.h"

namespace Game::Systems {

namespace {

constexpr float k_query_padding = 3.4F;
constexpr float k_skin = 0.015F;
constexpr int k_depenetration_passes = 4;
// Walking straight into a face leaves no motion along it to slide with; below
// this share of the step the body slips round the nearer end of the face at
// this share of its speed, as a person steps round a cart in his way.
constexpr float k_head_on_tangent_share = 0.2F;
constexpr float k_head_on_slip_share = 0.75F;

auto is_live_body(const Engine::Core::World& world,
                  Engine::Core::EntityID id,
                  const Engine::Core::UnitComponent& unit) -> bool {
  return unit.health > 0 && !world.has<Engine::Core::PendingRemovalComponent>(id);
}

struct LocalPoint {
  float x{0.0F};
  float z{0.0F};
};

auto to_local(const RigidBodyBox& box, const QVector3D& point) -> LocalPoint {
  float const offset_x = point.x() - box.x;
  float const offset_z = point.z() - box.z;
  return {.x = (box.cosine * offset_x) + (box.sine * offset_z),
          .z = (-box.sine * offset_x) + (box.cosine * offset_z)};
}

auto to_local_delta(const RigidBodyBox& box, const QVector3D& delta) -> LocalPoint {
  return {.x = (box.cosine * delta.x()) + (box.sine * delta.z()),
          .z = (-box.sine * delta.x()) + (box.cosine * delta.z())};
}

// Fraction of start->end at which a body of `radius` enters the box below its
// top, or 1 when it never does. `ignore_height` treats the box as endless.
auto entry_fraction(const RigidBodyBox& box,
                    const QVector3D& start,
                    const QVector3D& end,
                    float radius,
                    bool ignore_height = false) -> float {
  QVector3D const delta = end - start;
  LocalPoint const origin = to_local(box, start);
  LocalPoint const step = to_local_delta(box, delta);
  auto const span = segment_box_span(
      origin.x, origin.z, step.x, step.z, box.half_x + radius, box.half_z + radius);
  if (!span.has_value()) {
    return 1.0F;
  }
  float t_enter = span->enter;
  float t_exit = span->exit;
  if (!ignore_height) {
    constexpr float k_epsilon = 1.0e-5F;
    if (std::abs(delta.y()) > k_epsilon) {
      float const t_top = (box.top_y - start.y()) / delta.y();
      if (delta.y() > 0.0F) {
        t_exit = std::min(t_exit, t_top);
      } else {
        t_enter = std::max(t_enter, t_top);
      }
    } else if (start.y() > box.top_y) {
      return 1.0F;
    }
  }
  if (t_enter > t_exit || t_enter > 1.0F || t_exit < 0.0F) {
    return 1.0F;
  }
  return std::clamp(t_enter, 0.0F, 1.0F);
}

auto standing_body_box(Engine::Core::EntityID id,
                       const Game::Units::RigidBodyShape& shape,
                       const Engine::Core::TransformComponent& transform,
                       float scale) -> RigidBodyBox {
  float const yaw = transform.rotation.y * (std::numbers::pi_v<float> / 180.0F);
  float const cosine = std::cos(yaw);
  float const sine = std::sin(yaw);
  return {.id = id,
          .x = transform.position.x + (sine * shape.center_ahead * scale),
          .z = transform.position.z + (cosine * shape.center_ahead * scale),
          .cosine = cosine,
          .sine = -sine,
          .half_x = shape.half_width * scale,
          .half_z = shape.half_length * scale,
          .top_y = transform.position.y + (shape.height * scale)};
}

// An elephant's carcass, from the moment it tips until it starts to sink. The box
// grows as the body comes down, so a man beneath it is shoved clear.
auto fallen_body_box(const Engine::Core::World& world,
                     Engine::Core::EntityID id) -> std::optional<RigidBodyBox> {
  using Engine::Core::DeathSequenceState;
  auto const* death = world.try_get<Engine::Core::DeathAnimationComponent>(id);
  auto const* unit = world.try_get<Engine::Core::UnitComponent>(id);
  auto const* transform = world.try_get<Engine::Core::TransformComponent>(id);
  if (death == nullptr || unit == nullptr || transform == nullptr ||
      death->state == DeathSequenceState::Sinking) {
    return std::nullopt;
  }
  auto const shape = Game::Units::fallen_body_shape(unit->spawn_type);
  float const down =
      death->state == DeathSequenceState::Dying
          ? Animation::elephant_collapse_share(death->state_time /
                                               std::max(0.01F, death->state_duration))
          : 1.0F;
  if (!shape.has_value() || down <= 0.0F) {
    return std::nullopt;
  }
  float const yaw = transform->rotation.y * (std::numbers::pi_v<float> / 180.0F);
  float const cosine = std::cos(yaw);
  float const sine = std::sin(yaw);
  float const scale = transform->scale.x;
  float const ahead = shape->ahead * scale;
  float const aside = shape->aside * scale;
  return RigidBodyBox{.id = id,
                      .x = transform->position.x + (sine * ahead) + (cosine * aside),
                      .z = transform->position.z + (cosine * ahead) - (sine * aside),
                      .cosine = cosine,
                      .sine = -sine,
                      .half_x = shape->half_width * scale * down,
                      .half_z = shape->half_length * scale * down,
                      .top_y = transform->position.y + (shape->height * scale)};
}

// The boulders stacked over a ramp, as they are drawn: up to three abreast and
// the rest on top of them. Gone once they have been sent down.
auto boulder_stack_box(const RockfallCacheView& stack) -> RigidBodyBox {
  constexpr int k_abreast = 3;
  constexpr float k_spacing = 1.9F;
  int const bottom = std::min(stack.boulders_left, k_abreast);
  float const r = stack.boulder_radius;
  return {.x = stack.position.x(),
          .z = stack.position.z(),
          .cosine = stack.downhill.z(),
          .sine = -stack.downhill.x(),
          .half_x = r * ((k_spacing * 0.5F * static_cast<float>(bottom - 1)) + 1.0F),
          .half_z = r * 1.1F,
          .top_y = stack.position.y() +
                   (r * (stack.boulders_left > k_abreast ? 3.2F : 1.8F))};
}

} // namespace

auto rigid_bodies_near(const Engine::Core::World* world,
                       const QVector3D& start,
                       const QVector3D& end,
                       float radius,
                       Engine::Core::EntityID ignore) -> std::vector<RigidBodyBox> {
  std::vector<RigidBodyBox> boxes;
  if (world == nullptr) {
    return boxes;
  }
  QVector3D const center = (start + end) * 0.5F;
  float const reach = std::hypot(end.x() - start.x(), end.z() - start.z()) * 0.5F +
                      k_query_padding + radius;
  world->spatial_index().for_each_in_radius(
      center.x(),
      center.z(),
      reach,
      [&](const Engine::Core::WorldSpatialIndex::Entry& entry) {
        if (entry.id == ignore) {
          return;
        }
        auto const* unit = world->try_get<Engine::Core::UnitComponent>(entry.id);
        if (unit == nullptr || !is_live_body(*world, entry.id, *unit)) {
          return;
        }
        auto const shape = Game::Units::rigid_body_shape(unit->spawn_type);
        auto const* transform =
            world->try_get<Engine::Core::TransformComponent>(entry.id);
        if (!shape.has_value() || transform == nullptr) {
          return;
        }
        boxes.push_back(standing_body_box(entry.id, *shape, *transform, 1.0F));
      });
  return boxes;
}

auto solid_bodies_near(const Engine::Core::World* world,
                       const QVector3D& start,
                       const QVector3D& end,
                       float radius,
                       Engine::Core::EntityID ignore) -> std::vector<RigidBodyBox> {
  auto boxes = rigid_bodies_near(world, start, end, radius, ignore);
  if (world == nullptr) {
    return boxes;
  }
  QVector3D const center = (start + end) * 0.5F;
  float const reach = std::hypot(end.x() - start.x(), end.z() - start.z()) * 0.5F +
                      k_query_padding + radius;
  world->spatial_index().for_each_in_radius(
      center.x(),
      center.z(),
      reach,
      [&](const Engine::Core::WorldSpatialIndex::Entry& entry) {
        if (entry.id == ignore) {
          return;
        }
        if (entry.health > 0) {
          auto const* unit = world->try_get<Engine::Core::UnitComponent>(entry.id);
          auto const* transform =
              world->try_get<Engine::Core::TransformComponent>(entry.id);
          if (unit == nullptr || transform == nullptr ||
              !is_live_body(*world, entry.id, *unit)) {
            return;
          }
          if (auto const engine = Game::Units::engine_body_shape(unit->spawn_type)) {
            boxes.push_back(
                standing_body_box(entry.id, *engine, *transform, transform->scale.x));
          }
          return;
        }
        if (auto const carcass = fallen_body_box(*world, entry.id)) {
          boxes.push_back(*carcass);
        }
      });
  for (auto const& stack : world->render_effects_frame().rockfall_caches) {
    if (std::hypot(stack.position.x() - center.x(), stack.position.z() - center.z()) <=
        reach) {
      boxes.push_back(boulder_stack_box(stack));
    }
  }
  return boxes;
}

auto any_rigid_bodies(const Engine::Core::World& world) -> bool {
  for (auto [id, unit] : world.view<const Engine::Core::UnitComponent>()) {
    if (Game::Units::rigid_body_shape(unit.spawn_type).has_value() &&
        is_live_body(world, id, unit)) {
      return true;
    }
  }
  return false;
}

auto first_rigid_body_intersection_fraction(const Engine::Core::World* world,
                                            const QVector3D& start,
                                            const QVector3D& end,
                                            float radius,
                                            Engine::Core::EntityID ignore) -> float {
  float clear = 1.0F;
  for (auto const& box : solid_bodies_near(world, start, end, radius, ignore)) {
    clear = std::min(clear, entry_fraction(box, start, end, radius));
  }
  return clear;
}

namespace {

void push_out_of_boxes(const std::vector<RigidBodyBox>& boxes,
                       float radius,
                       QVector3D& resolved) {
  for (auto const& box : boxes) {
    LocalPoint local = to_local(box, resolved);
    float const half_x = box.half_x + radius;
    float const half_z = box.half_z + radius;
    if (resolved.y() > box.top_y || std::abs(local.x) >= half_x ||
        std::abs(local.z) >= half_z) {
      continue;
    }
    if (half_x - std::abs(local.x) <= half_z - std::abs(local.z)) {
      local.x = local.x >= 0.0F ? half_x : -half_x;
    } else {
      local.z = local.z >= 0.0F ? half_z : -half_z;
    }
    resolved.setX(box.x + (box.cosine * local.x) - (box.sine * local.z));
    resolved.setZ(box.z + (box.sine * local.x) + (box.cosine * local.z));
  }
}

} // namespace

auto depenetrate_rigid_bodies(const Engine::Core::World* world,
                              const QVector3D& point,
                              float radius) -> QVector3D {
  QVector3D resolved = point;
  for (int pass = 0; pass < k_depenetration_passes; ++pass) {
    QVector3D const before = resolved;
    push_out_of_boxes(
        solid_bodies_near(world, resolved, resolved, radius), radius, resolved);
    if ((resolved - before).lengthSquared() <= 1.0e-8F) {
      break;
    }
  }
  return resolved;
}

auto depenetrate_rigid_bodies(const std::vector<RigidBodyBox>& boxes,
                              const QVector3D& point,
                              float radius) -> QVector3D {
  QVector3D resolved = point;
  for (int pass = 0; pass < k_depenetration_passes; ++pass) {
    QVector3D const before = resolved;
    push_out_of_boxes(boxes, radius, resolved);
    if ((resolved - before).lengthSquared() <= 1.0e-8F) {
      break;
    }
  }
  return resolved;
}

auto rigid_body_clear_fraction(const std::vector<RigidBodyBox>& boxes,
                               const QVector3D& start,
                               const QVector3D& end,
                               float radius) -> float {
  float clear = 1.0F;
  for (auto const& box : boxes) {
    clear = std::min(clear, entry_fraction(box, start, end, radius));
  }
  return clear;
}

auto slide_along_rigid_bodies(const std::vector<RigidBodyBox>& boxes,
                              const QVector3D& from,
                              const QVector3D& to,
                              float radius) -> QVector3D {
  // Touching a body costs him no motion along it: he is set clear of it first
  // and takes his step from there.
  QVector3D const start = depenetrate_rigid_bodies(boxes, from, radius + k_skin);
  QVector3D const motion = to - from;
  float const distance = std::hypot(motion.x(), motion.z());
  if (distance <= 1.0e-5F) {
    return start;
  }
  QVector3D const goal = start + motion;

  float hit = 1.0F;
  QVector3D normal;
  QVector3D face;
  for (auto const& box : boxes) {
    float const entry = entry_fraction(box, start, goal, radius);
    if (entry >= hit) {
      continue;
    }
    hit = entry;
    LocalPoint const contact = to_local(box, start + motion * hit);
    float const side_gap = std::abs(std::abs(contact.x) - box.half_x - radius);
    float const end_gap = std::abs(std::abs(contact.z) - box.half_z - radius);
    QVector3D const across(box.cosine, 0.0F, box.sine);
    QVector3D const lengthwise(-box.sine, 0.0F, box.cosine);
    bool const on_side = side_gap <= end_gap;
    normal = on_side ? across : lengthwise;
    // Along the face, towards its nearer end.
    float const offset = on_side ? contact.z : contact.x;
    face = (on_side ? lengthwise : across) * (offset < 0.0F ? -1.0F : 1.0F);
  }
  if (hit >= 1.0F) {
    return goal;
  }

  QVector3D const near = start + motion * std::max(0.0F, hit - k_skin / distance);
  QVector3D tangent = motion - normal * QVector3D::dotProduct(motion, normal);
  if (tangent.length() < distance * k_head_on_tangent_share) {
    tangent = face * (distance * k_head_on_slip_share);
  }
  QVector3D const along = near + tangent * (1.0F - hit);
  if (rigid_body_clear_fraction(boxes, near, along, radius) >= 1.0F) {
    return along;
  }
  return near;
}

auto slide_along_rigid_bodies(const Engine::Core::World* world,
                              const QVector3D& from,
                              const QVector3D& to,
                              float radius) -> QVector3D {
  return slide_along_rigid_bodies(
      solid_bodies_near(world, from, to, radius), from, to, radius);
}

auto rigid_body_top_under(const Engine::Core::World* world,
                          const QVector3D& start,
                          const QVector3D& end,
                          float radius) -> std::optional<float> {
  std::optional<float> top;
  for (auto const& box : solid_bodies_near(world, start, end, radius)) {
    if (entry_fraction(box, start, end, radius, true) < 1.0F) {
      top = std::max(top.value_or(box.top_y), box.top_y);
    }
  }
  return top;
}

} // namespace Game::Systems
