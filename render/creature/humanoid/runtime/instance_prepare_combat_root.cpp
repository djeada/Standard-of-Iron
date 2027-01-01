#include <cmath>

#include "animation/combat_root_motion_manifest.h"
#include "render/creature/humanoid/runtime/instance_prepare_stages.h"

namespace Render::Humanoid::instance_prepare_detail {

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
      .recoil_twist = a.hit_twist,
      .simulation_owns_lunge = a.simulation_owns_root_motion,
      .seed = sc.layout.inst_seed,
  });
  // The blade of a man in mid-blow is traced from his clip. He gives half as
  // much, so that it still cuts where it is drawn. A man locked into a shell of
  // shields does not give at all.
  bool const in_his_own_blow = a.action_owns_the_body();
  float const gives = in_his_own_blow ? 0.5F : 1.0F - a.defensive_layout_amount;
  pose.give_degrees =
      (QVector2D(motion.give_x_degrees, motion.give_z_degrees) * gives) +
      (forward * a.gesture_bow);
  pose.turn_degrees = motion.turn_degrees * gives;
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
                               DrawContext& inst_ctx) -> TrunkGive {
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

  constexpr float k_least_degrees = 0.05F;
  TrunkGive trunk;
  if (std::abs(pose.turn_degrees) >= k_least_degrees) {
    trunk.turn_degrees = pose.turn_degrees;
  }
  if (pose.give_degrees.length() < k_least_degrees) {
    return trunk;
  }
  QVector3D const give(pose.give_degrees.x(), 0.0F, pose.give_degrees.y());
  auto const along = [&](int axis) {
    return QVector3D::dotProduct(inst_ctx.model.column(axis).toVector3D().normalized(),
                                 give);
  };
  trunk.bend_degrees = {along(0), along(2)};
  return trunk;
}

} // namespace Render::Humanoid::instance_prepare_detail
