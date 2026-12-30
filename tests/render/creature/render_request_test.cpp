

#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <thread>
#include <utility>
#include <vector>

#include "animation/bpat/bpat_format.h"
#include "animation/bpat/bpat_registry.h"
#include "animation/clip_manifest.h"
#include "animation/pose_manifest.h"
#include "render/creature/archetype_registry.h"
#include "render/creature/elephant/elephant_spec.h"
#include "render/creature/gpu/rigged_mesh_cache.h"
#include "render/creature/horse/horse_spec.h"
#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/humanoid_types.h"
#include "render/creature/humanoid/pipeline/humanoid_render_batch.h"
#include "render/creature/humanoid/schema/skeleton_schema.h"
#include "render/creature/humanoid_clip_ids.h"
#include "render/creature/pipeline/creature_asset.h"
#include "render/creature/pipeline/creature_pipeline.h"
#include "render/creature/pipeline/creature_submission_context.h"
#include "render/creature/pipeline/deferred_poses.h"
#include "render/creature/pipeline/humanoid_animation_selection.h"
#include "render/creature/pipeline/preparation_common.h"
#include "render/creature/pipeline/prepared_submit.h"
#include "render/creature/pose_intent.h"
#include "render/creature/render_request.h"
#include "render/creature/wildlife/sheep_build.h"
#include "render/frame/submitter.h"
#include "render/geom/detail_view.h"
#include "render/geom/packed_pose.h"
#include "tests/render/test_asset_paths.h"

namespace {

using Render::Creature::AnimationStateId;
using Render::Creature::ArchetypeDescriptor;
using Render::Creature::ArchetypeRegistry;
using Render::Creature::CreatureRenderRequest;
using Render::Creature::Pipeline::CreatureKind;
using Render::Creature::Pipeline::CreaturePipeline;
using namespace Render::Creature::Bpat;

TEST(SheepAnimation, GrazeHeadUsesLongEasedTransitionsAndAStableHold) {
  using Render::Wildlife::sheep_graze_amount;

  EXPECT_FLOAT_EQ(sheep_graze_amount(0.0F), 0.0F);
  EXPECT_GT(sheep_graze_amount(0.10F), 0.0F);
  EXPECT_LT(sheep_graze_amount(0.10F), sheep_graze_amount(0.20F));
  EXPECT_FLOAT_EQ(sheep_graze_amount(0.30F), 1.0F);
  EXPECT_FLOAT_EQ(sheep_graze_amount(0.50F), 1.0F);
  EXPECT_FLOAT_EQ(sheep_graze_amount(0.70F), 1.0F);
  EXPECT_GT(sheep_graze_amount(0.80F), sheep_graze_amount(0.90F));
  EXPECT_NEAR(sheep_graze_amount(0.999F), 0.0F, 1.0e-4F);
  EXPECT_FLOAT_EQ(sheep_graze_amount(1.0F), 0.0F);

  float maximum_frame_step = 0.0F;
  float previous = sheep_graze_amount(0.0F);
  for (int frame = 1; frame <= 120; ++frame) {
    float const current = sheep_graze_amount(static_cast<float>(frame) / 120.0F);
    maximum_frame_step = std::max(maximum_frame_step, std::fabs(current - previous));
    previous = current;
  }
  EXPECT_LT(maximum_frame_step, 0.08F)
      << "the baked head pose still changes too much between adjacent frames";

  auto const& manifest = *Render::Wildlife::breed_assets(CreatureKind::Sheep).recipe;
  auto const graze =
      std::find_if(manifest.clips.begin(), manifest.clips.end(), [](auto const& clip) {
        return clip.name == std::string_view("graze");
      });
  ASSERT_NE(graze, manifest.clips.end());
  EXPECT_GE(graze->frame_count, 120U);
  EXPECT_GE(static_cast<float>(graze->frame_count) / graze->fps, 5.0F);
}

auto animation_state_for_index(std::size_t index) -> AnimationStateId {
  return static_cast<AnimationStateId>(index);
}

class CountingSubmitter : public Render::GL::ISubmitter {
public:
  std::uint32_t mesh_calls{0};
  std::uint32_t rigged_calls{0};
  std::vector<float> rigged_world_y;
  std::vector<float> rigged_world_z;
  std::vector<QMatrix4x4> last_bone_palette;

