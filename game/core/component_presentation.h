#pragma once

#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../animation/clip_manifest.h"
#include "../../animation/combat_manifest.h"
#include "../systems/nation_id.h"
#include "../systems/projectile_kind.h"
#include "../systems/resource_types.h"
#include "../systems/unit_activity.h"
#include "../units/spawn_type.h"
#include "../units/troop_type.h"
#include "../util/planar_math.h"
#include "../wildlife/wildlife_species.h"
#include "component_economy.h"
#include "entity.h"
#include "melee_intent.h"
#include "movement_facts.h"
#include "presentation_clock.h"

namespace Engine::Core {

enum class SpawnFlareStyle : std::uint8_t {
  Recruit,
  Upgrade,
};

class ProductionCompletionComponent {
public:
  static constexpr float k_duration = 2.2F;

  float remaining{k_duration};
  float radius{1.0F};
  float duration{k_duration};
  SpawnFlareStyle style{SpawnFlareStyle::Recruit};
};

class MovementIntentComponent {
public:
  MovementIntentComponent() = default;

  float desired_vx{0.0F};
  float desired_vz{0.0F};
  float desired_facing{0.0F};
  bool has_facing_request{false};

  float knockback_dx{0.0F};
  float knockback_dz{0.0F};

  std::uint8_t priority{0};
};

class EngagementSlotComponent {
public:
  EngagementSlotComponent() = default;

  EntityID target_id{0};

  std::uint8_t slot_index{0};
  std::uint8_t max_slots{8};

  float anchor_offset_x{0.0F};
  float anchor_offset_z{0.0F};

  bool valid{true};

  float lease_remaining{2.0F};
};

struct FormationEngagementPair {
  std::uint16_t attacker_slot{0};
  std::uint16_t target_slot{0};
  float root_distance{0.0F};
  float surface_gap{0.0F};

  auto operator==(const FormationEngagementPair&) const -> bool = default;
};

struct FormationContactFront {
  EntityID opponent_id{0};
  float surface_gap{0.0F};
  bool in_contact{false};
  bool outgoing{false};
  std::vector<FormationEngagementPair> engagement_pairs;

  auto operator==(const FormationContactFront&) const -> bool = default;
};

class FormationContactComponent {
public:
  FormationContactComponent() = default;

  EntityID target_id{0};
  float surface_gap{0.0F};
  bool in_contact{false};
  std::uint32_t revision{0};
  std::vector<std::uint16_t> engaged_soldier_indices;

  std::vector<FormationEngagementPair> engagement_pairs;
  std::vector<FormationContactFront> fronts;
};

enum class FormationSoldierAction : std::uint8_t {
  FollowUnit,
  MeleeReady,
  MeleeEngaged,
  MeleeGuard,
  MeleeReposition,
  MeleeFollowThrough,
};

enum class FormationSoldierCombatRole : std::uint8_t {
  None,
  LeadStrike,
  SupportStrike,
  Guard,
  StepIn,
  StepOut,
  Ready,
};

struct FormationSoldierPresentation {
  std::uint16_t slot_index{0};
  std::uint16_t row{0};
  std::uint16_t col{0};
  float local_x{0.0F};
  float local_z{0.0F};
  float previous_local_x{0.0F};
  float previous_local_z{0.0F};
  float relocation_velocity_x{0.0F};
  float relocation_velocity_z{0.0F};
  bool relocation_blocked{false};
  float local_yaw{0.0F};
  float contact_offset_x{0.0F};
  float contact_offset_z{0.0F};
  float target_held_seconds{0.0F};
  bool alive{false};
  FormationSoldierAction action{FormationSoldierAction::FollowUnit};
  FormationSoldierCombatRole combat_role{FormationSoldierCombatRole::None};
  EntityID opponent_id{0};
  std::uint16_t target_slot{0};
  float engagement_surface_gap{0.0F};
  float combat_phase_bias{0.0F};
  float combat_speed_scale{1.0F};
  bool damage_carrier{false};
  float unassigned_seconds{0.0F};

  float world_x{0.0F};
  float world_z{0.0F};
  float world_yaw{0.0F};
  float world_velocity_x{0.0F};
  float world_velocity_z{0.0F};
  float angular_speed{0.0F};
  float turn_response_remaining{0.0F};
  bool world_motion_valid{false};
  bool turning{false};

  bool reforming{false};

  bool carried{false};

  float crowd_offset_x{0.0F};
  float crowd_offset_z{0.0F};

  float elevation{0.0F};

  // A low floor supports normal ground movement. Only elevation from a
  // wall walk or a deck implies a fall once the way or the raft is gone.
  bool on_building_floor{false};
  bool climbing{false};
  // Keep the published horizontal position when visual corrections could
  // put him through a nearby wall or off the floor beneath his feet.
  bool near_building{false};

