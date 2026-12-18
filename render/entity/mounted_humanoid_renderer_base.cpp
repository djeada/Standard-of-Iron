#include "render/entity/mounted_humanoid_renderer_base.h"

#include <QQuaternion>
#include <QVector3D>

#include <algorithm>
#include <cmath>

#include "animation/bpat/bpat_format.h"
#include "animation/bpat/bpat_registry.h"
#include "game/core/component_core.h"
#include "game/core/entity.h"
#include "render/creature/archetype_registry.h"
#include "render/creature/horse/horse_anatomy_bake.h"
#include "render/creature/horse/horse_motion.h"
#include "render/creature/horse/prepare.h"
#include "render/creature/humanoid/pipeline/humanoid_playback.h"
#include "render/creature/humanoid/pipeline/humanoid_render_batch.h"
#include "render/creature/humanoid/runtime/body_frame_resolver.h"
#include "render/creature/humanoid/runtime/frame_control.h"
#include "render/creature/humanoid/runtime/mounted_swordsman_pose.h"
#include "render/creature/humanoid/schema/skeleton_schema.h"
#include "render/creature/pipeline/creature_asset.h"
#include "render/creature/pipeline/creature_render_graph.h"
#include "render/creature/pipeline/humanoid_animation_selection.h"
#include "render/creature/pipeline/lod_decision.h"
#include "render/creature/pipeline/preparation_common.h"
#include "render/creature/quadruped/mount_scale.h"
#include "render/creature/species/animation_state_components.h"
#include "render/frame/graphics_settings.h"
#include "render/frame/palette.h"
#include "render/frame/visibility_budget.h"
#include "render/math/creature_math_utils.h"
#include "scene/camera.h"