  void mesh(Render::GL::Mesh*,
            const QMatrix4x4&,
            const QVector3D&,
            Render::GL::Texture*,
            float,
            int) override {
    ++mesh_calls;
  }
  void rigged(const Render::GL::RiggedCreatureCmd& cmd) override {
    ++rigged_calls;
    rigged_world_y.push_back(cmd.world.column(3).y());
    rigged_world_z.push_back(cmd.world.column(3).z());
    last_bone_palette.assign(cmd.bone_palette, cmd.bone_palette + cmd.bone_count);
  }
  void cylinder(
      const QVector3D&, const QVector3D&, float, const QVector3D&, float) override {}
  void ground_marker(const Render::GL::GroundMarkerCmd&) override {}
  void grid(const QMatrix4x4&, const QVector3D&, float, float, float) override {}
  void healing_beam(const QVector3D&,
                    const QVector3D&,
                    const QVector3D&,
                    float,
                    float,
                    float,
                    float) override {}
  void healer_aura(const QVector3D&, const QVector3D&, float, float, float) override {}
  void combat_dust(const QVector3D&, const QVector3D&, float, float, float) override {}
  void stone_impact(const QVector3D&, const QVector3D&, float, float, float) override {}
  void mode_indicator(const QMatrix4x4&, int, const QVector3D&, float) override {}
};

TEST(ArchetypeRegistryBaseline, HasThreeSpeciesArchetypes) {
  const auto& reg = ArchetypeRegistry::instance();
  ASSERT_GE(reg.size(), 3U);

  EXPECT_EQ(reg.species(ArchetypeRegistry::k_humanoid_base), CreatureKind::Humanoid);
  EXPECT_EQ(reg.species(ArchetypeRegistry::k_horse_base), CreatureKind::Horse);
  EXPECT_EQ(reg.species(ArchetypeRegistry::k_elephant_base), CreatureKind::Elephant);
}

TEST(ArchetypeRegistryBaseline, IdleClipIsZeroForEverySpecies) {
  const auto& reg = ArchetypeRegistry::instance();
  EXPECT_EQ(reg.bpat_clip(ArchetypeRegistry::k_humanoid_base, AnimationStateId::Idle),
            0U);
  EXPECT_EQ(reg.bpat_clip(ArchetypeRegistry::k_horse_base, AnimationStateId::Idle), 0U);
  EXPECT_EQ(reg.bpat_clip(ArchetypeRegistry::k_elephant_base, AnimationStateId::Idle),
            0U);
}

TEST(ArchetypeRegistryBaseline, UnknownArchetypeReturnsUnmappedClip) {
  const auto& reg = ArchetypeRegistry::instance();
  EXPECT_EQ(reg.bpat_clip(9999, AnimationStateId::Idle),
            ArchetypeDescriptor::k_unmapped_clip);
  EXPECT_EQ(reg.get(9999), nullptr);
}

TEST(ArchetypeRegistryBaseline, VariantCountsReflectBakedClipFamilies) {
  const auto& reg = ArchetypeRegistry::instance();
  EXPECT_EQ(reg.clip_variant_count(ArchetypeRegistry::k_humanoid_base,
                                   AnimationStateId::AttackSword),
            Animation::k_humanoid_attack_sword_variant_count);
  EXPECT_EQ(reg.clip_variant_count(ArchetypeRegistry::k_rider_base,
                                   AnimationStateId::AttackSword),
            Animation::k_humanoid_riding_sword_variant_count);
  EXPECT_EQ(reg.clip_variant_count(ArchetypeRegistry::k_humanoid_base,
                                   AnimationStateId::AttackBow),
            1U);
  EXPECT_EQ(
      reg.clip_variant_count(ArchetypeRegistry::k_rider_base, AnimationStateId::Die),
      1U);
  EXPECT_EQ(reg.clip_variant_count(ArchetypeRegistry::k_humanoid_base,
                                   AnimationStateId::Idle),
            Animation::k_humanoid_idle_variant_count);
}

TEST(ArchetypeRegistryBaseline, BaselineArchetypesUseAnimationCoreManifests) {
  const auto& reg = ArchetypeRegistry::instance();
  auto const assert_manifest = [&reg](Render::Creature::ArchetypeId archetype,
                                      const Animation::ClipManifest& manifest) {
    for (std::size_t i = 0; i < Animation::state_count(); ++i) {
      auto const state = animation_state_for_index(i);
      auto const expected_clip = manifest.clips[i] == Animation::k_unmapped_clip
                                     ? ArchetypeDescriptor::k_unmapped_clip
                                     : manifest.clips[i];
      EXPECT_EQ(reg.bpat_clip(archetype, state), expected_clip) << "state index " << i;
      EXPECT_EQ(reg.clip_variant_count(archetype, state), manifest.variant_counts[i])
          << "state index " << i;
    }
  };

  assert_manifest(ArchetypeRegistry::k_humanoid_base,
                  Animation::humanoid_clip_manifest());
  assert_manifest(ArchetypeRegistry::k_rider_base, Animation::rider_clip_manifest());
  assert_manifest(ArchetypeRegistry::k_horse_base, Animation::horse_clip_manifest());
  assert_manifest(ArchetypeRegistry::k_elephant_base,
                  Animation::elephant_clip_manifest());
}

TEST(AnimationCorePoseManifest, RenderPoseResolutionUsesAnimationCoreStates) {
  for (std::size_t i = 0; i < Animation::pose_intent_count(); ++i) {
    auto const intent = static_cast<Render::Creature::PoseIntent>(i);
    auto const render_pose = Render::Creature::resolve_pose_for_intent(intent);
    auto const semantic_pose =
        Animation::resolve_pose(static_cast<Animation::PoseIntent>(i));

    EXPECT_EQ(render_pose.animation_state, semantic_pose.animation_state)
        << "pose intent index " << i;
    EXPECT_EQ(render_pose.animation.action, semantic_pose.semantic.action)
        << "pose intent index " << i;
    EXPECT_EQ(render_pose.animation.stance, semantic_pose.semantic.stance)
        << "pose intent index " << i;
    EXPECT_EQ(render_pose.animation.locomotion, semantic_pose.semantic.locomotion)
        << "pose intent index " << i;
  }
}

TEST(ArchetypeRegistryBaseline, IdleVariantsResolveToAmbientIdleClips) {
  const auto& reg = ArchetypeRegistry::instance();
  EXPECT_EQ(reg.resolve_bpat_clip(
                ArchetypeRegistry::k_humanoid_base, AnimationStateId::Idle, 0U),
            Render::Creature::k_humanoid_idle_clip);
  EXPECT_EQ(reg.resolve_bpat_clip(
                ArchetypeRegistry::k_humanoid_base, AnimationStateId::Idle, 1U),
            Render::Creature::k_humanoid_idle_squat_clip);
  EXPECT_EQ(reg.resolve_bpat_clip(
                ArchetypeRegistry::k_humanoid_base, AnimationStateId::Idle, 2U),
            Render::Creature::k_humanoid_idle_jump_clip);
  EXPECT_EQ(reg.resolve_bpat_clip(
                ArchetypeRegistry::k_humanoid_base, AnimationStateId::Idle, 3U),
            Render::Creature::k_humanoid_idle_weapon_clip);
  EXPECT_EQ(reg.resolve_bpat_clip(
                ArchetypeRegistry::k_humanoid_base, AnimationStateId::Idle, 4U),
            Render::Creature::k_humanoid_idle_weave_clip);
}

TEST(ArchetypeRegistryBaseline, ResolveBpatClipClampsInsideClipFamily) {
  const auto& reg = ArchetypeRegistry::instance();
  EXPECT_EQ(reg.resolve_bpat_clip(
                ArchetypeRegistry::k_humanoid_base, AnimationStateId::AttackSword, 2U),
            Render::Creature::k_humanoid_attack_sword_c_clip);
  EXPECT_EQ(reg.resolve_bpat_clip(
                ArchetypeRegistry::k_humanoid_base, AnimationStateId::AttackSword, 99U),
            Render::Creature::k_humanoid_attack_sword_c_clip);
  EXPECT_EQ(reg.resolve_bpat_clip(
                ArchetypeRegistry::k_rider_base, AnimationStateId::AttackSword, 0U),
            Render::Creature::k_humanoid_riding_sword_strike_clip);
  EXPECT_EQ(reg.resolve_bpat_clip(
                ArchetypeRegistry::k_rider_base, AnimationStateId::AttackSword, 99U),
            Render::Creature::k_humanoid_riding_sword_strike_clip);
  EXPECT_EQ(
      reg.resolve_bpat_clip(ArchetypeRegistry::k_rider_base, AnimationStateId::Die, 3U),
      Render::Creature::k_humanoid_die_mounted_clip);
  EXPECT_EQ(reg.resolve_bpat_clip(
                ArchetypeRegistry::k_rider_base, AnimationStateId::Dead, 3U),
            Render::Creature::k_humanoid_dead_mounted_clip);
}

TEST(ArchetypeRegistryBaseline, RpgSwordStatesResolveToDedicatedClips) {
  const auto& reg = ArchetypeRegistry::instance();
  EXPECT_EQ(reg.resolve_bpat_clip(ArchetypeRegistry::k_humanoid_base,
                                  AnimationStateId::RpgSwordSlashLeft,
                                  99U),
            Render::Creature::k_humanoid_rpg_sword_slash_left_clip);
  EXPECT_EQ(reg.resolve_bpat_clip(ArchetypeRegistry::k_humanoid_base,
                                  AnimationStateId::RpgSwordSlashRight,
                                  99U),
            Render::Creature::k_humanoid_rpg_sword_slash_right_clip);
  EXPECT_EQ(reg.resolve_bpat_clip(ArchetypeRegistry::k_humanoid_base,
                                  AnimationStateId::RpgSwordOverhead,
                                  99U),
            Render::Creature::k_humanoid_rpg_sword_overhead_clip);
  EXPECT_EQ(reg.resolve_bpat_clip(ArchetypeRegistry::k_humanoid_base,
                                  AnimationStateId::RpgSwordThrust,
                                  99U),
            Render::Creature::k_humanoid_rpg_sword_thrust_clip);
  EXPECT_EQ(reg.resolve_bpat_clip(ArchetypeRegistry::k_humanoid_base,
                                  AnimationStateId::RpgSwordFinisher,
                                  99U),
            Render::Creature::k_humanoid_rpg_sword_finisher_clip);
}

TEST(HumanoidAnimationSelection, NamedRpgSwordAttackSelectsDedicatedClip) {
  Render::Creature::Pipeline::UnitVisualSpec spec{};
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.is_attacking = true;
  anim.inputs.is_melee = true;
  anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Sword;
  anim.inputs.has_sword_attack_animation = true;
  anim.inputs.sword_attack_animation = Animation::SwordAttackAnimation::RpgThrust;
  anim.attack_phase = 0.46F;

  auto const selection =
      Render::Creature::Pipeline::resolve_humanoid_animation_selection(spec, anim, 0U);
  EXPECT_EQ(selection.state, AnimationStateId::RpgSwordThrust);
  ASSERT_TRUE(selection.clip_id.has_value());
  EXPECT_EQ(*selection.clip_id, Render::Creature::k_humanoid_rpg_sword_thrust_clip);
  EXPECT_EQ(selection.clip_variant, 0U);
}

TEST(HumanoidAnimationSelection, AuthoredMountedClipOverridesGenericActionState) {
  Render::Creature::Pipeline::UnitVisualSpec spec{};
  spec.archetype_id = ArchetypeRegistry::k_rider_base;

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.is_mounted = true;
  anim.inputs.is_attacking = true;
  anim.inputs.is_melee = true;
  anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Spear;
  anim.inputs.has_authored_action_clip = true;
  anim.inputs.authored_action_clip =
      Render::Creature::k_humanoid_riding_spear_thrust_clip;
  anim.inputs.authored_action_phase = 0.63F;
  anim.attack_phase = 0.12F;

  auto const selection =
      Render::Creature::Pipeline::resolve_humanoid_animation_selection(spec, anim, 0U);
  ASSERT_TRUE(selection.clip_id.has_value());
  EXPECT_EQ(*selection.clip_id, Render::Creature::k_humanoid_riding_spear_thrust_clip);
  EXPECT_FLOAT_EQ(selection.phase, 0.63F);
  EXPECT_EQ(selection.clip_variant, 0U);
}

TEST(HumanoidAnimationSelection, MovingMountedActionKeepsAuthoredPrimaryClip) {
  Render::Creature::Pipeline::UnitVisualSpec spec{};
  spec.archetype_id = ArchetypeRegistry::k_rider_base;

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.is_mounted = true;
  anim.inputs.is_attacking = true;
  anim.inputs.is_melee = true;
  anim.inputs.movement_state = Render::Creature::MovementAnimationState::Run;
  anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Spear;
  anim.inputs.has_authored_action_clip = true;
  anim.inputs.authored_action_clip =
      Render::Creature::k_humanoid_riding_spear_thrust_clip;
  anim.inputs.authored_action_phase = 0.58F;
  anim.inputs.combat_visual.authoritative = true;
  anim.inputs.combat_visual.active = true;
  anim.inputs.combat_visual.prioritize_action_over_locomotion = true;
  anim.inputs.combat_visual.is_melee = true;
  anim.inputs.combat_visual.phase =
      Render::Creature::CombatVisualTransactionPhase::Strike;
  anim.inputs.combat_visual.phase_progress = 0.5F;
  anim.inputs.combat_visual.attack_family = Animation::CombatAttackFamily::Spear;

  auto const selection =
      Render::Creature::Pipeline::resolve_humanoid_animation_selection(spec, anim, 0U);
  EXPECT_FALSE(selection.upper_body_overlay.active());
  ASSERT_TRUE(selection.clip_id.has_value());
  EXPECT_EQ(*selection.clip_id, Render::Creature::k_humanoid_riding_spear_thrust_clip);
  EXPECT_FLOAT_EQ(selection.phase, 0.58F);
}

TEST(HumanoidAnimationSelection, AuthoredActionClipSurvivesUpperBodyLayerSelection) {
  Render::Creature::Pipeline::UnitVisualSpec spec{};
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.is_attacking = true;
  anim.inputs.is_melee = true;
  anim.inputs.movement_state = Render::Creature::MovementAnimationState::Run;
  anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Spear;
  anim.inputs.has_authored_action_clip = true;
  anim.inputs.authored_action_clip =
      Render::Creature::k_humanoid_riding_spear_thrust_clip;
  anim.inputs.authored_action_phase = 0.58F;
  anim.inputs.combat_visual.authoritative = true;
  anim.inputs.combat_visual.active = true;
  anim.inputs.combat_visual.prioritize_action_over_locomotion = true;
  anim.inputs.combat_visual.is_melee = true;
  anim.inputs.combat_visual.phase =
      Render::Creature::CombatVisualTransactionPhase::Strike;
  anim.inputs.combat_visual.phase_progress = 0.5F;
  anim.inputs.combat_visual.attack_family = Animation::CombatAttackFamily::Spear;

  auto const selection =
      Render::Creature::Pipeline::resolve_humanoid_animation_selection(spec, anim, 0U);
  ASSERT_TRUE(selection.upper_body_overlay.active());
  ASSERT_TRUE(selection.upper_body_overlay.clip_id.has_value());
  EXPECT_EQ(*selection.upper_body_overlay.clip_id,
            Render::Creature::k_humanoid_riding_spear_thrust_clip);
  EXPECT_FLOAT_EQ(selection.upper_body_overlay.phase, 0.58F);
}

TEST(HumanoidAnimationSelection, GestureWhileWalkingKeepsTheWalkingLegs) {
  Render::Creature::Pipeline::UnitVisualSpec spec{};
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.movement_state = Render::Creature::MovementAnimationState::Walk;
  anim.inputs.body_clip = Animation::k_humanoid_gesture_first_clip;
  anim.inputs.body_clip_phase = 0.4F;

  auto const selection =
      Render::Creature::Pipeline::resolve_humanoid_animation_selection(spec, anim, 0U);
  ASSERT_TRUE(selection.clip_id.has_value());
  EXPECT_NE(*selection.clip_id, Animation::k_humanoid_gesture_first_clip);
  ASSERT_TRUE(selection.upper_body_overlay.active());
  ASSERT_TRUE(selection.upper_body_overlay.clip_id.has_value());
  EXPECT_EQ(*selection.upper_body_overlay.clip_id,
            Animation::k_humanoid_gesture_first_clip);
  EXPECT_FLOAT_EQ(selection.upper_body_overlay.phase, 0.4F);
}

TEST(HumanoidAnimationSelection, GestureStandingStillPlaysFullBody) {
  Render::Creature::Pipeline::UnitVisualSpec spec{};
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.body_clip = Animation::k_humanoid_gesture_first_clip;
  anim.inputs.body_clip_phase = 0.4F;

  auto const selection =
      Render::Creature::Pipeline::resolve_humanoid_animation_selection(spec, anim, 0U);
  ASSERT_TRUE(selection.clip_id.has_value());
  EXPECT_EQ(*selection.clip_id, Animation::k_humanoid_gesture_first_clip);
  EXPECT_FALSE(selection.upper_body_overlay.active());
}

TEST(SubmitRequests, EmptySpanProducesZeroStats) {
  CreaturePipeline const pipeline;
  CountingSubmitter sink;
  const auto stats = pipeline.submit_requests({}, sink);
  EXPECT_EQ(stats.entities_submitted, 0U);
  EXPECT_EQ(sink.rigged_calls, 0U);
  EXPECT_EQ(sink.mesh_calls, 0U);
}

TEST(SubmitPreparation, RequestOnlyPreparationStillDrawsBodies) {
  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found";
  }

  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(reg.load_species(k_species_humanoid, root + "/humanoid.bpat"));