  // How long he has been short of his place and making no way towards it.
  float held_seconds{0.0F};

  // Out of his slot's reach, a soldier is on the company's own road back to
  // it: the point of that road he is running to, and how long until he looks
  // along it again.
  bool rejoining{false};
  float route_x{0.0F};
  float route_z{0.0F};
  float route_hold{0.0F};
  // Where he was last sent. The next goal is reached from here at walking
  // pace, so nothing that re-places a slot can throw him sideways in a tick.
  float goal_x{0.0F};
  float goal_z{0.0F};
  bool goal_valid{false};

  // This soldier's own blow in the melee exchange (SoldierExchange): the
  // swing's authored phase, or below zero between blows.
  float strike_phase{-1.0F};
  // A blow from the soldier paired against this one: how far through the
  // reaction it is (below zero when none), what kind, and where it came from.
  float incoming_progress{-1.0F};
  HitReactionKind incoming_kind{HitReactionKind::Flinch};
  std::uint8_t strike_variant{0};
  float incoming_dir_x{0.0F};
  float incoming_dir_z{0.0F};

  [[nodiscard]] auto height_above_ground() const noexcept -> float {
    return on_building_floor ? 0.0F : elevation;
  }

  auto operator==(const FormationSoldierPresentation&) const -> bool = default;
};

class FormationRosterPresentationComponent {
public:
  FormationRosterPresentationComponent() = default;

  std::uint16_t total_count{0};
  std::uint16_t live_count{0};
  std::uint32_t revision{0};
  std::vector<std::uint8_t> alive;
};

struct SquadReformSoldier {
  std::uint16_t slot_index{0};
  float world_x{0.0F};
  float world_z{0.0F};
};

class SquadReformComponent {
public:
  SquadReformComponent() = default;

  float remaining_seconds{0.0F};
  std::vector<SquadReformSoldier> soldiers;
};

class FormationHitPresentationComponent {
public:
  struct SlotHit {
    EntityID attacker_id{0};
    std::uint16_t soldier_slot{0};
    float remaining{0.0F};
    float duration{0.0F};
    float intensity{0.0F};
    HitReactionKind reaction_kind{HitReactionKind::Flinch};
    float hit_direction_x{0.0F};
    float hit_direction_z{0.0F};
  };

  static constexpr std::size_t k_max_slot_hits = 8U;
  std::array<SlotHit, k_max_slot_hits> slot_hits{};
  std::uint32_t revision{0};

  [[nodiscard]] auto for_slot(std::uint16_t slot) const -> const SlotHit* {
    for (auto const& hit : slot_hits) {
      if (hit.remaining > 0.0F && hit.soldier_slot == slot) {
        return &hit;
      }
    }
    return nullptr;
  }

  void record(SlotHit incoming) {
    // Replace a repeat on the same soldier, then prefer an empty slot or
    // the reaction closest to finishing. The fixed pool never allocates.
    auto* replace = &slot_hits.front();
    for (auto& hit : slot_hits) {
      if (hit.remaining > 0.0F && hit.soldier_slot == incoming.soldier_slot) {
        replace = &hit;
        break;
      }
      if (hit.remaining < replace->remaining) {
        replace = &hit;
      }
    }
    *replace = incoming;
    ++revision;
  }
};

class FormationPresentationComponent {
public:
  FormationPresentationComponent() = default;

  std::uint32_t formation_seed{0};
  std::uint16_t rows{1};
  std::uint16_t cols{1};
  float spacing{0.75F};
  EntityID target_id{0};
  bool target_alive{false};
  bool melee_ordered{false};
  bool in_army_formation{false};
  bool allow_full_body_hit_reaction{true};
  float combat_motion_time{0.0F};
  float motion_root_x{0.0F};
  float motion_root_z{0.0F};
  float motion_root_yaw{0.0F};
  bool motion_root_valid{false};
  std::uint32_t revision{0};
  // Set by the publisher when a full pass left every soldier and the header
  // above exactly as it found them: a hash of everything that pass read. While
  // the same hash comes up again the pass would write the same thing, so it is
  // skipped. Zero means "walk the soldiers".
  std::uint64_t rest_key{0};
  std::vector<FormationSoldierPresentation> soldiers;
};

enum class CreatureCastPresentation : std::uint8_t {
  None,
  Fireball,
  Thunderbolt,
};

class CommanderPresentationSampleComponent {
public:
  CommanderPresentationSampleComponent() = default;

  using Vec3 = TransformComponent::Vec3;

