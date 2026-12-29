#include "animation/combat_root_motion_manifest.h"
#include "animation/rig/mounted_seat.h"
#include "render/creature/humanoid/runtime/instance_prepare_stages.h"

namespace Render::Humanoid {

namespace instance_prepare_detail {

auto preferred_lane_for_role(Engine::Core::FormationSoldierCombatRole role,
                             Render::Creature::SoldierCombatLane fallback)
    -> Render::Creature::SoldierCombatLane {
  using CoreRole = Engine::Core::FormationSoldierCombatRole;
  using Lane = Render::Creature::SoldierCombatLane;
  switch (role) {
  case CoreRole::LeadStrike:
    return Lane::LeadStrike;
  case CoreRole::SupportStrike:
    return Lane::SupportStrike;
  case CoreRole::Guard:
    return Lane::ShieldBrace;
  case CoreRole::StepIn:
    return Lane::StepIn;
  case CoreRole::StepOut:
    return Lane::StepOut;
  case CoreRole::Ready:
    return Lane::IdleReady;
  case CoreRole::None:
    break;
  }
  return fallback;
}

auto resolve_soldier_lane(const SoldierScope& sc,
                          const SoldierPersistentState& persistent,
                          const AnimationInputs& a,
                          const SoldierFormationFight& fight)
    -> Render::Creature::CombatLaneProfile {
  const DrawContext& ctx = *sc.unit.ctx;
  const auto& s = sc.unit;
  auto const* directive = sc.presented;

  Render::Creature::CombatLaneInputs lane_inputs{};
  lane_inputs.unit_seed = s.seed;
  lane_inputs.soldier_seed = sc.layout.inst_seed;
  lane_inputs.row = static_cast<int>(sc.layout.row_index);
  lane_inputs.col = static_cast<int>(sc.layout.col_index);
  lane_inputs.rows = s.rows;
  lane_inputs.cols = s.cols;
  lane_inputs.health_ratio = sc.animation.unit_health_ratio;
  lane_inputs.local_enemy_pressure = fight.formation_melee
                                         ? (directive->opponent_id != 0U ? 1.0F : 0.15F)
                                         : sc.animation.local_enemy_pressure;
  lane_inputs.force_single_soldier = ctx.force_single_soldier;

  lane_inputs.is_melee = a.is_melee || fight.in_formation_fight;
  lane_inputs.is_mounted = s.is_mounted_spawn;
  lane_inputs.attack_family = a.attack_family;

  Render::Creature::SoldierCombatLaneState const lane_snapshot =
      (persistent.lane != nullptr) ? *persistent.lane
                                   : Render::Creature::SoldierCombatLaneState{};
  auto lane_resolution =
      Render::Creature::resolve_soldier_combat_lane(lane_snapshot, lane_inputs);
  if (fight.in_formation_fight) {
    auto preferred_lane =
        preferred_lane_for_role(directive->combat_role, lane_resolution.profile.lane);
    if (directive->damage_carrier) {
      preferred_lane = Render::Creature::SoldierCombatLane::LeadStrike;
    }
    lane_resolution.state.lane = preferred_lane;
    lane_resolution.profile =
        Animation::profile_with_lane(lane_resolution.profile, preferred_lane);
    lane_resolution.profile.phase_bias += directive->combat_phase_bias;
  }
  if (sc.formation.allow_animation_persistence && persistent.lane != nullptr) {
    *persistent.lane = lane_resolution.state;
  }
  return lane_resolution.profile;
}

auto resolve_visual_attack_request(
    const SoldierScope& sc,
    const Render::Creature::CombatVisualPersistentState& previous,
    const SoldierFormationFight& fight,
    bool lone_lock_attack,
    AnimationInputs& a) -> bool {
  auto const* directive = sc.presented;
  bool requested = a.is_attacking || fight.in_formation_fight;
  if (lone_lock_attack) {

    requested = false;
    a.movement_state = Render::Creature::MovementAnimationState::Idle;
  }
  if (fight.in_formation_fight && !directive->damage_carrier) {
    // The soldier-level exchange decides when this man swings.
    requested = directive->strike_phase >= 0.0F;
  }
  if (fight.in_formation_fight && directive->damage_carrier &&
      !a.has_authored_action_phase) {
    // The shared timeline can change hands during recovery. Let an ongoing
    // gesture finish, but never start a second one from its last frames.
    bool const recovering = a.combat_phase == Render::GL::CombatAnimPhase::Recover ||
                            a.combat_phase == Render::GL::CombatAnimPhase::Reposition;
    bool const finished = a.combat_phase == Render::GL::CombatAnimPhase::Reposition &&
                          a.combat_phase_progress >= 1.0F && !a.is_attacking;
    bool const continuing =
        previous.active && previous.exit_policy == Animation::CombatExitPolicy::None;
    if (finished || (recovering && !continuing)) {
      requested = false;
      a.has_authored_action_clip = false;
    }
  }
  if (fight.in_formation_fight && !requested && !a.is_hit_reacting && previous.active &&
      !previous.strike_committed && !previous.aborting &&
      previous.exit_policy == Animation::CombatExitPolicy::None &&
      (directive->opponent_id == 0U ||
       directive->opponent_id == previous.source_target_id)) {
    requested = true;
  }
  return requested;
}

auto build_raw_combat_inputs(const SoldierScope& sc,
                             const AnimationInputs& a,
                             const SoldierReaction& reaction,
                             const SoldierFormationFight& fight,
                             bool attack_requested,
                             std::uint8_t base_attack_variant)
    -> Render::Creature::CombatVisualRawInputs {
  auto const* directive = sc.presented;
  auto const& individuality = sc.layout.individuality;
  bool const directed_opponent = directive != nullptr && directive->opponent_id != 0U;

  Render::Creature::CombatVisualRawInputs raw_combat{};

  raw_combat.sample_time =
      a.time * (directive != nullptr ? directive->combat_speed_scale : 1.0F) *
      individuality.swing_tempo_scale;

  raw_combat.attack_offset = a.attack_offset + individuality.swing_phase_offset;
  raw_combat.has_attack_offset = true;
  raw_combat.attack_requested = attack_requested;
  raw_combat.is_melee = a.is_melee || fight.in_formation_fight;
  raw_combat.is_mounted = sc.unit.is_mounted_spawn;
  raw_combat.is_casting = a.is_casting;
  raw_combat.finisher_attack = a.finisher_attack;
  raw_combat.amplified_attack = false;
  raw_combat.is_hit_reacting = a.is_hit_reacting;
  raw_combat.is_healing = a.is_healing;
  raw_combat.is_constructing = a.is_constructing;
  raw_combat.is_dying = a.is_dying;
  raw_combat.is_dead = a.is_dead;
  raw_combat.locomotion = a.movement_state;
  raw_combat.combat_phase = reaction.follows_authoritative_strike
                                ? a.combat_phase
                                : Render::GL::CombatAnimPhase::Idle;
  raw_combat.combat_phase_progress =
      reaction.follows_authoritative_strike ? a.combat_phase_progress : 0.0F;
  raw_combat.attack_variant = base_attack_variant;
  raw_combat.attack_target_id =
      directed_opponent ? directive->opponent_id : sc.animation.unit_attack_target_id;
  raw_combat.attack_target_alive =
      directed_opponent ? true : sc.animation.unit_attack_target_alive;
  raw_combat.attack_family = a.attack_family;
  raw_combat.authored_action_phase = a.authored_action_phase;
  raw_combat.has_authored_action_phase = a.has_authored_action_phase;
  return raw_combat;
}

auto resolve_soldier_combat(const SoldierScope& sc,
                            const SoldierPersistentState& persistent,
                            SoldierReaction& reaction) -> bool {
  using namespace Render::GL;
  const DrawContext& ctx = *sc.unit.ctx;
  AnimationInputs& a = reaction.anim;
  auto const* directive = sc.presented;

  std::uint8_t base_attack_variant = a.attack_variant;
  if (ctx.has_attack_variant_override) {
    base_attack_variant = ctx.attack_variant_override;
  }

  SoldierFormationFight fight;
  fight.formation_melee =
      directive != nullptr && sc.unit.formation_presentation->melee_ordered;
  fight.in_formation_fight =
      sc.animation.formation_fight_active && directive != nullptr && directive->alive;

  auto const lane_profile = resolve_soldier_lane(sc, persistent, a, fight);

  Render::Creature::CombatVisualPersistentState previous_combat_visual{};
  if (persistent.animation != nullptr) {
    previous_combat_visual = persistent.animation->combat_visual;
  }

  if (a.is_hit_reacting &&
      a.hit_reaction_kind != Engine::Core::HitReactionKind::Stagger &&
      previous_combat_visual.active &&
      (previous_combat_visual.phase == Animation::CombatTransactionPhase::Strike ||
       previous_combat_visual.phase ==
           Animation::CombatTransactionPhase::FollowThrough)) {
    reaction.swing_recoil_active = true;
    a.is_hit_reacting = false;
  }

  bool const lock_only_attack = a.attack_from_melee_lock &&
                                a.combat_phase == CombatAnimPhase::Idle &&
                                !a.has_authored_action_phase;
  bool const single_body_unit =
      ctx.force_single_soldier || sc.unit.total_layout_count <= 1;
  bool const lone_lock_attack = lock_only_attack && single_body_unit &&
                                directive == nullptr && !fight.in_formation_fight;
  bool const attack_requested = resolve_visual_attack_request(
      sc, previous_combat_visual, fight, lone_lock_attack, a);
  auto raw_combat = build_raw_combat_inputs(
      sc, a, reaction, fight, attack_requested, base_attack_variant);

  // The shared and individual animation clocks can exchange ownership
  // mid-gesture. Keep the anticipation already shown until the new clock
  // catches up. A completed gesture and an explicit time seek can restart.
  using Phase = Animation::CombatTransactionPhase;
  if (fight.in_formation_fight && a.has_authored_action_phase &&
      previous_combat_visual.active && previous_combat_visual.is_melee &&
      (previous_combat_visual.phase == Phase::Enter ||
       previous_combat_visual.phase == Phase::Anticipation) &&
      raw_combat.sample_time >= previous_combat_visual.last_sample_time) {
    a.authored_action_phase =
        std::max(a.authored_action_phase, previous_combat_visual.attack_phase);
    raw_combat.authored_action_phase = a.authored_action_phase;
  }

  auto combat_resolution = Render::Creature::resolve_combat_visual_state(
      previous_combat_visual, raw_combat, lane_profile);
  if (fight.formation_melee || lone_lock_attack) {
    combat_resolution.resolved.authoritative = true;
  }
  if (sc.formation.allow_animation_persistence && persistent.animation != nullptr) {
    persistent.animation->combat_visual = combat_resolution.persistent;
  }
  bool last_swing_is_melee = false;
  {
    auto const& shown = combat_resolution.resolved;
    auto const& swing = combat_resolution.persistent;
    last_swing_is_melee = shown.active                  ? shown.is_melee
                          : swing.aborted_phase >= 0.0F ? swing.aborted_is_melee
                                                        : raw_combat.is_melee;
  }
  sync_combat_visual_inputs(a, combat_resolution.resolved);
  if (fight.in_formation_fight && !a.is_attacking && !a.is_hit_reacting) {

    // An engaged soldier can wait for the next individual beat. Cover that
    // interval with the guard pose while retaining the simulation's timing.
    if (directive->combat_role == Engine::Core::FormationSoldierCombatRole::Guard ||
        directive->action == Engine::Core::FormationSoldierAction::MeleeEngaged) {
      a.is_guarding = true;
      a.guard_pose_progress =
          std::clamp(directive->target_held_seconds / 0.18F, 0.0F, 1.0F);
    } else if (a.visual_movement.measured_from_ground ||
               !Render::Creature::is_moving_animation(a.movement_state)) {
      a.is_in_melee_lock = true;
    }
  }
  apply_guard_shield_pose(sc, a);

  a.melee_intent = Animation::melee_intent_rotated(
      a.melee_intent, sc.layout.individuality.swing_plane_offset);
  return last_swing_is_melee;
}

auto resolve_soldier_locomotion(const SoldierScope& sc,
                                const SoldierPlacement& p,
                                const SoldierBasis& basis,
                                const SoldierPersistentState& persistent,
                                const AnimationInputs& a) -> HumanoidLocomotionState {
  const auto* transform_comp = sc.unit.transform_comp;

  HumanoidLocomotionInputs locomotion_inputs{};
  locomotion_inputs.anim = a;
  locomotion_inputs.variation = basis.variation;
  locomotion_inputs.move_speed = basis.visual_locomotion.speed;
  if (transform_comp != nullptr && transform_comp->scale.x > 1.0e-3F) {
    locomotion_inputs.body_scale = transform_comp->scale.x;
  }
  locomotion_inputs.entity_forward = basis.forward;
  locomotion_inputs.locomotion_direction = basis.visual_locomotion.direction;
  locomotion_inputs.movement_target = basis.visual_locomotion.movement_target;
  locomotion_inputs.has_movement_target = basis.visual_locomotion.has_movement_target;
  locomotion_inputs.animation_time = sc.anim.time;
  locomotion_inputs.individuality = sc.layout.individuality;
  locomotion_inputs.persistent_state = persistent.animation;
  locomotion_inputs.allow_persistent_update = sc.formation.allow_animation_persistence;
  if (a.visual_movement.measured_from_ground) {

    locomotion_inputs.move_speed = p.ground_motion.stride_speed;
    locomotion_inputs.stride_presence = ground_motion_stride_presence(
        p.ground_motion.stride_speed / locomotion_inputs.body_scale,
        p.ground_motion.running);
    locomotion_inputs.locomotion_direction =
        p.ground_motion.travelling
            ? QVector3D(p.ground_motion.travel_x, 0.0F, p.ground_motion.travel_z)
            : basis.forward;
    locomotion_inputs.movement_target = p.turn_slot_world;
    locomotion_inputs.has_movement_target =
        !p.has_shared_footsteps && p.turn_smoothing.relocating;
  }
  HumanoidLocomotionState locomotion_state =
      build_humanoid_locomotion_state(locomotion_inputs);

  // Off his feet there is no stride to draw. It goes on below, so that he lands in it.
  if (sc.anim.off_his_feet) {
    locomotion_state.move_speed = 0.0F;
    locomotion_state.has_movement_target = false;
    locomotion_state.locomotion_velocity = {};
    locomotion_state.gait.state = HumanoidMotionState::Idle;
    locomotion_state.gait.speed = 0.0F;
    locomotion_state.gait.normalized_speed = 0.0F;
    locomotion_state.gait.velocity = {};
    locomotion_state.gait.has_target = false;
    locomotion_state.gait.is_airborne = true;
  }
  if (sc.anim.astride) {
    // The stride under him is the horse's.
    locomotion_state.gait.cycle_phase = sc.unit.seat->stride_phase;
    locomotion_state.gait.run_presence = sc.unit.seat->gallop;
  }
  return locomotion_state;
}

auto resolve_soldier_construction(const SoldierScope& sc,
                                  const SoldierPersistentState& persistent,
                                  AnimationInputs& a) -> SoldierConstruction {
  using namespace Render::GL;
  ConstructionRole construction_role = ConstructionRole::None;
  if (a.is_constructing) {
    construction_role = resolve_construction_role(sc.unit.visual_spec,
                                                  sc.layout.inst_seed,
                                                  sc.unit.ctx->force_single_soldier,
                                                  a.construction_job);
  }
  Animation::HumanoidConstructionTransitionSample construction_transition{};
  if (persistent.animation != nullptr) {
    construction_transition = Animation::resolve_humanoid_construction_transition({
        .state = persistent.animation->construction_transition,
        .constructing = a.is_constructing,
        .sample_time = sc.anim.time,
        .construction_phase = a.construction_progress,
        .role = construction_role,
    });
    if (sc.formation.allow_animation_persistence) {
      persistent.animation->construction_transition = construction_transition.state;
    }
  } else if (a.is_constructing) {
    construction_transition.pose_weight = 1.0F;
    construction_transition.phase = a.construction_progress;
    construction_transition.role = construction_role;
  }
  if (construction_transition.active()) {
    construction_role = construction_transition.role;
    a.construction_progress = construction_transition.phase;
  }
  return {.role = construction_role, .blend = construction_transition.pose_weight};
}

namespace {

auto ambient_role(const HumanoidUnitSnapshot& unit) -> Animation::HumanoidAmbientRole {
  using Role = Animation::HumanoidAmbientRole;
  using Game::Units::SpawnType;
  if (unit.unit_comp == nullptr) {
    return Role::Support;
  }
  switch (unit.unit_comp->spawn_type) {
  case SpawnType::Archer:
  case SpawnType::SkeletonArcher:
  case SpawnType::CarthageBowCommander:
    return Role::Archer;
  case SpawnType::Swordsman:
  case SpawnType::SkeletonSwordsman:
  case SpawnType::Spearman:
  case SpawnType::Velites:
  case SpawnType::Slinger:
    return Role::Infantry;
  case SpawnType::Civilian:
    return Role::Civilian;
  default:
    return Role::Support;
  }
}

} // namespace

void apply_soldier_ambient_idle(const SoldierScope& sc,
                                const SoldierPersistentState& persistent,
                                bool render_has_locomotion,
                                HumanoidAnimationContext& anim_ctx) {
  const auto& u = sc.animation;
  Animation::HumanoidAmbientRuntimeState previous_ambient{};
  if (persistent.animation != nullptr) {
    previous_ambient = persistent.animation->ambient_idle;
  }
  const auto& in = anim_ctx.inputs;
  auto const* presentation = sc.unit.creature_presentation;
  auto const& movement = u.visual_movement;
  Animation::HumanoidAmbientSelectionInputs const ambient_inputs{
      .ambient_state = previous_ambient,
      .sample_time = sc.anim.time,
      .flag_rally_active = u.rally_pose.active,
      .flag_rally_phase = u.rally_pose.phase,
      .mounted = sc.unit.is_mounted_spawn,
      .role = ambient_role(sc.unit),
      .has_locomotion = render_has_locomotion || in.off_his_feet ||
                        movement.has_velocity || movement.forced_displacement ||
                        anim_ctx.gait.locomotion_presence > 0.01F,
      .attacking = in.is_attacking || in.keeps_weapon_ready() || in.is_casting ||
                   in.combat_visual.active ||
                   in.combat_phase != Render::GL::CombatAnimPhase::Idle ||
                   u.formation_fight_active || u.unit_attack_target_alive,
      .in_hold_mode = in.is_in_hold_mode || in.is_exiting_hold,
      .guarding = in.is_guarding,
      .exiting_guard = in.is_exiting_guard,
      .constructing = in.is_constructing || in.is_carrying_load ||
                      anim_ctx.construction_blend > 0.0F,
      .healing = in.is_healing,
      .hit_reacting = in.is_hit_reacting,
      .dying = in.is_dying,
      .dead = in.is_dead,
      .routing = in.is_routing,
      .has_orders = movement.has_navigation_intent || movement.has_chase_intent ||
                    movement.has_movement_target || anim_ctx.has_movement_target ||
                    (presentation != nullptr &&
                     presentation->activity.kind != Game::Systems::ActivityKind::Idle),
      .in_formation =
          (sc.unit.formation_presentation != nullptr &&
           sc.unit.formation_presentation->in_army_formation) ||
          Render::GL::in_defensive_shell(in) || sc.unit.layout_blend_ratio < 1.0F ||
          (presentation != nullptr && (presentation->formation_guard_active ||
                                       presentation->defensive_layout_locked)),
      .scripted = in.has_body_clip() || in.has_authored_action_clip || in.astride ||
                  in.simulation_owns_root_motion,
      .seed = sc.layout.inst_seed,
      .idle_duration = in.idle_duration,
  };
  auto const ambient_tick =
      Animation::resolve_humanoid_ambient_selection(ambient_inputs);

  if (sc.formation.allow_animation_persistence && persistent.animation != nullptr) {
    persistent.animation->ambient_idle = ambient_tick.state;
  }
  // On an order the transition layer already fades the last displayed pose.
  // Leave the entire incoming pose (including its idle stride base) to the order.
  if (ambient_tick.sample.active &&
      (u.rally_pose.active || Animation::humanoid_ambient_eligible(ambient_inputs))) {
    anim_ctx.ambient_idle_type = ambient_tick.sample.type;
    anim_ctx.ambient_idle_phase = ambient_tick.sample.phase;
    anim_ctx.ambient_idle_blend = ambient_tick.sample.blend;
  }
}

auto build_soldier_animation_context(const SoldierScope& sc,
                                     const SoldierPlacement& p,
                                     const SoldierBasis& basis,
                                     const SoldierPersistentState& persistent,
                                     bool render_has_locomotion,
                                     AnimationInputs& a) -> HumanoidAnimationContext {
  const auto& individuality = sc.layout.individuality;
  HumanoidLocomotionState const locomotion_state =
      resolve_soldier_locomotion(sc, p, basis, persistent, a);
  SoldierConstruction const construction =
      resolve_soldier_construction(sc, persistent, a);

  HumanoidAnimationContext anim_ctx{};
  anim_ctx.inputs = a;
  anim_ctx.support_elevation = p.elevation;
  anim_ctx.inputs.is_mounted = sc.unit.is_mounted_spawn;
  anim_ctx.variation = basis.variation;
  anim_ctx.formation = sc.unit.formation;
  anim_ctx.individuality = individuality;
  anim_ctx.jitter_seed = individuality.idle_phase_offset;

  anim_ctx.entity_forward = basis.forward;
  anim_ctx.entity_right = basis.right;
  anim_ctx.entity_up = basis.up;
  anim_ctx.locomotion_direction = locomotion_state.locomotion_direction;
  anim_ctx.yaw_degrees = p.yaw_degrees;
  anim_ctx.yaw_radians = basis.yaw_radians;
  anim_ctx.has_movement_target = locomotion_state.has_movement_target;
  anim_ctx.move_speed = locomotion_state.move_speed;
  anim_ctx.movement_target = locomotion_state.movement_target;
  anim_ctx.locomotion_velocity = locomotion_state.locomotion_velocity;
  anim_ctx.gait = locomotion_state.gait;
  anim_ctx.locomotion_cycle_time = locomotion_state.gait.cycle_time;
  anim_ctx.locomotion_phase = locomotion_state.gait.cycle_phase;
  anim_ctx.construction_role = construction.role;
  anim_ctx.construction_blend = construction.blend;
  anim_ctx.attack_phase = anim_ctx.inputs.combat_visual.attack_phase;
  anim_ctx.attack_emphasis = anim_ctx.inputs.combat_visual.attack_emphasis;
  anim_ctx.amplified_attack = false;
  anim_ctx.finisher_attack = anim_ctx.inputs.combat_visual.finisher_attack;

  apply_soldier_ambient_idle(sc, persistent, render_has_locomotion, anim_ctx);
  return anim_ctx;
}

namespace {

// Hangs him in the saddle by his hips, or puts his feet on the floor that carries him.
void seat_model(const Render::Creature::RiderSeatComponent& seat, QMatrix4x4& model) {
  if (!seat.astride) {
    model.setColumn(3, seat.frame.column(3));
    return;
  }
  auto const size = [&](int axis) {
    return model.column(axis).toVector3D().length();
  };
  auto const own = QVector3D(size(0), size(1), size(2));
  model = seat.frame;
  model.scale(own);
  model.translate(0.0F, -Animation::Rig::MountedSeat::standing_hips_y, 0.0F);
}

} // namespace

auto ground_soldier(const SoldierScope& sc,
                    const SoldierPlacement& p,
                    const SoldierBasis& basis,
                    const HumanoidAnimationContext& anim_ctx,
                    DrawContext& inst_ctx) -> SoldierGrounding {
  if (sc.unit.seat != nullptr) {
    auto const& seat = *sc.unit.seat;
    seat_model(seat, inst_ctx.model);
    if (seat.astride) {
      return {.world_already_grounded = true};
    }
    // A standing rider keeps his own heading while the boards pitch and roll.
    auto const up = QVector3D::crossProduct(seat.frame.column(2).toVector3D(),
                                            seat.frame.column(0).toVector3D());
    return {.floor_normal = up.y() > 1.0e-4F ? up / up.y() : QVector3D{}};
  }
  const DrawContext& ctx = *sc.unit.ctx;
  const auto& visual_spec = sc.unit.visual_spec;
  auto* cache = sc.cache;

  bool const prepare_shadow_grounding =
      RCP::pass_intent_from_ctx(inst_ctx) == RCP::RenderPassIntent::Shadow;
  SoldierGrounding grounding;
  grounding.world_already_grounded = ctx.skip_ground_offset || prepare_shadow_grounding;
  if (!ctx.skip_ground_offset && prepare_shadow_grounding) {
    auto const* grounding_asset =
        Render::Creature::Pipeline::CreatureAssetRegistry::instance().resolve(
            visual_spec);
    std::uint32_t const grounding_species =
        grounding_asset != nullptr ? grounding_asset->bpat_species_id
                                   : Render::Creature::Bpat::k_species_humanoid;
    auto const grounding_archetype =
        (visual_spec.archetype_id != Render::Creature::k_invalid_archetype)
            ? visual_spec.archetype_id
            : Render::Creature::ArchetypeRegistry::k_humanoid_base;
    HumanoidPose const pose{};
    float const grounded_contact_y = RCP::grounded_humanoid_contact_y(
        grounding_archetype, grounding_species, pose, anim_ctx);
    RCP::ground_model_contact_to_surface(ctx.world_view.terrain_or_empty(),
                                         inst_ctx.model,
                                         grounded_contact_y,
                                         basis.combined_height_scale,
                                         p.entity_ground_offset,
                                         p.elevation);
  } else if (!grounding.world_already_grounded) {
    // Cache the map, never a soldier's height. A wall, raft or landing can
    // change the support without changing the horizontal coordinates.
    auto const& terrain = ctx.world_view.terrain_or_empty();
    auto const origin = RCP::model_world_origin(inst_ctx.model);
    SoldierGroundSample uncached;
    auto& sample = cache != nullptr && sc.slot < cache->ground_samples.size()
                       ? cache->ground_samples[sc.slot]
                       : uncached;
    auto const revision = terrain.navigation_topology_revision();
    if (!sample.valid || sample.terrain_revision != revision ||
        sample.x != origin.x() || sample.z != origin.z()) {
      sample.x = origin.x();
      sample.z = origin.z();
      sample.terrain_revision = revision;
      sample.valid = terrain.is_initialized();
      auto const surface =
          terrain.sample_surface_height(sample.x, sample.z, origin.y());
      sample.surface_y = surface.world_y;
      sample.normal = Render::footing_normal(terrain, sample.x, sample.z, surface);
    }
    RCP::set_model_world_y(inst_ctx.model,
                           sample.surface_y + p.elevation - p.entity_ground_offset);
    if (!p.casualty_body && !sc.unit.is_mounted_spawn &&
        !(sc.presented != nullptr && sc.presented->climbing)) {
      auto const* actor = sc.unit.creature_presentation;
      bool const elevated = p.elevation > 0.0F || p.entity_ground_offset != 0.0F ||
                            (actor != nullptr && actor->jump_height_offset != 0.0F);
      if (elevated) {
        // A deck or floor has its own level, independent of the hillside below.
        grounding.floor_normal = {0.0F, 1.0F, 0.0F};
      } else if (sc.anim.simulation_owns_root_motion || sample.normal.x() != 0.0F ||
                 sample.normal.z() != 0.0F) {
        // On level ground ordinary strides and attacks already have baked
        // contacts. Solving them again turns combat recoil into foot jitter.
        grounding.floor_normal = sample.normal;
      }
    }
  }
  return grounding;
}

void apply_soldier_wading(const SoldierScope& sc,
                          const DrawContext& inst_ctx,
                          HumanoidAnimationContext& anim_ctx) {
  if (sc.unit.is_mounted_spawn || sc.unit.seat != nullptr) {
    return;
  }
  auto const& wade_terrain = sc.unit.ctx->world_view.terrain_or_empty();
  if (!wade_terrain.has_fords()) {
    return;
  }
  QVector3D const feet = RCP::model_world_origin(inst_ctx.model);
  float const depth = wade_terrain.ford_water_depth_at(feet.x(), feet.z());
  float const amount =
      std::clamp((depth - k_wade_pose_start_depth) / k_wade_pose_full_span, 0.0F, 1.0F);
  anim_ctx.inputs.is_wading = amount > 0.0F;
  anim_ctx.inputs.wade_amount = amount * amount * (3.0F - (2.0F * amount));
}

// The dodge is a leap with one turn in the air, head first the way he is going:
// a front flip running forward, a side flip strafing. The body turns about its
// own middle while that middle rides the arc of the jump, so the feet leave the
// ground at the start and find it again at the end.
void apply_dodge_leap(const Engine::Core::CreaturePresentationComponent& presentation,
                      const QVector3D& fallback_axis,
                      DrawContext& inst_ctx) {
  constexpr float k_takeoff = 0.10F;
  constexpr float k_landing = 0.92F;
  constexpr float k_apex_height = 0.44F;
  constexpr float k_body_middle = 0.50F;

  float const phase = std::clamp(presentation.dodge_phase, 0.0F, 1.0F);
  float const air =
      std::clamp((phase - k_takeoff) / (k_landing - k_takeoff), 0.0F, 1.0F);
  float const turned = air * air * (3.0F - 2.0F * air);
  float const lift = k_apex_height * 4.0F * air * (1.0F - air);

  QVector3D const root = RCP::model_world_origin(inst_ctx.model);
  QVector3D const middle = root + QVector3D(0.0F, k_body_middle, 0.0F);
  QVector3D turn_axis = QVector3D::crossProduct(
      QVector3D(0.0F, 1.0F, 0.0F),
      QVector3D(presentation.dodge_dir_x, 0.0F, presentation.dodge_dir_z));
  if (turn_axis.lengthSquared() < 1.0e-4F) {
    turn_axis = fallback_axis;
  }
  QMatrix4x4 leap;
  leap.translate(0.0F, lift, 0.0F);
  leap.translate(middle);
  leap.rotate(360.0F * turned, turn_axis.normalized());
  leap.translate(-middle);
  inst_ctx.model = leap * inst_ctx.model;
}

auto apply_commander_airborne_pose(const SoldierScope& sc,
                                   const SoldierBasis& basis,
                                   const SoldierPersistentState& persistent,
                                   DrawContext& inst_ctx) -> bool {
  const auto* presentation = sc.unit.creature_presentation;
  // What carries him has him where he is, and leaps with him on its back.
  if (presentation == nullptr || !presentation->has_commander ||
      sc.unit.seat != nullptr) {
    return false;
  }
  if (presentation->jump_height_offset != 0.0F) {
    RCP::set_model_world_y(inst_ctx.model,
                           RCP::model_world_origin(inst_ctx.model).y() +
                               presentation->jump_height_offset);
  }
  if (presentation->dodge_active) {
    apply_dodge_leap(*presentation, basis.right, inst_ctx);
  }
  // He leans into a dive and up a hillside from his feet, and never at once.
  float lean = presentation->dodge_active ? 0.0F : presentation->traversal_lean;
  if (persistent.animation != nullptr && !presentation->dodge_active) {
    constexpr float k_lean_tau = 0.06F;
    auto& shown = *persistent.animation;
    float const dt = std::clamp(sc.anim.time - shown.lean_time, 0.0F, 0.25F);
    lean = std::lerp(lean, shown.lean_degrees, std::exp(-dt / k_lean_tau));
  }
  if (persistent.animation != nullptr && sc.formation.allow_animation_persistence) {
    persistent.animation->lean_degrees = lean;
    persistent.animation->lean_time = sc.anim.time;
  }
  if (std::abs(lean) > 0.01F) {
    QVector3D const pivot = RCP::model_world_origin(inst_ctx.model);
    QMatrix4x4 tilt;
    tilt.translate(pivot);
    tilt.rotate(lean, basis.right);
    tilt.translate(-pivot);
    inst_ctx.model = tilt * inst_ctx.model;
  }
  return presentation->dodge_active;
}

void apply_casualty_settle(const SoldierScope& sc,
                           const SoldierPlacement& p,
                           float casualty_offset_y,
                           const AnimationInputs& a,
                           DrawContext& inst_ctx) {
  float const corpse_sink =
      RCP::corpse_sink_offset(RCP::CreatureKind::Humanoid, a.death_sink_progress);
  if (casualty_offset_y > 0.0F || corpse_sink < 0.0F) {
    RCP::set_model_world_y(inst_ctx.model,
                           RCP::model_world_origin(inst_ctx.model).y() +
                               casualty_offset_y + corpse_sink);
  }
  if (p.casualty_body && !sc.unit.ctx->skip_ground_offset && p.elevation == 0.0F &&
      p.entity_ground_offset == 0.0F) {

    float const fall = a.is_dead ? 1.0F : std::clamp(a.death_progress, 0.0F, 1.0F);
    Render::tilt_model_to_ground(inst_ctx.model,
                                 sc.unit.ctx->world_view.terrain_or_empty(),
                                 k_corpse_max_ground_tilt_degrees,
                                 fall * fall * (3.0F - 2.0F * fall));
  }
}

auto wanted_combat_root(const SoldierScope& sc,
                        const SoldierPlacement& p,
                        const SoldierBasis& basis,
                        const SoldierReaction& reaction) -> CombatRootPose {
  const AnimationInputs& a = reaction.anim;
  CombatRootPose pose;
  if (p.casualty_body || sc.unit.is_mounted_spawn || a.is_constructing) {
    return pose;
  }
  QVector2D const forward(basis.forward.x(), basis.forward.z());
  // A blow from nowhere in particular throws a man back.
  QVector2D const struck(a.hit_recoil_x, a.hit_recoil_z);
  QVector2D const recoil = struck.isNull() ? -forward : struck;
  auto const* directive = sc.presented;
  pose.in_a_swing = a.combat_visual.active && a.is_attacking;
  auto const motion = Animation::resolve_combat_root_motion({
      .attacking = pose.in_a_swing,
      .melee = a.combat_visual.is_melee,
      .formation_member = directive != nullptr && !sc.unit.ctx->force_single_soldier &&
                          !directive->damage_carrier,
      .phase = a.combat_visual.phase,
      .attack_phase = a.combat_visual.attack_phase,
      .attack_family = a.combat_visual.attack_family,
      .swing_outcome = a.attack_exchange_outcome,
      .hit_reacting = a.is_hit_reacting || reaction.swing_recoil_active,
      .reaction = a.hit_reaction_kind,
      .reaction_progress = a.hit_reaction_progress,
      .reaction_intensity = a.hit_reaction_intensity,
      .recoil_dir_x = recoil.x(),
      .recoil_dir_z = recoil.y(),
      .simulation_owns_lunge = a.simulation_owns_root_motion,
      .seed = sc.layout.inst_seed,
  });
  // The blade of a man in mid-blow is traced from his clip. He gives half as
  // much, so that it still cuts where it is drawn. A man locked into a shell of
  // shields does not give at all.
  bool const in_his_own_blow = a.action_owns_the_body();
  pose.give_degrees = QVector2D(motion.give_x_degrees, motion.give_z_degrees) *
                          (in_his_own_blow ? 0.5F : 1.0F - a.defensive_layout_amount) +
                      forward * a.gesture_bow;
  if (in_his_own_blow || a.is_in_hold_mode || a.astride) {
    return pose;
  }
  pose.pitch_degrees = motion.pitch_degrees;
  if (!p.lock_footing && !sc.unit.has_shared_formation_layout) {
    pose.offset = QVector2D(motion.world_offset_x, motion.world_offset_z) +
                  forward * motion.forward_offset;
  }
  return pose;
}

auto apply_soldier_combat_root(const SoldierScope& sc,
                               const SoldierPlacement& p,
                               const SoldierBasis& basis,
                               const SoldierPersistentState& persistent,
                               const SoldierReaction& reaction,
                               DrawContext& inst_ctx) -> QVector2D {
  CombatRootPose pose = wanted_combat_root(sc, p, basis, reaction);
  if (persistent.animation != nullptr) {
    auto& last = persistent.animation->combat_root;
    CombatRootMemory const now =
        last ? follow_combat_root(*last, pose, sc.anim.time)
             : CombatRootMemory{.time = sc.anim.time, .wanted = pose};
    pose = now.shown();
    if (sc.formation.allow_animation_persistence) {
      last = now;
    }
  }
  if (p.lock_footing) {
    pose.offset = {};
  }
  if (pose.offset.lengthSquared() > 1.0e-8F || std::abs(pose.pitch_degrees) > 0.01F) {
    QVector3D const feet = RCP::model_world_origin(inst_ctx.model);
    QMatrix4x4 root;
    root.translate(feet + QVector3D(pose.offset.x(), 0.0F, pose.offset.y()));
    root.rotate(pose.pitch_degrees, basis.right);
    root.translate(-feet);
    inst_ctx.model = root * inst_ctx.model;
  }

  constexpr float k_least_bend_degrees = 0.05F;
  if (pose.give_degrees.length() < k_least_bend_degrees) {
    return {};
  }
  QVector3D const give(pose.give_degrees.x(), 0.0F, pose.give_degrees.y());
  auto const along = [&](int axis) {
    return QVector3D::dotProduct(inst_ctx.model.column(axis).toVector3D().normalized(),
                                 give);
  };
  return {along(0), along(2)};
}

auto select_soldier_animation(const SoldierScope& sc,
                              const DrawContext& inst_ctx,
                              const AnimationInputs& a,
                              bool world_already_grounded,
                              const RCP::CreatureLodDecision& lod_decision,
                              const HumanoidAnimationContext& anim_ctx)
    -> RCP::CreatureGraphOutput {
  const DrawContext& ctx = *sc.unit.ctx;
  auto* cache = sc.cache;
  std::uint32_t const inst_seed = sc.layout.inst_seed;

  RCP::CreatureGraphInputs graph_inputs{};
  graph_inputs.ctx = &inst_ctx;
  graph_inputs.anim = &a;
  graph_inputs.entity = ctx.entity;
  graph_inputs.unit = sc.unit.unit_comp;
  graph_inputs.transform = sc.unit.transform_comp;
  auto graph_output = RCP::build_base_graph_output(graph_inputs, lod_decision);
  graph_output.instance_index = static_cast<std::uint16_t>(sc.idx);
  graph_output.spec = sc.unit.visual_spec;
  graph_output.seed = inst_seed;
  graph_output.world_already_grounded = world_already_grounded;

  bool const selection_steady = humanoid_selection_is_steady(anim_ctx);
  SoldierSelectionCache* selection_slot =
      (cache != nullptr && sc.slot < cache->selection_cache.size())
          ? &cache->selection_cache[sc.slot]
          : nullptr;
  bool const selection_refresh_due =
      ((sc.frame_index + inst_seed) % k_selection_refresh_period) == 0U;
  bool const reuse_cached_selection =
      selection_steady && !selection_refresh_due && selection_slot != nullptr &&
      selection_slot->valid &&
      selection_slot->archetype == graph_output.spec.archetype_id &&
      selection_slot->movement_state ==
          static_cast<std::uint8_t>(anim_ctx.inputs.movement_state);
  if (reuse_cached_selection) {
    auto selection = selection_slot->selection;
    selection.phase = RCP::humanoid_phase_for_state(anim_ctx, selection.state);
    graph_output.humanoid_selection = selection;
    return graph_output;
  }

  graph_output.humanoid_selection = RCP::resolve_humanoid_animation_selection(
      graph_output.spec, anim_ctx, graph_output.seed, &sc.unit.variant);
  if (selection_slot != nullptr) {
    auto const& resolved = *graph_output.humanoid_selection;
    bool const single_clip =
        !resolved.full_body_blend.active() && !resolved.upper_body_overlay.active();
    selection_slot->valid = selection_steady && single_clip;
    if (selection_slot->valid) {
      selection_slot->archetype = graph_output.spec.archetype_id;
      selection_slot->movement_state =
          static_cast<std::uint8_t>(anim_ctx.inputs.movement_state);
      selection_slot->selection = *graph_output.humanoid_selection;
    }
  }
  return graph_output;
}

auto melee_windup_progress(const AnimationInputs& inputs) -> float {
  using Render::GL::CombatAnimPhase;
  if (!inputs.has_authored_action_phase || !inputs.is_melee || !inputs.is_attacking ||
      inputs.is_hit_reacting || inputs.is_dying || inputs.is_dead) {
    return 0.0F;
  }
  switch (inputs.combat_phase) {
  case CombatAnimPhase::WindUp:
    return inputs.combat_phase_progress;
  case CombatAnimPhase::Strike:
  case CombatAnimPhase::Impact:
  case CombatAnimPhase::Recover:
  case CombatAnimPhase::Reposition:
    return 1.0F;
  default:
    return 0.0F;
  }
}

void apply_soldier_transition_link(const SoldierScope& sc,
                                   const SoldierPersistentState& persistent,
                                   RCP::CreatureGraphOutput& graph_output,
                                   HumanoidAnimationContext& anim_ctx) {
  if (persistent.animation == nullptr) {
    return;
  }
  auto const transition = RCP::apply_humanoid_transition_continuity(
      *graph_output.humanoid_selection,
      persistent.animation->transition,
      {.time = sc.anim.time,
       .persist = sc.formation.allow_animation_persistence,
       .hit_reaction = anim_ctx.inputs.is_hit_reacting,
       .dying = anim_ctx.inputs.is_dying || anim_ctx.inputs.is_dead,
       .working =
           anim_ctx.inputs.is_constructing ||
           anim_ctx.construction_role != Animation::HumanoidConstructionRole::None,
       .melee_windup_progress = melee_windup_progress(anim_ctx.inputs)});
  if (transition.link_weight > 0.0F) {
    anim_ctx.inputs.action_link_weight = transition.link_weight;
  }
}

void advance_soldier_full_body(const SoldierScope& sc,
                               const SoldierPersistentState& persistent,
                               RCP::CreatureGraphOutput& graph_output) {
  if (persistent.animation == nullptr || !graph_output.humanoid_selection.has_value()) {
    return;
  }
  auto& layer = graph_output.humanoid_selection->full_body_blend;
  Render::Creature::PlaybackLayerRequest target{};
  if (layer.active() && layer.clip_id.has_value()) {
    target = {.archetype = layer.archetype,
              .state = layer.state,
              .phase = layer.phase,
              .weight = layer.weight,
              .clip_variant = layer.clip_variant,
              .clip_id = *layer.clip_id,
              .mode = layer.mode};
  }
  auto const shown =
      RCP::advance_humanoid_full_body(target,
                                      persistent.animation->full_body,
                                      sc.anim.time,
                                      sc.formation.allow_animation_persistence);
  if (shown.active()) {
    layer.weight = shown.weight;
  }
}

void advance_soldier_overlay(const SoldierScope& sc,
                             const SoldierPersistentState& persistent,
                             bool dodging,
                             const HumanoidAnimationContext& anim_ctx,
                             RCP::CreatureGraphOutput& graph_output) {
  if (persistent.animation == nullptr) {
    return;
  }
  auto& overlay = graph_output.humanoid_selection->upper_body_overlay;
  Render::Creature::PlaybackLayerRequest target{};
  if (overlay.active() && overlay.clip_id.has_value()) {
    target = {.archetype = overlay.archetype,
              .state = overlay.state,
              .phase = overlay.phase,
              .weight = overlay.weight,
              .clip_variant = overlay.clip_variant,
              .clip_id = *overlay.clip_id,
              .mode = overlay.mode,
              .stride_blend = overlay.stride_blend};
  }
  auto const& in = anim_ctx.inputs;
  bool const combat_pose = in.is_attacking || in.is_guarding || in.is_hit_reacting;
  bool const owns_full_body =
      in.is_dying || in.is_dead || in.is_hit_reacting || in.is_attacking ||
      in.is_guarding || in.is_exiting_guard || in.is_in_hold_mode ||
      Render::GL::in_defensive_shell(in) || dodging || in.off_his_feet;
  auto const shown = RCP::advance_humanoid_overlay(
      target,
      persistent.animation->overlay,
      {.time = sc.anim.time,
       .persist = sc.formation.allow_animation_persistence,
       .combat_pose = combat_pose,
       .full_body_takeover = owns_full_body && !target.active(),
       .formation_fight = sc.animation.formation_fight_active,
       .timed_melee_gesture = in.timed_melee_gesture()});
  overlay = {};
  if (shown.active()) {
    overlay.archetype = shown.archetype;
    overlay.state = shown.state;
    overlay.phase = shown.phase;
    overlay.clip_variant = shown.clip_variant;
    overlay.clip_id = shown.clip_id;
    overlay.mode = shown.mode;
    overlay.stride_blend = shown.stride_blend;
    overlay.weight = shown.weight;
  }
}

} // namespace instance_prepare_detail

} // namespace Render::Humanoid