  Render::Creature::Pipeline::CreaturePreparationResult prep;
  CreatureRenderRequest req{};
  req.archetype = ArchetypeRegistry::k_humanoid_base;
  req.state = AnimationStateId::Idle;
  req.lod = Render::Creature::CreatureLOD::Full;
  prep.bodies.add_request(req);

  CountingSubmitter sink;
  Render::Creature::Pipeline::submit_preparation(prep, sink);

  EXPECT_EQ(sink.rigged_calls, 1U);
  EXPECT_EQ(sink.mesh_calls, 0U);
}

TEST(SubmitPreparation, ShadowRequestsAreSkipped) {
  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found";
  }

  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(reg.load_species(k_species_humanoid, root + "/humanoid.bpat"));

  Render::Creature::Pipeline::CreaturePreparationResult prep;
  CreatureRenderRequest req{};
  req.archetype = ArchetypeRegistry::k_humanoid_base;
  req.state = AnimationStateId::Idle;
  req.lod = Render::Creature::CreatureLOD::Full;
  req.pass = Render::Creature::Pipeline::RenderPassIntent::Shadow;
  prep.bodies.add_request(req);

  CountingSubmitter sink;
  Render::Creature::Pipeline::submit_preparation(prep, sink);

  EXPECT_EQ(sink.rigged_calls, 0U);
  EXPECT_EQ(sink.mesh_calls, 0U);
}

