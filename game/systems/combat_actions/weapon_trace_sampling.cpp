#include "weapon_trace_sampling.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>
#include <unordered_map>

#include "../../../animation/attack_pose_manifest.h"
#include "../../../animation/melee_swing_manifest.h"
#include "../../core/commander_flight.h"
#include "../../core/commander_ride.h"
#include "../../core/component_commander.h"
#include "animation/rig/humanoid_proportions.h"
#include "animation/rig/issue_weapons.h"
#include "animation/rig/mounted_seat.h"
#include "weapon_trace_baked.h"

namespace Game::Systems::CombatActions {

namespace {

[[nodiscard]] auto pose_vec_to_qvec(Animation::PoseVec3 value) -> QVector3D {
  return {value.x, value.y, value.z};
}

[[nodiscard]] auto
trace_window_start(const CombatActionDefinition& definition) -> float {
  for (auto const& event : definition.events) {
    if (event.type == CombatActionEventType::WeaponTraceStart) {
      return event.normalized_time;
    }
  }
  return 0.0F;
}

[[nodiscard]] auto trace_window_end(const CombatActionDefinition& definition) -> float {
  for (auto const& event : definition.events) {
    if (event.type == CombatActionEventType::WeaponTraceEnd) {
      return event.normalized_time;
    }
  }
  return 1.0F;
}

[[nodiscard]] auto is_mounted_weapon_action(CombatActionId id) -> bool {
  return id == CombatActionId::MountedSwordSlash ||
         id == CombatActionId::MountedSpearThrust;
}

[[nodiscard]] auto
mounted_seat_vector(Animation::MountedSeatOffset offset) -> QVector3D {
  using namespace Animation::Rig::MountedSeat;
  return forward * offset.forward + right * offset.right + up * offset.up;
}

[[nodiscard]] auto attack_pose_kind_for_definition(
    const CombatActionDefinition& definition) -> Animation::HumanoidWeaponAttackKind {
  if (definition.weapon_family == WeaponFamily::Spear) {
    return Animation::HumanoidWeaponAttackKind::SpearThrust;
  }
  return Animation::HumanoidWeaponAttackKind::CombatSwordSlash;
}

[[nodiscard]] auto attack_pose_variant_for_definition(
    const CombatActionDefinition& definition) -> std::uint8_t {
  switch (definition.attack_direction) {
  case Engine::Core::AttackDirection::RightSlash:
    return 1U;
  case Engine::Core::AttackDirection::Overhead:
  case Engine::Core::AttackDirection::HeavyOverhead:
    return 2U;
  case Engine::Core::AttackDirection::Thrust:
  case Engine::Core::AttackDirection::LeftSlash:
  default:
    return 0U;
  }
}

[[nodiscard]] auto normalized_or_forward(QVector3D value) -> QVector3D {
  return normalized_or(value, QVector3D(0.0F, 0.0F, 1.0F));
}

[[nodiscard]] auto sample_weapon_attack_pose(const CombatActionDefinition& definition,
                                             float normalized_time)
    -> Animation::HumanoidWeaponAttackPoseSample {
  using HP = Render::GL::HumanProportions;
  return Animation::resolve_humanoid_weapon_attack_pose({
      .kind = attack_pose_kind_for_definition(definition),
      .attack_phase = std::clamp(normalized_time, 0.0F, 1.0F),
      .variant = attack_pose_variant_for_definition(definition),
      .reach_scale = 1.0F,
      .hold_depth = 0.0F,
      .attack_emphasis = definition.damage.base_multiplier,
      .finisher_attack =
          definition.id == CombatActionId::RpgSwordFinisher ||
          definition.attack_direction == Engine::Core::AttackDirection::HeavyOverhead,
      .shoulder_y = HP::SHOULDER_Y,
      .waist_y = HP::WAIST_Y,
  });
}

[[nodiscard]] auto sample_mounted_spear_sweep(float previous,
                                              float current) -> WeaponSweep {
  auto held_at = [](float time) {
    auto const pose = Animation::resolve_mounted_spear_thrust_pose({time});
    return HeldWeapon{
        .grip = Animation::Rig::MountedSeat::position +
                mounted_seat_vector(pose.right_hand),
        .along = normalized_or_forward(mounted_seat_vector(pose.spear_direction))};
  };
  return {.valid = true,
          .source = WeaponTraceSegmentSource::AuthoredPose,
          .previous = held_at(previous),
          .current = held_at(current)};
}

inline constexpr float k_weapon_arm_reach =
    Render::GL::HumanProportions::UPPER_ARM_LEN +
    Render::GL::HumanProportions::FORE_ARM_LEN;

// The pose a clip is baked from, for a build that has no baked clips to read.
[[nodiscard]] auto sample_authored_pose_sweep(const CombatActionDefinition& definition,
                                              const Engine::Core::MeleeIntent& intent,
                                              float previous,
                                              float current) -> WeaponSweep {
  using HP = Render::GL::HumanProportions;
  bool const spear = definition.weapon_family == WeaponFamily::Spear;
  QVector3D const blade = normalized_or_forward(
      QVector3D(intent.blade_dir_x, intent.blade_dir_y, intent.blade_dir_z));
  auto held_at = [&](float time) {
    auto const pose = sample_weapon_attack_pose(definition, time);
    return HeldWeapon{.grip = pose_vec_to_qvec(Animation::weapon_hand_within_reach(
                          pose.right_hand, HP::SHOULDER_Y, k_weapon_arm_reach)),
                      .along = spear ? normalized_or_forward(
                                           pose_vec_to_qvec(pose.spear_grip.direction))
                                     : blade};
  };
  return {.valid = true,
          .source = WeaponTraceSegmentSource::AuthoredPose,
          .previous = held_at(previous),
          .current = held_at(current)};
}

// Where the weapon is through a stretch of an action: where the clip that is
// drawn for it carries it. A body is drawn from its clip and nothing else, so
// the trace reads the clip and nothing else. Only when there is no clip to
// read does it fall back to the pose the clip was baked from.
[[nodiscard]] auto path_of(const CombatActionDefinition& definition,
                           const Engine::Core::MeleeIntent& intent,
                           float previous,
                           float current) -> WeaponSweep {
  if (definition.weapon_family != WeaponFamily::Sword &&
      definition.weapon_family != WeaponFamily::Spear) {
    return {};
  }
  auto const baked = definition.weapon_family == WeaponFamily::Spear
                         ? sample_baked_spear_sweep(definition, previous, current)
                         : sample_baked_sword_sweep(definition, previous, current);
  if (baked.valid) {
    return baked;
  }
  if (definition.id == CombatActionId::MountedSpearThrust) {
    return sample_mounted_spear_sweep(previous, current);
  }
  return is_mounted_weapon_action(definition.id)
             ? WeaponSweep{}
             : sample_authored_pose_sweep(definition, intent, previous, current);
}

// The part of its path in which it can wound.
[[nodiscard]] auto sweep_of(const CombatActionDefinition& definition,
                            const Engine::Core::MeleeIntent& intent,
                            WeaponTraceTimeSpan time_span) -> WeaponSweep {
  float const window_start = trace_window_start(definition);
  float const window_end = trace_window_end(definition);
  if (time_span.current_normalized_time < window_start ||
      time_span.previous_normalized_time > window_end) {
    return {};
  }
  float const current =
      std::clamp(time_span.current_normalized_time, window_start, window_end);
  float const previous = std::min(
      current,
      std::clamp(time_span.previous_normalized_time, window_start, window_end));
  return path_of(definition, intent, previous, current);
}

// A weapon at the instant its blow carries it furthest in front of the body,
// on the authored figure with the issue weapon in hand. Empty for an action
// that swings no weapon.
[[nodiscard]] auto weapon_at_full_reach(const CombatActionDefinition& definition)
    -> std::optional<HeldWeapon> {
  thread_local std::unordered_map<CombatActionId, HeldWeapon> read_from_clips;
  if (auto const known = read_from_clips.find(definition.id);
      known != read_from_clips.end()) {
    return known->second;
  }

  constexpr int k_instants = 8;
  float const start = trace_window_start(definition);
  float const end = trace_window_end(definition);
  float const issue = weapon_in_hand(AttackerFrame{}, definition.weapon_family);
  auto const intent = anchor_intent_for(definition);

  std::optional<HeldWeapon> furthest;
  float furthest_forward = 0.0F;
  bool every_instant_from_a_clip = true;
  for (int i = 0; i < k_instants; ++i) {
    float const at = std::lerp(
        start, end, static_cast<float>(i) / static_cast<float>(k_instants - 1));
    auto const sweep =
        sweep_of(definition,
                 intent,
                 {.previous_normalized_time = at, .current_normalized_time = at});
    if (!sweep.valid) {
      continue;
    }
    every_instant_from_a_clip = every_instant_from_a_clip &&
                                sweep.source == WeaponTraceSegmentSource::BakedSocket;
    float const forward = (sweep.current.grip + sweep.current.along * issue).z();
    if (!furthest || forward > furthest_forward) {
      furthest = sweep.current;
      furthest_forward = forward;
    }
  }
  // A clip never changes. The pose that stands in for a clip not loaded yet
  // gives way to it, so that one is read again next time.
  if (furthest && every_instant_from_a_clip) {
    read_from_clips.emplace(definition.id, *furthest);
  }
  return furthest;
}

} // namespace

auto attacker_frame(const Engine::Core::Entity& attacker) -> AttackerFrame {
  AttackerFrame frame;
  auto const* transform = attacker.get_component<Engine::Core::TransformComponent>();
  if (transform == nullptr) {
    return frame;
  }

  float const yaw = transform->rotation.y * (std::numbers::pi_v<float> / 180.0F);
  frame.forward = QVector3D(std::sin(yaw), 0.0F, std::cos(yaw));
  frame.right = QVector3D(frame.forward.z(), 0.0F, -frame.forward.x());
  frame.origin = QVector3D(
      transform->position.x,
      Game::Commander::feet_height(
          attacker.get_component<Engine::Core::CommanderComponent>(), *transform),
      transform->position.z);
  frame.scale = std::max(0.05F, transform->scale.y);
  frame.weapon_longer = weapon_longer_than_issue(attacker);
  frame.valid = true;
  return frame;
}

auto attacker_frame(const Engine::Core::Entity& attacker,
                    const CombatActionDefinition& blow) -> AttackerFrame {
  auto frame = attacker_frame(attacker);
  auto const mount = is_mounted_weapon_action(blow.id)
                         ? Engine::Core::mount_under(attacker)
                         : std::nullopt;
  if (mount && frame.valid) {
    auto const& seat = mount->build();
    frame.origin += frame.forward * (seat.saddle_behind * frame.scale);
    frame.origin.setY(mount->stands.y() +
                      (seat.saddle_height * (mount->scale - frame.scale)));
  }
  return frame;
}

auto weapon_longer_than_issue(const Engine::Core::Entity& fighter) -> float {
  auto const* weapon = Engine::Core::melee_weapon_effect(&fighter);
  return weapon != nullptr ? weapon->reach : 0.0F;
}

auto weapon_in_hand(const AttackerFrame& fighter, WeaponFamily family) -> float {
  namespace Issue = Animation::Rig::IssueWeapon;
  float const issue =
      family == WeaponFamily::Spear ? Issue::spear_length : Issue::sword_length;
  return std::max(0.3F, issue + fighter.weapon_longer);
}

auto drawn_reach(const AttackerFrame& fighter,
                 const CombatActionDefinition& definition) -> float {
  auto const held = weapon_at_full_reach(definition);
  float const on_the_authored_figure =
      held ? (held->grip +
              held->along * weapon_in_hand(fighter, definition.weapon_family))
                 .z()
           : definition.hit_shape.reach;
  return std::max(0.0F, on_the_authored_figure) * fighter.scale;
}

auto drawn_reach(const Engine::Core::Entity& fighter) -> float {
  auto const* unit = fighter.get_component<Engine::Core::UnitComponent>();
  auto const fights_with =
      unit != nullptr
          ? Engine::Core::equipped_attack_family(
                fighter.get_component<Engine::Core::CommanderEquipmentComponent>(),
                unit->spawn_type,
                Engine::Core::AttackComponent::CombatMode::Melee)
          : Engine::Core::CombatAttackFamily::None;
  auto const* opening = find_combat_action_definition(opening_blow(
      fights_with == Engine::Core::CombatAttackFamily::Spear ? WeaponFamily::Spear
                                                             : WeaponFamily::Sword,
      fighter.has_component<Engine::Core::CommanderComponent>()));
  return opening != nullptr ? drawn_reach(attacker_frame(fighter), *opening) : 0.0F;
}

[[nodiscard]] auto to_world(const AttackerFrame& frame,
                            const QVector3D& local) -> QVector3D {
  QVector3D const drawn = local * frame.scale;
  return frame.origin + frame.right * drawn.x() +
         QVector3D(0.0F, 1.0F, 0.0F) * drawn.y() + frame.forward * drawn.z();
}

auto normalized_or(QVector3D value, const QVector3D& fallback) -> QVector3D {
  if (value.lengthSquared() <= 1.0e-6F) {
    QVector3D normalized_fallback = fallback;
    if (normalized_fallback.lengthSquared() <= 1.0e-6F) {
      return {0.0F, 0.0F, 1.0F};
    }
    normalized_fallback.normalize();
    return normalized_fallback;
  }
  value.normalize();
  return value;
}

auto anchor_intent_for(const CombatActionDefinition& definition)
    -> Engine::Core::MeleeIntent {
  return Engine::Core::melee_intent_from_attack_direction(definition.attack_direction,
                                                          definition.hit_shape.reach);
}

auto live_intent_of(const Engine::Core::Entity& attacker,
                    const CombatActionDefinition& definition)
    -> Engine::Core::MeleeIntent {
  if (auto const* combat =
          attacker.get_component<Engine::Core::CombatStateComponent>()) {
    return combat->intent;
  }
  return anchor_intent_for(definition);
}

auto segment_as_drawn(const AttackerFrame& fighter,
                      const CombatActionDefinition& definition,
                      const WeaponSweep& sweep) -> WeaponTraceSegment {
  WeaponTraceSegment segment;
  if (!sweep.valid || !fighter.valid) {
    return segment;
  }
  // The part of a weapon that wounds: a blade from above the guard, a spear
  // from in front of the hand that holds it.
  constexpr float k_spear_ahead_of_hand = 0.15F;
  float const from = definition.weapon_family == WeaponFamily::Spear
                         ? k_spear_ahead_of_hand
                         : Animation::Rig::IssueWeapon::sword_blade_from_grip;
  float const to = weapon_in_hand(fighter, definition.weapon_family);
  auto point = [&](const HeldWeapon& held, float along) {
    return to_world(fighter, held.grip + held.along * along);
  };
  segment.previous_base = point(sweep.previous, from);
  segment.previous_tip = point(sweep.previous, to);
  segment.current_base = point(sweep.current, from);
  segment.current_tip = point(sweep.current, to);
  segment.previous_grip = point(sweep.previous, 0.0F);
  segment.current_grip = point(sweep.current, 0.0F);
  // A weapon's thickness is authored like its length, for the 1.8 m figure.
  segment.radius = std::max(0.04F, definition.hit_shape.radius) * fighter.scale;
  segment.source = sweep.source;
  segment.valid = true;
  return segment;
}

auto sample_segment_in_frame(const AttackerFrame& frame,
                             const CombatActionDefinition& definition,
                             const Engine::Core::MeleeIntent& intent,
                             WeaponTraceTimeSpan time_span) -> WeaponTraceSegment {
  return segment_as_drawn(frame, definition, sweep_of(definition, intent, time_span));
}

auto sample_held_weapon(const AttackerFrame& frame,
                        const CombatActionDefinition& definition,
                        const Engine::Core::MeleeIntent& intent,
                        float normalized_time) -> WeaponTraceSegment {
  return segment_as_drawn(
      frame, definition, path_of(definition, intent, normalized_time, normalized_time));
}

} // namespace Game::Systems::CombatActions