  bool valid{false};
  bool snap{true};
  std::uint32_t tick_sequence{0};
  float tick_seconds{0.0F};

  Vec3 previous_position{0.0F, 0.0F, 0.0F};
  float previous_yaw{0.0F};
  Vec3 position{0.0F, 0.0F, 0.0F};
  float yaw{0.0F};

  // The way whatever he rides faces. On foot it is his own.
  float previous_mount_yaw{0.0F};
  float mount_yaw{0.0F};

  // The height of his feet: the ground's, and more in a jump or on a stone.
  float previous_feet{0.0F};
  float feet{0.0F};

  bool presented_valid{false};
  Vec3 presented_position{0.0F, 0.0F, 0.0F};
  float presented_yaw{0.0F};
  float presented_mount_yaw{0.0F};
};

// Where a led commander is drawn at one frame's own moment.
struct PresentedCommanderPose {
  EntityID entity_id{0};
  QVector3D position{0.0F, 0.0F, 0.0F};
  float yaw{0.0F};
  float mount_yaw{0.0F};
  // How far his feet are off the ground.
  float lift{0.0F};
};

struct PresentationPose {
  TransformComponent::Vec3 position{0.0F, 0.0F, 0.0F};
  float yaw{0.0F};
  float mount_yaw{0.0F};
  float feet{0.0F};
  // How far the feet are off the ground under the presented position.
  float lift{0.0F};
  float alpha{1.0F};
  bool extrapolated{false};
};

[[nodiscard]] inline auto
resolve_presentation_pose(const CommanderPresentationSampleComponent& sample,
                          float age_seconds) -> PresentationPose {
  PresentationPose pose;
  pose.position = sample.position;
  pose.yaw = sample.yaw;
  pose.mount_yaw = sample.mount_yaw;
  pose.feet = sample.feet;
  if (!sample.valid || sample.snap || sample.tick_seconds <= 0.0F) {
    return pose;
  }

  float const alpha = std::clamp(
      age_seconds / sample.tick_seconds, 0.0F, 1.0F + k_presentation_max_extrapolation);
  pose.alpha = alpha;
  pose.extrapolated = alpha > 1.0F;
  pose.position = {sample.previous_position.x +
                       ((sample.position.x - sample.previous_position.x) * alpha),
                   sample.previous_position.y +
                       ((sample.position.y - sample.previous_position.y) * alpha),
                   sample.previous_position.z +
                       ((sample.position.z - sample.previous_position.z) * alpha)};

  pose.feet = sample.previous_feet + ((sample.feet - sample.previous_feet) * alpha);

  auto const turned = [alpha](float from, float to) {
    return from + (Game::Systems::signed_yaw_delta(from, to) * alpha);
  };
  pose.yaw = turned(sample.previous_yaw, sample.yaw);
  pose.mount_yaw = turned(sample.previous_mount_yaw, sample.mount_yaw);
  return pose;
}

class CreaturePresentationComponent {
public:
  CreaturePresentationComponent() = default;

  bool snapshot_valid{false};
  std::uint32_t revision{0};

  EntityID target_id{0};
  bool target_alive{false};
  bool combat_active{false};
  bool attack_from_combat_state{false};
  bool attack_from_melee_lock{false};
  bool is_attacking{false};
  bool is_melee{false};
  bool is_in_melee_lock{false};
  // In the fight round a commander whom a player drives, as that commander or as one
  // of the ring about him. The army's melee lock pairs only its own men.
  bool in_direct_fight{false};
  CombatAnimationState combat_phase{CombatAnimationState::Idle};
  float combat_phase_progress{0.0F};

  MeleeIntent melee_intent{};
  bool melee_intent_valid{false};
  float melee_rest_x{0.80F};
  float melee_rest_y{0.60F};
  bool melee_rest_valid{false};

  CombatAttackFamily attack_family{CombatAttackFamily::None};
  std::uint8_t attack_variant{0};
  bool finisher_attack{false};
  float attack_offset{0.0F};
  bool has_attack_offset{false};

  bool is_casting{false};
  CreatureCastPresentation cast{CreatureCastPresentation::None};
  bool is_hit_reacting{false};
  float hit_reaction_intensity{0.0F};
  float hit_reaction_progress{0.0F};
  HitReactionKind hit_reaction_kind{HitReactionKind::Flinch};
  float hit_recoil_x{0.0F};
  float hit_recoil_z{0.0F};
  float hit_twist{0.0F};
  bool allow_full_body_hit_reaction{true};

  bool is_healing{false};
  float healing_target_dx{0.0F};
  float healing_target_dz{0.0F};
  bool is_constructing{false};
  float construction_progress{0.0F};
  std::uint8_t construction_job{0};
  bool is_dying{false};
  bool is_dead{false};
  float death_progress{0.0F};
  std::uint8_t death_variant{0};
  float death_sink_progress{0.0F};