TEST(SubmitPreparation, ExplicitMainRequestDoesNotDependOnShadowRows) {
  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found";
  }

  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(reg.load_species(k_species_humanoid, root + "/humanoid.bpat"));

  Render::Creature::Pipeline::CreaturePreparationResult prep;
  Render::Creature::Pipeline::CreatureGraphOutput output{};
  output.spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  output.lod = Render::Creature::CreatureLOD::Full;
  output.pass_intent = Render::Creature::Pipeline::RenderPassIntent::Shadow;

  Render::GL::HumanoidPose const pose{};
  Render::GL::HumanoidVariant const variant{};
  Render::GL::HumanoidAnimationContext const anim{};
  add_humanoid(prep.bodies, output, pose, variant, anim);

  CreatureRenderRequest req{};
  req.archetype = ArchetypeRegistry::k_humanoid_base;
  req.state = AnimationStateId::Idle;
  req.lod = Render::Creature::CreatureLOD::Full;
  req.pass = Render::Creature::Pipeline::RenderPassIntent::Main;
  prep.bodies.add_request(req);

  CountingSubmitter sink;
  Render::Creature::Pipeline::submit_preparation(prep, sink);

  EXPECT_EQ(sink.rigged_calls, 1U);
  EXPECT_EQ(sink.mesh_calls, 0U);
}

TEST(SubmitRequests, BillboardLodCountsButDoesNotDraw) {
  CreaturePipeline const pipeline;
  CountingSubmitter sink;

  CreatureRenderRequest req{};
  req.archetype = ArchetypeRegistry::k_humanoid_base;
  req.state = AnimationStateId::Idle;
  req.lod = Render::Creature::CreatureLOD::Culled;
  req.world.setToIdentity();

  std::array<CreatureRenderRequest, 1> reqs{req};
  const auto stats = pipeline.submit_requests(reqs, sink);

  EXPECT_EQ(stats.entities_submitted, 1U);
  EXPECT_EQ(stats.lod_billboard, 1U);
  EXPECT_EQ(sink.rigged_calls, 0U);
}

TEST(SubmitRequests, UnknownArchetypeIsSkippedSafely) {
  CreaturePipeline const pipeline;
  CountingSubmitter sink;

  CreatureRenderRequest req{};
  req.archetype = 9999;
  req.state = AnimationStateId::Idle;
  req.lod = Render::Creature::CreatureLOD::Full;

  std::array<CreatureRenderRequest, 1> reqs{req};
  const auto stats = pipeline.submit_requests(reqs, sink);

  EXPECT_EQ(stats.entities_submitted, 1U);
  EXPECT_EQ(sink.rigged_calls, 0U);
}

TEST(SubmitRequests, BatchOfMixedRequestsCountsCorrectly) {
  CreaturePipeline const pipeline;
  CountingSubmitter sink;

  std::array<CreatureRenderRequest, 4> reqs{};
  reqs[0].archetype = ArchetypeRegistry::k_humanoid_base;
  reqs[0].state = AnimationStateId::Walk;
  reqs[0].lod = Render::Creature::CreatureLOD::Full;
  reqs[1].archetype = ArchetypeRegistry::k_horse_base;
  reqs[1].state = AnimationStateId::Run;
  reqs[1].lod = Render::Creature::CreatureLOD::Minimal;
  reqs[2].archetype = ArchetypeRegistry::k_elephant_base;
  reqs[2].state = AnimationStateId::Idle;
  reqs[2].lod = Render::Creature::CreatureLOD::Minimal;
  reqs[3].archetype = ArchetypeRegistry::k_humanoid_base;
  reqs[3].state = AnimationStateId::Hold;
  reqs[3].lod = Render::Creature::CreatureLOD::Culled;

  const auto stats = pipeline.submit_requests(reqs, sink);
  EXPECT_EQ(stats.entities_submitted, 4U);
  EXPECT_EQ(stats.lod_full, 1U);
  EXPECT_EQ(stats.lod_minimal, 2U);
  EXPECT_EQ(stats.lod_billboard, 1U);
}