namespace Render::GL {

namespace {

[[nodiscard]] auto is_runtime_prewarm(const DrawContext& ctx) noexcept -> bool {
  return ctx.template_prewarm ||
         (!ctx.allow_template_cache && ctx.suppress_animation_state_persistence);
}

auto rider_mount_frame(const MountedAttachmentFrame& mount) noexcept -> QMatrix4x4 {
  QMatrix4x4 local;
  local.setColumn(0, QVector4D(mount.seat_right, 0.0F));
  local.setColumn(1, QVector4D(mount.seat_up, 0.0F));
  local.setColumn(2, QVector4D(mount.seat_forward, 0.0F));
  local.setColumn(3, QVector4D(mount.seat_position, 1.0F));
  return local;
}

auto rider_root_transform(Render::Creature::ArchetypeId archetype_id,
                          Render::Creature::Pipeline::CreatureAssetId asset_id,
                          const HumanoidAnimationContext& anim) noexcept
    -> std::optional<QMatrix4x4> {
  auto const* asset =
      Render::Creature::Pipeline::CreatureAssetRegistry::instance().get(asset_id);
  std::uint32_t const species_id = asset != nullptr
                                       ? asset->bpat_species_id
                                       : Render::Creature::Bpat::k_species_humanoid;

  auto const playback = Render::Creature::Pipeline::humanoid_bpat_playback_for_anim(
      archetype_id, species_id, anim);
  if (!playback.has_value()) {
    return std::nullopt;
  }
  auto const* blob = Render::Creature::Bpat::BpatRegistry::instance().blob(species_id);
  if (blob == nullptr || playback->clip_id >= blob->clip_count()) {
    return std::nullopt;
  }

  auto const clip = blob->clip(playback->clip_id);
  if (clip.frame_count == 0U) {
    return std::nullopt;
  }
  auto const root_index =
      static_cast<std::uint32_t>(Render::Humanoid::HumanoidBone::Root);
  if (blob->bone_count() <= root_index || blob->bind_palette().empty()) {
    return std::nullopt;
  }
  return blob->bone_global_matrix(clip.frame_offset + playback->frame_in_clip,
                                  root_index);
}

auto rider_local_world_from_mount(
    const MountedAttachmentFrame& mount,
    const Render::Creature::Pipeline::UnitVisualSpec& spec,
    const HumanoidAnimationContext& anim) noexcept -> QMatrix4x4 {
  QMatrix4x4 const seat_frame = rider_mount_frame(mount);
  auto const root =
      rider_root_transform(spec.archetype_id, spec.creature_asset_id, anim);
  if (!root.has_value()) {
    return seat_frame;
  }
  bool invertible = false;
  QMatrix4x4 const root_inverse = root->inverted(&invertible);
  return invertible ? seat_frame * root_inverse : seat_frame;
}

auto rider_transform(const MountedAttachmentFrame& mount,
                     const HorseProfile& profile,
                     const Render::Creature::Pipeline::UnitVisualSpec& spec,
                     const HumanoidAnimationContext& anim,
                     float riding_weight) noexcept -> QMatrix4x4 {
  if (!anim.inputs.is_dying && !anim.inputs.is_dead) {
    return rider_local_world_from_mount(mount, spec, anim);
  }

  // The unseat clip already rolls the rider onto his side. Transfer the
  // pelvis from the saddle to that clip over the first half second, then
  // leave the body where it landed, independent of the horse's idle motion.
  auto const rest = compute_mount_frame(profile);
  QVector3D landing =
      rest.seat_position + rest.seat_right * (profile.dims.body_width * 1.15F);
  landing.setY(0.0F);
  constexpr float k_landing_phase = 0.40F;
  float const t =
      anim.inputs.is_dead
          ? 1.0F
          : std::clamp(anim.inputs.death_progress / k_landing_phase, 0.0F, 1.0F);
  QMatrix4x4 local;
  if (t >= 1.0F) {
    local.translate(landing);
    return local;
  }
  auto const saddle = rider_local_world_from_mount(mount, spec, anim);
  QVector3D const from = saddle.column(3).toVector3D();
  float const slide = t * (2.0F - t);
  QVector3D offset = from + (landing - from) * slide;
  // The outgoing riding pose still includes the saddle height.
  offset.setY(from.y() * (1.0F - t * t) * (1.0F - riding_weight));
  local.translate(offset);
  local.rotate(QQuaternion::slerp(
      QQuaternion::fromRotationMatrix(saddle.normalMatrix()), QQuaternion(), slide));
  return local;
}

} // namespace

MountedHumanoidRendererBase::MountedHumanoidRendererBase() = default;

void MountedHumanoidRendererBase::rebuild_mounted_visual_spec() {
  m_mounted_visual_spec.rider = visual_spec();
  m_mounted_visual_spec.rider.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  if (m_mounted_visual_spec.rider.archetype_id ==
      Render::Creature::k_invalid_archetype) {
    m_mounted_visual_spec.rider.archetype_id =
        Render::Creature::ArchetypeRegistry::k_rider_base;
  }
  m_mounted_visual_spec.mount.kind = Render::Creature::Pipeline::CreatureKind::Horse;
  m_mounted_visual_spec.mount.archetype_id = m_mount_archetype_id;
  m_mounted_visual_spec.mount.debug_name = m_mount_debug_name;
  m_mounted_visual_spec.mount_socket = Render::Creature::k_invalid_socket;
}

auto MountedHumanoidRendererBase::get_scaled_horse_dimensions(uint32_t seed) const
    -> HorseDimensions {
  HorseDimensions dims = make_horse_dimensions(seed);
  scale_horse_dimensions(dims, get_mount_scale());
  return dims;
}

auto MountedHumanoidRendererBase::resolve_entity_ground_offset(
    const DrawContext& ctx,
    Engine::Core::UnitComponent* unit_comp,
    Engine::Core::TransformComponent* transform_comp) const -> float {
  (void)unit_comp;

  uint32_t horse_seed = 0U;
  if (ctx.entity != nullptr) {
    horse_seed = Render::Creature::stable_entity_seed(ctx.entity->get_id());
  }

  HorseDimensions const dims = get_scaled_horse_dimensions(horse_seed);
  float offset = -dims.barrel_center_y;
  if (transform_comp != nullptr) {
    offset *= transform_comp->scale.y;
  }
  return offset;
}

namespace {

void apply_nation_horse_coat(const DrawContext& ctx,
                             std::uint32_t soldier_seed,
                             HorseVariant& variant) {
  if (ctx.entity == nullptr) {
    return;
  }
  const auto* unit = ctx.entity->get_component<Engine::Core::UnitComponent>();
  if (unit == nullptr) {
    return;
  }
  // The company shares a cached anatomy. Vary only the copied coat,
  // keeping bays and greys distinct even at formation distance.
  const float tone = Render::Creature::hash01(soldier_seed ^ 0xC047U);
  if (unit->nation_id != Game::Systems::NationID::Carthage) {
    variant.coat_color *= 0.72F + tone * 1.28F;
    variant.muzzle_color *= 0.85F + tone * 0.55F;
    return;
  }
  variant.coat_kind = HorseCoatKind::DappleGrey;
  variant.coat_color = QVector3D(0.70F, 0.66F, 0.58F) * (0.78F + tone * 0.38F);
  variant.mane_color = QVector3D(0.20F, 0.18F, 0.16F) * (0.72F + tone * 0.56F);
  variant.tail_color = variant.mane_color;
  variant.muzzle_color = QVector3D(0.34F, 0.30F, 0.27F);
}

} // namespace

void MountedHumanoidRendererBase::resolve_mount_render_state(
    const DrawContext& ctx,
    std::uint32_t seed,
    const HumanoidVariant& variant,
    const HumanoidAnimationContext& anim_ctx,
    bool use_cached_profile,
    HorseProfile& profile,
    HorseDimensions& dims,
    MountedAttachmentFrame& mount,
    HorseMotionSample& motion) const {
  const AnimationInputs& anim = anim_ctx.inputs;

  std::uint32_t horse_seed = seed;
  if (ctx.entity != nullptr) {
    horse_seed = Render::Creature::stable_entity_seed(ctx.entity->get_id());
  }

  dims = get_scaled_horse_dimensions(horse_seed);
  if (use_cached_profile) {
    profile = Render::Creature::get_or_bake_horse_anatomy(ctx.entity,
                                                          horse_seed,
                                                          variant.palette.leather,
                                                          variant.palette.cloth,
                                                          get_mount_scale())
                  .profile;
  } else {
    profile =
        make_horse_profile(horse_seed, variant.palette.leather, variant.palette.cloth);
    profile.dims = dims;
  }
  apply_nation_horse_coat(ctx, seed, profile.variant);
  dims = profile.dims;
  mount = compute_mount_frame(profile);
  auto* company = Engine::Core::get_or_add_component<
      Render::Creature::HorseCompanyAnimationStateComponent>(ctx.entity);
  motion = evaluate_horse_motion(
      profile,
      anim,
      anim_ctx,
      company != nullptr ? &company->horse(ctx.soldier_index) : nullptr,
      Render::Creature::Quadruped::mount_model_scale(ctx.world, ctx.entity));
  (void)apply_authored_horse_mount_pose(motion, mount);
}

void MountedHumanoidRendererBase::ensure_prepare_components(
    Engine::Core::Entity& entity) const {
  HumanoidRendererBase::ensure_prepare_components(entity);
  Engine::Core::get_or_add_component<
      Render::Creature::HorseCompanyAnimationStateComponent>(entity);
  Engine::Core::get_or_add_component<Render::Creature::HorseAnatomyComponent>(entity);
}

auto MountedHumanoidRendererBase::resolve_mount_lod(const DrawContext& ctx) const
    -> Render::Creature::CreatureLOD {
  namespace RCP = Render::Creature::Pipeline;

  if (is_runtime_prewarm(ctx) && !ctx.force_quadruped_lod) {
    return Render::Creature::CreatureLOD::Minimal;
  }

  const auto lod_config = RCP::horse_lod_config_from_settings();
  RCP::CreatureGraphInputs inputs{};
  inputs.ctx = &ctx;
  inputs.entity = ctx.entity;
  inputs.has_camera = (ctx.camera != nullptr);
  if (ctx.force_quadruped_lod) {
    inputs.forced_lod =
        static_cast<Render::Creature::CreatureLOD>(ctx.forced_quadruped_lod);
  }
  if (ctx.camera != nullptr) {
    const QVector3D horse_world_pos = ctx.model.map(QVector3D(0.0F, 0.0F, 0.0F));
    inputs.camera_distance = (horse_world_pos - ctx.camera->get_position()).length();
  }

  if (lod_config.apply_visibility_budget && !ctx.force_quadruped_lod &&
      ctx.camera != nullptr) {
    const auto distance_lod =
        RCP::select_distance_lod(inputs.camera_distance, lod_config.thresholds);
    if (distance_lod == Render::Creature::CreatureLOD::Full) {
      const auto granted = ctx.visibility_budget != nullptr
                               ? ctx.visibility_budget->request_quadruped_lod(
                                     Render::Creature::CreatureLOD::Full)
                               : Render::Creature::CreatureLOD::Full;
      inputs.budget_grant_full = (granted == Render::Creature::CreatureLOD::Full);
    }
  }

  const auto decision = RCP::evaluate_creature_lod(inputs, lod_config);
  return decision.culled ? Render::Creature::CreatureLOD::Culled
                         : static_cast<Render::Creature::CreatureLOD>(decision.lod);
}

void MountedHumanoidRendererBase::append_companion_preparation(
    const DrawContext& ctx,
    const HumanoidVariant& variant,
    const HumanoidPose& pose,
    const HumanoidAnimationContext& anim_ctx,
    std::uint32_t seed,
    Render::Creature::CreatureLOD lod,
    const Render::Creature::Pipeline::HumanoidAnimationSelection* resolved_selection,
    Render::Creature::Pipeline::CreaturePreparationResult& out) const {
  (void)pose;
  if (!is_runtime_prewarm(ctx) && (lod == Render::Creature::CreatureLOD::Minimal ||
                                   lod == Render::Creature::CreatureLOD::Culled)) {
    return;
  }

  HorseProfile profile{};
  HorseDimensions dims{};
  MountedAttachmentFrame mount{};
  HorseMotionSample motion{};
  resolve_mount_render_state(
      ctx, seed, variant, anim_ctx, true, profile, dims, mount, motion);
  QMatrix4x4 const grounded_horse_world =
      Render::Horse::grounded_horse_world(ctx, anim_ctx.inputs, motion);

  Render::Horse::prepare_horse_render(mounted_visual_spec().mount,
                                      ctx,
                                      anim_ctx.inputs,
                                      anim_ctx,
                                      profile,
                                      &motion,
                                      resolve_mount_lod(ctx),
                                      out,
                                      seed,
                                      &grounded_horse_world);

  auto* unit_comp = ctx.entity != nullptr
                        ? ctx.entity->get_component<Engine::Core::UnitComponent>()
                        : nullptr;
  if (unit_comp != nullptr && !unit_comp->render_rider) {
    return;
  }

  DrawContext rider_ctx = ctx;
  rider_ctx.model = grounded_horse_world;

  namespace RCP = Render::Creature::Pipeline;
  RCP::CreatureGraphInputs rider_inputs{};
  rider_inputs.ctx = &rider_ctx;
  rider_inputs.anim = &anim_ctx.inputs;
  rider_inputs.entity = ctx.entity;
  RCP::CreatureLodDecision rider_lod{};
  if (is_runtime_prewarm(ctx) && !ctx.force_humanoid_lod) {
    rider_lod.lod = Render::Creature::CreatureLOD::Minimal;
  } else if (ctx.force_humanoid_lod) {
    rider_lod.lod = ctx.forced_humanoid_lod;
  } else {
    rider_lod.lod = lod;
  }
  auto rider_output = RCP::build_base_graph_output(rider_inputs, rider_lod);
  rider_output.instance_index = ctx.soldier_index;
  rider_output.spec = RCP::finalize_visible_humanoid_spec(
      RCP::resolve_unit_visual_spec(mounted_visual_spec().rider, variant),
      anim_ctx.inputs,
      Render::Creature::is_moving_animation(anim_ctx.inputs.movement_state));
  rider_output.seed = seed;
  rider_output.world_already_grounded = true;
  rider_output.humanoid_selection =
      resolved_selection != nullptr
          ? *resolved_selection
          : RCP::resolve_humanoid_animation_selection(
                rider_output.spec, anim_ctx, rider_output.seed, &variant);
  rider_output.world_matrix =
      rider_ctx.model *
      rider_transform(mount,
                      profile,
                      rider_output.spec,
                      anim_ctx,
                      rider_output.humanoid_selection->transition.lower_body_weight);
  add_humanoid(out.bodies, rider_output, pose, variant, anim_ctx);
}

} // namespace Render::GL