  bool guard_requested{false};
  bool formation_guard_active{false};
  bool defensive_layout_locked{false};
  float defensive_layout_amount{0.0F};
  Game::Systems::UnitActivity activity{};
  bool hold_requested{false};
  bool hold_exit_requested{false};
  float hold_entry_progress{0.0F};
  float hold_exit_progress{0.0F};
  float hold_enter_duration{Defaults::k_hold_kneel_duration};
  float hold_exit_duration{Defaults::k_hold_stand_up_duration};

  bool fpv_controlled{false};
  bool has_commander{false};
  // The move that has him over, up or through the air, and how far into it he is.
  Animation::TraversalMove traversal{Animation::TraversalMove::None};
  float traversal_phase{0.0F};
  // Degrees his whole body leans forward with it.
  float traversal_lean{0.0F};
  // Both hands are on a wall, or on their way to one.
  bool weapons_slung{false};
  // Degrees his trunk goes forward over his hips with a shove, or back with a breath.
  float gesture_bow{0.0F};
  float jump_height_offset{0.0F};
  bool dodge_active{false};
  float dodge_phase{0.0F};
  float dodge_dir_x{0.0F};
  float dodge_dir_z{1.0F};
  bool flag_rally_planting{false};
  float flag_rally_animation_timer{0.0F};
  float flag_rally_cost{0.0F};
  std::uint8_t authored_action_id{0};
  bool authored_action_running{false};
  float authored_action_phase{0.0F};
  // The blow this action throws is seen from the ground by a player: the
  // picture follows the action's own clock and clip.
  bool authored_action_seen_from_the_ground{false};
  Animation::MeleeExchangeOutcome authored_action_exchange_outcome{
      Animation::MeleeExchangeOutcome::Clean};
  // Where in the stroke a shield or a blade threw it back, 0 as long as none has.
  float authored_action_turned_at{0.0F};

  bool showcase_active{false};
  std::uint8_t showcase_move{0};
  float showcase_phase{0.0F};
  // How far he opens his mouth with the word he is saying, from 0 to 1.
  float mouth_open{0.0F};
};

class ShowcaseRoutineComponent {
public:
  ShowcaseRoutineComponent() = default;

  struct Step {
    std::uint8_t move{0};
    float duration{0.0F};
    float hold_after{0.0F};
  };

  std::vector<Step> steps;
  std::size_t index{0};
  float elapsed{0.0F};
  float start_delay{0.0F};
  bool loop{true};

  std::size_t loop_from{0};
  bool finished{false};
  bool active{false};
  float phase{0.0F};
  std::uint8_t current_move{0};
  float mouth_open{0.0F};
  float applied_travel_x{0.0F};
  float applied_travel_z{0.0F};
  float facing_sin{0.0F};
  float facing_cos{1.0F};
  std::string armed_renderer_id;
  std::string released_renderer_id;
  bool has_throw_target{false};
  float throw_target_x{0.0F};
  float throw_target_z{0.0F};
  bool throw_armed{true};
};

class TargetCommitmentComponent {
public:
  TargetCommitmentComponent() = default;

  EntityID committed_target_id{0};
  float cooldown_remaining{0.0F};

  bool in_committed_phase{false};

  static constexpr float k_switch_cooldown = 0.8F;
};

class CohortMembershipComponent {
public:
  CohortMembershipComponent() = default;

  std::uint32_t cohort_id{0};
  bool cohort_activated{false};
};

class ElephantKnockbackCooldownComponent {
public:
  ElephantKnockbackCooldownComponent() = default;

  struct VictimCooldown {
    EntityID victim_id{0};
    float remaining{0.0F};
  };

  std::vector<VictimCooldown> cooldowns;
  static constexpr float k_knockback_cooldown = 1.0F;

  [[nodiscard]] auto is_on_cooldown(EntityID victim) const -> bool {
    for (const auto& cd : cooldowns) {
      if (cd.victim_id == victim) {
        return true;
      }
    }
    return false;
  }

  void add_cooldown(EntityID victim) {
    cooldowns.push_back({victim, k_knockback_cooldown});
  }
};

[[nodiscard]] inline auto owner_id_of(const Entity* entity) -> int {
  const auto* unit =
      entity != nullptr ? entity->get_component<UnitComponent>() : nullptr;
  return unit != nullptr ? unit->owner_id : 0;
}

[[nodiscard]] inline auto owner_id_of(const Entity& entity) -> int {
  return owner_id_of(&entity);
}

} // namespace Engine::Core