TEST(SubmitRequests, AbsoluteWorldKeepsMountedPairsSeparatedInsideOneUnit) {
  CreaturePipeline const pipeline;
  CountingSubmitter sink;

  std::array<CreatureRenderRequest, 4> reqs{};

  reqs[0].archetype = ArchetypeRegistry::k_horse_base;
  reqs[0].state = AnimationStateId::Run;
  reqs[0].lod = Render::Creature::CreatureLOD::Full;
  reqs[0].entity_id = 77U;
  reqs[0].seed = 1001U;
  reqs[0].world_already_grounded = true;
  reqs[0].world.translate(0.0F, 1.0F, 0.0F);

  reqs[1].archetype = ArchetypeRegistry::k_horse_base;
  reqs[1].state = AnimationStateId::Run;
  reqs[1].lod = Render::Creature::CreatureLOD::Full;
  reqs[1].entity_id = 77U;
  reqs[1].seed = 2002U;
  reqs[1].world_already_grounded = true;
  reqs[1].world.translate(0.0F, 2.0F, 0.0F);

  reqs[2].archetype = ArchetypeRegistry::k_humanoid_base;
  reqs[2].state = AnimationStateId::Run;
  reqs[2].lod = Render::Creature::CreatureLOD::Full;
  reqs[2].entity_id = 77U;
  reqs[2].seed = 1001U;
  reqs[2].world_already_grounded = true;
  reqs[2].world.translate(0.0F, 1.75F, 0.10F);

  reqs[3].archetype = ArchetypeRegistry::k_humanoid_base;
  reqs[3].state = AnimationStateId::Run;
  reqs[3].lod = Render::Creature::CreatureLOD::Full;
  reqs[3].entity_id = 77U;
  reqs[3].seed = 2002U;
  reqs[3].world_already_grounded = true;
  reqs[3].world.translate(0.0F, 2.75F, 0.25F);

  const auto stats = pipeline.submit_requests(reqs, sink);

  EXPECT_EQ(stats.entities_submitted, 4U);
  EXPECT_EQ(sink.rigged_calls, 4U);
  std::sort(sink.rigged_world_y.begin(), sink.rigged_world_y.end());
  ASSERT_EQ(sink.rigged_world_y.size(), 4U);
  EXPECT_NEAR(sink.rigged_world_y[1] - sink.rigged_world_y[0], 0.75F, 1.0e-4F);
  EXPECT_NEAR(sink.rigged_world_y[3] - sink.rigged_world_y[2], 0.75F, 1.0e-4F);
  EXPECT_NEAR(sink.rigged_world_y[2] - sink.rigged_world_y[0], 1.0F, 1.0e-4F);
  EXPECT_TRUE(std::any_of(sink.rigged_world_z.begin(),
                          sink.rigged_world_z.end(),
                          [](float z) { return std::fabs(z - 0.10F) < 1.0e-4F; }));
  EXPECT_TRUE(std::any_of(sink.rigged_world_z.begin(),
                          sink.rigged_world_z.end(),
                          [](float z) { return std::fabs(z - 0.25F) < 1.0e-4F; }));
}

TEST(SubmitRequests, MountPosedClipDoesNotSinkCreatureUnderTheTerrain) {

  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found";
  }
  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(reg.load_species(k_species_humanoid, root + "/humanoid.bpat"));
  auto const* blob = reg.blob(k_species_humanoid);
  ASSERT_NE(blob, nullptr);
  ASSERT_LT(Render::Creature::k_humanoid_riding_idle_clip, blob->clip_count());
  ASSERT_EQ(blob->clip(Render::Creature::k_humanoid_riding_idle_clip).name,
            "riding_idle");

  CreaturePipeline const pipeline;
  CountingSubmitter sink;

  std::array<CreatureRenderRequest, 1> reqs{};
  reqs[0].archetype = ArchetypeRegistry::k_humanoid_base;
  reqs[0].state = AnimationStateId::Idle;
  reqs[0].lod = Render::Creature::CreatureLOD::Full;
  reqs[0].clip_id = Render::Creature::k_humanoid_riding_idle_clip;

  const auto stats = pipeline.submit_requests(reqs, sink);
  ASSERT_EQ(stats.entities_submitted, 1U);
  ASSERT_EQ(sink.rigged_world_y.size(), 1U);

  EXPECT_GT(sink.rigged_world_y[0], -0.5F)
      << "mount-posed clip sank the creature by its saddle height";
  EXPECT_NEAR(sink.rigged_world_y[0], 0.0F, 1.0e-3F);
}

TEST(SubmitRequests, RootCreaturesUseClipFootContactForWorldHeight) {
  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found";
  }

  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(reg.load_species(k_species_humanoid, root + "/humanoid.bpat"));
  ASSERT_TRUE(reg.load_species(k_species_horse, root + "/horse.bpat"));
  ASSERT_TRUE(reg.load_species(k_species_elephant, root + "/elephant.bpat"));

  auto const* humanoid_blob = reg.blob(k_species_humanoid);
  auto const* horse_blob = reg.blob(k_species_horse);
  auto const* elephant_blob = reg.blob(k_species_elephant);
  ASSERT_NE(humanoid_blob, nullptr);
  ASSERT_NE(horse_blob, nullptr);
  ASSERT_NE(elephant_blob, nullptr);

  CreaturePipeline const pipeline;
  CountingSubmitter sink;

  std::array<CreatureRenderRequest, 3> reqs{};
  reqs[0].archetype = ArchetypeRegistry::k_humanoid_base;
  reqs[0].state = AnimationStateId::Idle;
  reqs[0].lod = Render::Creature::CreatureLOD::Full;
  reqs[1].archetype = ArchetypeRegistry::k_horse_base;
  reqs[1].state = AnimationStateId::Idle;
  reqs[1].lod = Render::Creature::CreatureLOD::Full;
  reqs[2].archetype = ArchetypeRegistry::k_elephant_base;
  reqs[2].state = AnimationStateId::Idle;
  reqs[2].lod = Render::Creature::CreatureLOD::Full;

  const auto stats = pipeline.submit_requests(reqs, sink);

  ASSERT_EQ(stats.entities_submitted, 3U);
  ASSERT_EQ(sink.rigged_calls, 3U);
  ASSERT_EQ(sink.rigged_world_y.size(), 3U);

  float const humanoid_contact =
      palette_contact_y(CreatureKind::Humanoid, humanoid_blob->frame_palette_view(0));
  float const horse_contact =
      palette_contact_y(CreatureKind::Horse, horse_blob->frame_palette_view(0));
  float const elephant_contact =
      palette_contact_y(CreatureKind::Elephant, elephant_blob->frame_palette_view(0));

  EXPECT_NEAR(sink.rigged_world_y[0], -humanoid_contact, 1.0e-4F);
  EXPECT_NEAR(sink.rigged_world_y[1], -horse_contact, 1.0e-4F);
  EXPECT_NEAR(sink.rigged_world_y[2], -elephant_contact, 1.0e-4F);
}

TEST(SubmitRequests, BakedContactTableMatchesPaletteComputationForEveryFrame) {
  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found";
  }

  auto& reg = BpatRegistry::instance();
  struct SpeciesCase {
    std::uint32_t species;
    const char* file;
    CreatureKind kind;
  };
  for (auto const& c :
       {SpeciesCase{k_species_humanoid, "/humanoid.bpat", CreatureKind::Humanoid},
        SpeciesCase{k_species_horse, "/horse.bpat", CreatureKind::Horse},
        SpeciesCase{k_species_wolf, "/wolf.bpat", CreatureKind::Wolf},
        SpeciesCase{k_species_monkey, "/monkey.bpat", CreatureKind::Monkey}}) {
    ASSERT_TRUE(reg.load_species(c.species, root + c.file));
    auto const* blob = reg.blob(c.species);
    ASSERT_NE(blob, nullptr);
    auto const contacts = blob->frame_contacts();
    ASSERT_EQ(contacts.size(), blob->frame_total()) << c.file;
    for (std::uint32_t f = 0; f < blob->frame_total(); ++f) {
      auto const palette = blob->frame_palette_view(f);
      EXPECT_NEAR(contacts[f].sole_y,
                  Render::Creature::Pipeline::palette_contact_y(c.kind, palette),
                  1.0e-5F)
          << c.file << " frame " << f;
      EXPECT_NEAR(contacts[f].foot_y,
                  Render::Creature::Pipeline::palette_foot_contact_y(c.kind, palette),
                  1.0e-5F)
          << c.file << " frame " << f;
    }
  }
}

TEST(SubmitRequests, ScaledRunnersKeepTheFlightBetweenSteps) {
  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found";
  }
  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(reg.load_species(k_species_humanoid, root + "/humanoid.bpat"));
  auto const* blob = reg.blob(k_species_humanoid);
  ASSERT_NE(blob, nullptr);

  CreaturePipeline const pipeline;
  std::array<CreatureRenderRequest, 1> requests{};
  auto& req = requests.front();
  req.archetype = ArchetypeRegistry::k_humanoid_base;
  req.lod = Render::Creature::CreatureLOD::Full;
  req.world.scale(0.55F);
  for (auto state : {AnimationStateId::Walk, AnimationStateId::Run}) {
    req.state = state;
    auto const clip =
        blob->clip(state == AnimationStateId::Walk ? Animation::k_humanoid_walk_clip
                                                   : Animation::k_humanoid_run_clip);
    float highest = 0.0F;
    for (unsigned frame = 0; frame < clip.frame_count; ++frame) {
      req.phase = static_cast<float>(frame) / clip.frame_count;
      CountingSubmitter sink;
      pipeline.submit_requests(requests, sink);
      ASSERT_EQ(sink.rigged_world_y.size(), 1U);
      float const sole = blob->frame_contacts()[clip.frame_offset + frame].sole_y;
      float const clearance = sink.rigged_world_y.front() + 0.55F * sole;
      EXPECT_GE(clearance, -0.0001F);
      highest = std::max(highest, clearance);
    }
    if (state == AnimationStateId::Walk) {
      EXPECT_NEAR(highest, 0.0F, 0.0001F);
    } else {
      EXPECT_GT(highest, 0.01F);
    }
  }
}

TEST(SubmitRequests, GroundedRootCreaturesPreserveProvidedWorldHeight) {
  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found";
  }

  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(reg.load_species(k_species_humanoid, root + "/humanoid.bpat"));

  CreaturePipeline const pipeline;
  CountingSubmitter sink;

  CreatureRenderRequest req{};
  req.archetype = ArchetypeRegistry::k_humanoid_base;
  req.state = AnimationStateId::Idle;
  req.lod = Render::Creature::CreatureLOD::Full;
  req.world.translate(0.0F, 2.75F, 0.0F);
  req.world_already_grounded = true;

  std::array<CreatureRenderRequest, 1> reqs{req};
  const auto stats = pipeline.submit_requests(reqs, sink);

  ASSERT_EQ(stats.entities_submitted, 1U);
  ASSERT_EQ(sink.rigged_calls, 1U);
  ASSERT_EQ(sink.rigged_world_y.size(), 1U);
  EXPECT_NEAR(sink.rigged_world_y[0], 2.75F, 1.0e-4F);
}

TEST(SubmitRequests, ExplicitSwordAssetUsesSwordReadyHumanoidPalette) {
  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found";
  }

  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(reg.load_species(k_species_humanoid, root + "/humanoid.bpat"));
  ASSERT_TRUE(
      reg.load_species(k_species_humanoid_sword, root + "/humanoid_sword.bpat"));

  auto make_request = [](Render::Creature::Pipeline::CreatureAssetId asset_id) {
    CreatureRenderRequest req{};
    req.archetype = ArchetypeRegistry::k_humanoid_base;
    req.state = AnimationStateId::Walk;
    req.phase = 0.25F;
    req.lod = Render::Creature::CreatureLOD::Full;
    req.creature_asset_id = asset_id;
    return req;
  };

  CreaturePipeline const pipeline;
  CountingSubmitter default_sink;
  std::array<CreatureRenderRequest, 1> default_reqs{
      make_request(Render::Creature::Pipeline::k_humanoid_asset)};
  pipeline.submit_requests(default_reqs, default_sink);

  CountingSubmitter sword_sink;
  std::array<CreatureRenderRequest, 1> sword_reqs{
      make_request(Render::Creature::Pipeline::k_humanoid_sword_asset)};
  pipeline.submit_requests(sword_reqs, sword_sink);

  ASSERT_EQ(default_sink.rigged_calls, 1U);
  ASSERT_EQ(sword_sink.rigged_calls, 1U);
  ASSERT_GT(default_sink.last_bone_palette.size(),
            static_cast<std::size_t>(Render::Humanoid::HumanoidBone::HandR));
  ASSERT_EQ(default_sink.last_bone_palette.size(), sword_sink.last_bone_palette.size());

  auto const hand_r_index =
      static_cast<std::size_t>(Render::Humanoid::HumanoidBone::HandR);

  QVector3D const bind_hand_r =
      Render::Humanoid::humanoid_bind_palette()[hand_r_index].column(3).toVector3D();
  QVector3D const default_hand_r =
      default_sink.last_bone_palette[hand_r_index].map(bind_hand_r);
  QVector3D const sword_hand_r =
      sword_sink.last_bone_palette[hand_r_index].map(bind_hand_r);
  EXPECT_GT(sword_hand_r.z(), default_hand_r.z());
  EXPECT_GT((sword_hand_r - default_hand_r).length(), 0.05F);
}

TEST(SubmitRequests, InterpolatedHandBoneRemainsRigidForShieldAttachments) {
  auto const root = TestAssets::find_creature_assets_dir("humanoid_sword.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found";
  }

  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(
      reg.load_species(k_species_humanoid_sword, root + "/humanoid_sword.bpat"));

  CreatureRenderRequest req{};
  req.archetype = ArchetypeRegistry::k_humanoid_base;
  req.creature_asset_id = Render::Creature::Pipeline::k_humanoid_sword_asset;
  req.state = AnimationStateId::AttackSword;
  req.phase = 0.437F;
  req.lod = Render::Creature::CreatureLOD::Full;

  CreaturePipeline const pipeline;
  CountingSubmitter sink;
  std::array<CreatureRenderRequest, 1> requests{req};
  pipeline.submit_requests(requests, sink);

  ASSERT_EQ(sink.rigged_calls, 1U);
  auto const hand_l = static_cast<std::size_t>(Render::Humanoid::HumanoidBone::HandL);
  ASSERT_GT(sink.last_bone_palette.size(), hand_l);
  auto const& skin = sink.last_bone_palette[hand_l];
  QVector3D const x = skin.column(0).toVector3D();
  QVector3D const y = skin.column(1).toVector3D();
  QVector3D const z = skin.column(2).toVector3D();
  EXPECT_NEAR(x.length(), 1.0F, 1.0e-4F);
  EXPECT_NEAR(y.length(), 1.0F, 1.0e-4F);
  EXPECT_NEAR(z.length(), 1.0F, 1.0e-4F);
  EXPECT_NEAR(QVector3D::dotProduct(x, y), 0.0F, 1.0e-4F);
  EXPECT_NEAR(QVector3D::dotProduct(x, z), 0.0F, 1.0e-4F);
  EXPECT_NEAR(QVector3D::dotProduct(y, z), 0.0F, 1.0e-4F);
}

class PaletteKeepingSubmitter : public CountingSubmitter {
public:
  std::vector<Render::GL::RiggedCreatureCmd> commands;
  Render::GL::RiggedMeshCache rigged_meshes;
  Render::GL::Shader* shader{nullptr};
  Render::Creature::Pipeline::CreatureSubmissionContext submission{rigged_meshes,
                                                                   shader};

  void rigged(const Render::GL::RiggedCreatureCmd& cmd) override {
    commands.push_back(cmd);
  }
  auto creature_submission() noexcept
      -> Render::Creature::Pipeline::CreatureSubmissionContext* override {
    return &submission;
  }
};

TEST(SubmitRequests, SoldiersPlacedOnAnotherThreadAreDrawnTheSame) {
  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found";
  }
  ASSERT_TRUE(BpatRegistry::instance().load_species(k_species_humanoid,
                                                    root + "/humanoid.bpat"));

  using Render::Creature::Pipeline::CreaturePreparationResult;
  constexpr std::size_t k_soldiers = 12U;
  const auto prepare = [](CreaturePreparationResult& preparation) {
    for (std::size_t i = 0; i < k_soldiers; ++i) {
      CreatureRenderRequest req;
      req.archetype = ArchetypeRegistry::k_humanoid_base;
      req.creature_asset_id = Render::Creature::Pipeline::k_humanoid_asset;
      req.lod = Render::Creature::CreatureLOD::Full;
      req.entity_id = 7001U;
      req.instance_index = static_cast<std::uint16_t>(i);
      req.state = AnimationStateId::Walk;
      req.phase = static_cast<float>(i) / static_cast<float>(k_soldiers);
      req.world.translate(static_cast<float>(i), 0.0F, 0.0F);
      req.floor_normal = QVector3D(0.2F, 1.0F, 0.0F).normalized();
      if (i == 3U) {
        req.pass = Render::Creature::Pipeline::RenderPassIntent::Shadow;
      }
      preparation.bodies.add_request(std::move(req));
    }
  };

  CreaturePreparationResult at_once;
  prepare(at_once);
  PaletteKeepingSubmitter expected;
  auto const expected_stats =
      Render::Creature::Pipeline::submit_preparation(at_once, expected);

  CreaturePreparationResult ahead;
  prepare(ahead);
  std::thread([&ahead] {
    CreaturePipeline::place_requests(
        ahead.bodies.requests(), Render::GL::DetailView{}, ahead.placed);
  }).join();
  ASSERT_EQ(ahead.placed.each.size(), k_soldiers);
  PaletteKeepingSubmitter actual;
  auto const stats = Render::Creature::Pipeline::submit_preparation(ahead, actual);

  // The one who only casts a shadow is not among them.
  EXPECT_EQ(stats.entities_submitted, k_soldiers - 1U);
  EXPECT_EQ(stats.entities_submitted, expected_stats.entities_submitted);
  ASSERT_EQ(actual.commands.size(), expected.commands.size());
  ASSERT_GE(actual.commands.size(), k_soldiers - 1U);
  for (std::size_t i = 0; i < actual.commands.size(); ++i) {
    EXPECT_EQ(actual.commands[i].mesh, expected.commands[i].mesh);
    EXPECT_EQ(actual.commands[i].world, expected.commands[i].world) << "soldier " << i;
    EXPECT_EQ(actual.commands[i].bone_count, expected.commands[i].bone_count);
  }
}

TEST(SubmitRequests, DeferredPosesMatchThePosesComposedDuringSubmission) {
  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found";
  }
  ASSERT_TRUE(BpatRegistry::instance().load_species(k_species_humanoid,
                                                    root + "/humanoid.bpat"));

  // Enough soldiers for several batches, each between two clips.
  constexpr std::size_t k_soldiers = 80U;
  std::vector<CreatureRenderRequest> requests(k_soldiers);
  for (std::size_t i = 0; i < requests.size(); ++i) {
    auto const share = static_cast<float>(i + 1U) / static_cast<float>(k_soldiers + 1U);
    auto& req = requests[i];
    req.archetype = ArchetypeRegistry::k_humanoid_base;
    req.creature_asset_id = Render::Creature::Pipeline::k_humanoid_asset;
    req.lod = Render::Creature::CreatureLOD::Full;
    req.entity_id = 7001U;
    req.instance_index = static_cast<std::uint16_t>(i);
    req.state = AnimationStateId::Walk;
    req.phase = share;
    req.full_body_blend.archetype = req.archetype;
    req.full_body_blend.state = AnimationStateId::Run;
    req.full_body_blend.phase = 1.0F - share;
    req.full_body_blend.weight = share;
    req.full_body_blend.mode = Render::Creature::PlaybackLayerMode::FullBodyBlend;
  }

  CreaturePipeline const pipeline;
  PaletteKeepingSubmitter direct;
  auto const stats = pipeline.submit_requests(requests, direct);
  ASSERT_EQ(stats.full_body_blend_requests, k_soldiers);

  Render::Creature::Pipeline::DeferredPoses poses;
  PaletteKeepingSubmitter deferred;
  deferred.submission.set_deferred_poses(&poses);
  pipeline.submit_requests(requests, deferred);
  ASSERT_GT(poses.batch_count(), 1U);
  {
    std::vector<std::thread> workers;
    for (std::size_t batch = 0; batch < poses.batch_count(); ++batch) {
      workers.emplace_back([&poses, batch] { poses.compose_batch(batch); });
    }
    for (auto& worker : workers) {
      worker.join();
    }
  }
  poses.begin_frame(0.0F);
  EXPECT_EQ(poses.batch_count(), 0U);

  ASSERT_EQ(direct.commands.size(), deferred.commands.size());
  ASSERT_GE(direct.commands.size(), k_soldiers);
  for (std::size_t i = 0; i < direct.commands.size(); ++i) {
    auto const& expected = direct.commands[i];
    auto const& actual = deferred.commands[i];
    ASSERT_NE(expected.bone_palette, nullptr);
    ASSERT_NE(actual.packed_pose, nullptr);
    ASSERT_EQ(expected.bone_count, actual.bone_count);
    Render::GL::PackedPose packed;
    packed.pack({expected.bone_palette, expected.bone_count});
    ASSERT_TRUE(std::equal(packed.texels.begin(),
                           packed.texels.begin() +
                               static_cast<std::ptrdiff_t>(expected.bone_count *
                                                           Render::GL::k_bone_texels),
                           actual.packed_pose->texels.begin()))
        << "soldier " << i;
  }

  // Up close everybody gets a new pose. From afar about half of them keep theirs.
  deferred.commands.clear();
  float now = 0.0F;
  for (const bool from_afar : {false, true}) {
    now += 1.0F;
    poses.begin_frame(now);
    deferred.submission.set_detail(
        Render::GL::DetailView::everywhere(from_afar ? 1.0F : 0.0F));
    pipeline.submit_requests(requests, deferred);
    const auto before = std::exchange(deferred.commands, {});
    now += 0.01F;
    poses.begin_frame(now);
    pipeline.submit_requests(requests, deferred);
    ASSERT_EQ(deferred.commands.size(), before.size());
    std::size_t kept = 0;
    for (std::size_t i = 0; i < before.size(); ++i) {
      const bool same = deferred.commands[i].packed_pose == before[i].packed_pose;
      EXPECT_EQ(deferred.commands[i].packed_pose_id == before[i].packed_pose_id, same);
      kept += same ? 1U : 0U;
    }
    EXPECT_GE(kept, from_afar ? k_soldiers / 4U : 0U);
    EXPECT_LE(kept, from_afar ? k_soldiers * 3U / 4U : 0U);
    deferred.commands.clear();
  }
}

TEST(ArchetypeRegistry, RegisterArchetypeAssignsStableId) {
  auto& reg = ArchetypeRegistry::instance();
  const auto baseline_size = reg.size();

  ArchetypeDescriptor desc{};
  desc.debug_name = "test_archer";
  desc.species = CreatureKind::Humanoid;
  desc.bpat_clip[static_cast<std::size_t>(AnimationStateId::Idle)] = 0U;
  desc.bpat_clip[static_cast<std::size_t>(AnimationStateId::AttackRanged)] = 3U;
  desc.role_count = 6;

  const auto new_id = reg.register_archetype(desc);
  ASSERT_NE(new_id, Render::Creature::k_invalid_archetype);
  EXPECT_EQ(reg.size(), baseline_size + 1U);

  const auto* fetched = reg.get(new_id);
  ASSERT_NE(fetched, nullptr);
  EXPECT_EQ(fetched->id, new_id);
  EXPECT_EQ(fetched->species, CreatureKind::Humanoid);
  EXPECT_EQ(reg.bpat_clip(new_id, AnimationStateId::AttackRanged), 3U);
}

} // namespace

// With his feet over his head in a roll, or a hand on a ledge, the feet say nothing
// about where the ground is.
TEST(SubmitRequests, ARollOrAClimbKeepsTheBodyWhereItWasPut) {
  auto const root = TestAssets::find_creature_assets_dir("humanoid_sword.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found";
  }
  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(
      reg.load_species(k_species_humanoid_sword, root + "/humanoid_sword.bpat"));

  constexpr float k_put_at = 2.0F;
  CreaturePipeline const pipeline;
  for (auto const move : {Animation::TraversalMove::Leap,
                          Animation::TraversalMove::Tumble,
                          Animation::TraversalMove::Climb,
                          Animation::TraversalMove::Mantle}) {
    for (float const phase : {0.0F, 0.2F, 0.4F, 0.6F, 0.8F}) {
      CreatureRenderRequest req{};
      req.archetype = ArchetypeRegistry::k_humanoid_base;
      req.state = AnimationStateId::Idle;
      req.clip_id = Animation::humanoid_traversal_clip(move);
      req.phase = phase;
      req.world.translate(0.0F, k_put_at, 0.0F);
      req.lod = Render::Creature::CreatureLOD::Full;
      req.creature_asset_id = Render::Creature::Pipeline::k_humanoid_sword_asset;
      CountingSubmitter sink;
      std::array<CreatureRenderRequest, 1> reqs{req};
      pipeline.submit_requests(reqs, sink);
      ASSERT_EQ(sink.rigged_world_y.size(), 1U);
      EXPECT_NEAR(sink.rigged_world_y.front(), k_put_at, 1.0e-4F)
          << "move " << static_cast<int>(move) << " phase " << phase;
    }
  }
}

TEST(SubmitRequests, AuthoredSwordStepsLeaveTheGroundInsteadOfSkating) {
  auto const root = TestAssets::find_creature_assets_dir("humanoid_sword.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found";
  }
  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(
      reg.load_species(k_species_humanoid_sword, root + "/humanoid_sword.bpat"));

  auto const bind = Render::Humanoid::humanoid_bind_palette();
  auto const foot_l = static_cast<std::size_t>(Render::Humanoid::HumanoidBone::FootL);
  auto const foot_r = static_cast<std::size_t>(Render::Humanoid::HumanoidBone::FootR);
  ASSERT_GT(bind.size(), foot_r);
  QVector3D const bind_l = bind[foot_l].column(3).toVector3D();
  QVector3D const bind_r = bind[foot_r].column(3).toVector3D();

  CreaturePipeline const pipeline;
  for (auto const state : {AnimationStateId::RpgSwordSlashLeft,
                           AnimationStateId::RpgSwordSlashRight,
                           AnimationStateId::RpgSwordOverhead,
                           AnimationStateId::RpgSwordThrust,
                           AnimationStateId::RpgSwordFinisher}) {
    constexpr int k_samples = 48;
    std::vector<QVector3D> left;
    std::vector<QVector3D> right;
    for (int sample = 0; sample <= k_samples; ++sample) {
      CreatureRenderRequest req{};
      req.archetype = ArchetypeRegistry::k_humanoid_base;
      req.state = state;
      req.phase = static_cast<float>(sample) / static_cast<float>(k_samples);
      req.lod = Render::Creature::CreatureLOD::Full;
      req.creature_asset_id = Render::Creature::Pipeline::k_humanoid_sword_asset;
      CountingSubmitter sink;
      std::array<CreatureRenderRequest, 1> reqs{req};
      pipeline.submit_requests(reqs, sink);
      ASSERT_GT(sink.last_bone_palette.size(), foot_r)
          << "state " << static_cast<int>(state);
      left.push_back(sink.last_bone_palette[foot_l].map(bind_l));
      right.push_back(sink.last_bone_palette[foot_r].map(bind_r));
    }

    auto lowest = [](const std::vector<QVector3D>& track) {
      float low = track.front().y();
      for (auto const& p : track) {
        low = std::min(low, p.y());
      }
      return low;
    };
    float const ground = std::min(lowest(left), lowest(right));

    constexpr float k_planted_height = 0.05F;

    struct Skate {
      float step{0.0F};
      float phase{0.0F};
      float height{0.0F};
    };
    auto worst_skate = [&](const std::vector<QVector3D>& track) {
      Skate worst;
      for (std::size_t i = 1; i < track.size(); ++i) {
        float const step = std::hypot(track[i].x() - track[i - 1].x(),
                                      track[i].z() - track[i - 1].z());
        float const height = std::min(track[i].y(), track[i - 1].y()) - ground;
        if (height <= k_planted_height && step > worst.step) {
          worst = {.step = step,
                   .phase = static_cast<float>(i) / static_cast<float>(k_samples),
                   .height = height};
        }
      }
      return worst;
    };

    Skate const skate_l = worst_skate(left);
    Skate const skate_r = worst_skate(right);
    Skate const skate = skate_l.step >= skate_r.step ? skate_l : skate_r;

    EXPECT_LT(skate.step, 0.040F)
        << "state " << static_cast<int>(state) << ": a foot the clip keeps on the "
        << "ground travels " << skate.step << " m in one sampled step at phase "
        << skate.phase << " (height " << skate.height << " m)";

    auto peak_lift = [&](const std::vector<QVector3D>& track) {
      float peak = 0.0F;
      for (auto const& p : track) {
        peak = std::max(peak, p.y() - ground);
      }
      return peak;
    };
    EXPECT_GT(std::max(peak_lift(left), peak_lift(right)), 0.030F)
        << "state " << static_cast<int>(state)
        << ": neither foot ever leaves the ground, so the step is a slide";
  }
}
