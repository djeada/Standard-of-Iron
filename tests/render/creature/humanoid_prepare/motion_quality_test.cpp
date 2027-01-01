#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <numbers>
#include <span>
#include <utility>
#include <vector>

#include "animation/clip_manifest.h"
#include "animation/combat_contact.h"
#include "animation/rig/humanoid_proportions.h"
#include "animation/transition_manifest.h"
#include "game/core/component.h"
#include "game/core/entity.h"
#include "game/session/session_context.h"
#include "game/units/spawn_type.h"
#include "render/creature/archetype_registry.h"
#include "render/creature/combat_visual_state.h"
#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/humanoid_types.h"
#include "render/creature/humanoid/runtime/combat_root_smoothing.h"
#include "render/creature/humanoid/runtime/humanoid_renderer.h"
#include "render/creature/humanoid/runtime/prepare.h"
#include "render/creature/humanoid/schema/skeleton_schema.h"
#include "render/creature/humanoid_clip_ids.h"
#include "render/creature/pipeline/creature_pipeline.h"
#include "render/creature/pipeline/humanoid_animation_selection.h"
#include "render/creature/pipeline/unit_visual_spec.h"
#include "render/creature/render_request.h"
#include "render/frame/draw_context.h"
#include "render/frame/world_view.h"
#include "tests/render/creature/humanoid_prepare/prepare_test_support.h"

namespace {

using HumanoidTest::CountingSubmitter;
using HumanoidTest::MotionProbeSubmitter;
using HumanoidTest::ScopedFlatTerrain;
using HumanoidTest::test_runtime;

auto request_bone_palette_copy(const Render::Creature::CreatureRenderRequest& request)
    -> std::vector<QMatrix4x4> {
  using Render::Creature::Pipeline::CreaturePipeline;

  CountingSubmitter sink;
  CreaturePipeline const pipeline;
  std::array<Render::Creature::CreatureRenderRequest, 1> requests{request};
  pipeline.submit_requests(requests, sink);

  EXPECT_GT(sink.rigged_calls, 0);
  return sink.last_bone_palette_copy;
}

auto submit_request_stats(const Render::Creature::CreatureRenderRequest& request)
    -> Render::Creature::Pipeline::SubmitStats {
  using Render::Creature::Pipeline::CreaturePipeline;

  CountingSubmitter sink;
  CreaturePipeline const pipeline;
  std::array<Render::Creature::CreatureRenderRequest, 1> requests{request};
  return pipeline.submit_requests(requests, sink);
}

auto max_matrix_delta(const QMatrix4x4& a, const QMatrix4x4& b) -> float {
  float delta = 0.0F;
  const float* av = a.constData();
  const float* bv = b.constData();
  for (int i = 0; i < 16; ++i) {
    delta = std::max(delta, std::abs(av[i] - bv[i]));
  }
  return delta;
}

TEST(HumanoidMotionQuality, ASteppingStrikeKeepsTheGaitsFootHeightAndLegLengths) {
  using namespace Render::Creature;
  using Bone = Render::Humanoid::HumanoidBone;
  using HP = Render::GL::HumanProportions;
  using State = AnimationStateId;
  Pipeline::CreaturePipeline const pipeline;
  CreatureRenderRequest strike{};
  strike.archetype = ArchetypeRegistry::k_humanoid_base;
  strike.lod = CreatureLOD::Full;
  auto gait = strike;
  auto& steps = strike.upper_body_overlay;
  steps.archetype = gait.archetype;
  steps.mode = PlaybackLayerMode::LegsOverlay;
  steps.weight = 1.0F;
  for (auto action :
       {State::RpgSwordThrust, State::RpgSwordSlashLeft, State::RpgSwordOverhead}) {
    strike.state = action;
    for (auto movement : {State::Walk, State::WalkStrafeLeft, State::Run}) {
      gait.state = steps.state = movement;
      for (int i = 0; i < 48; ++i) {
        SCOPED_TRACE(::testing::Message()
                     << "strike=" << static_cast<int>(action)
                     << " gait=" << static_cast<int>(movement) << " frame=" << i);
        strike.phase = static_cast<float>(i) / 47.0F;
        gait.phase = steps.phase = static_cast<float>((i * 3) % 64) / 64.0F;
        MotionProbeSubmitter walking;
        MotionProbeSubmitter hitting;
        pipeline.submit_requests(std::span(&gait, 1), walking);
        pipeline.submit_requests(std::span(&strike, 1), hitting);
        ASSERT_EQ(walking.bones.size(), Render::Humanoid::k_bone_count);
        ASSERT_EQ(hitting.bones.size(), Render::Humanoid::k_bone_count);
        auto pos = [&](Bone bone) {
          return hitting.bones[static_cast<std::size_t>(bone)].column(3).toVector3D();
        };
        auto check = [&](Bone hip, Bone knee, Bone foot) {
          auto const ground = walking.bones[static_cast<std::size_t>(foot)].column(3);
          EXPECT_NEAR(pos(foot).y(), ground.y(), 0.025F);
          EXPECT_NEAR((pos(hip) - pos(knee)).length(), HP::UPPER_LEG_LEN, 0.002F);
          EXPECT_NEAR((pos(knee) - pos(foot)).length(), HP::LOWER_LEG_LEN, 0.002F);
        };
        check(Bone::HipL, Bone::KneeL, Bone::FootL);
        check(Bone::HipR, Bone::KneeR, Bone::FootR);

        if (i == 45) {
          // The same instant, on the other side of the change from an
          // action with stepping legs to a gait with a recovering torso.
          auto recovery = gait;
          auto& link = recovery.transition;
          link.archetype = gait.archetype;
          link.upper_body_weight = link.lower_body_weight = link.stride_weight = 1.0F;
          link.sources[0] = {.state = action,
                             .clip_id = ArchetypeRegistry::instance().resolve_bpat_clip(
                                 strike.archetype, action),
                             .phase = strike.phase,
                             .upper_body_share = 1.0F,
                             .lower_body_share = 1.0F};
          MotionProbeSubmitter recovering;
          pipeline.submit_requests(std::span(&recovery, 1), recovering);
          ASSERT_EQ(recovering.bones.size(), hitting.bones.size());
          for (auto bone : {Bone::HandL, Bone::HandR, Bone::FootL, Bone::FootR}) {
            auto const joint =
                recovering.bones[static_cast<std::size_t>(bone)].column(3);
            EXPECT_LT((joint.toVector3D() - pos(bone)).length(), 0.001F);
          }
        }
      }
    }
  }
}

TEST(HumanoidMotionQuality, TurningIntoASidestepDuringASlashKeepsBothFeetContinuous) {
  using namespace Render::Creature;
  using Bone = Render::Humanoid::HumanoidBone;
  using State = AnimationStateId;
  Pipeline::CreaturePipeline const pipeline;
  CreatureRenderRequest strike{};
  strike.archetype = ArchetypeRegistry::k_humanoid_base;
  strike.lod = CreatureLOD::Full;
  strike.state = State::RpgSwordSlashLeft;
  strike.phase = 0.42F;
  auto& steps = strike.upper_body_overlay;
  steps.archetype = strike.archetype;
  steps.mode = PlaybackLayerMode::LegsOverlay;
  steps.weight = 1.0F;
  auto clip = [&](State state) {
    return ArchetypeRegistry::instance().resolve_bpat_clip(strike.archetype, state);
  };
  for (auto side : {State::RunStrafeLeft, State::RunStrafeRight}) {
    for (int frame = 0; frame < 32; ++frame) {
      steps.phase = static_cast<float>(frame) / 32.0F;
      MotionProbeSubmitter previous;
      for (int i = 0; i <= 20; ++i) {
        SCOPED_TRACE(::testing::Message() << "frame=" << frame << " turn=" << i);
        float const mix = static_cast<float>(i) / 20.0F;
        steps.state = mix > 0.5F ? side : State::Run;
        auto const other = mix > 0.5F ? State::Run : side;
        steps.clip_id = clip(steps.state);
        steps.stride_blend = {.direction = {other, clip(other)},
                              .direction_weight = std::min(mix, 1.0F - mix)};
        MotionProbeSubmitter current;
        pipeline.submit_requests(std::span(&strike, 1), current);
        ASSERT_EQ(current.bones.size(), Render::Humanoid::k_bone_count);
        if (!previous.bones.empty()) {
          auto travel = [&](Bone bone) {
            auto const b = static_cast<std::size_t>(bone);
            return (current.bones[b].column(3) - previous.bones[b].column(3)).length();
          };
          EXPECT_LT(travel(Bone::FootL), 0.06F);
          EXPECT_LT(travel(Bone::FootR), 0.06F);
          EXPECT_LT(travel(Bone::HandR), 0.0001F);
          EXPECT_LT(travel(Bone::HandL), 0.0001F);
        }
        previous.bones = std::move(current.bones);
      }
    }
  }
}

struct MotionMeasurements {
  float max_speed{0.0F};
  float max_angular_speed{0.0F};
  int rapid_reversals{0};
  float excursion{0.0F};
};

auto measure_motion(const std::vector<QMatrix4x4>& track,
                    float dt) -> MotionMeasurements {

  constexpr float k_turn_floor = 0.01F;
  // A breath moves him by less than this from one picture to the next.
  constexpr float k_step_floor = 0.003F;
  MotionMeasurements result;
  std::vector<int> reversals;
  for (std::size_t i = 1; i < track.size(); ++i) {
    auto const position = track[i].column(3).toVector3D();
    auto const step = position - track[i - 1].column(3).toVector3D();
    result.excursion = std::max(
        result.excursion, (position - track.front().column(3).toVector3D()).length());
    result.max_speed = std::max(result.max_speed, step.length() / dt);
    for (int axis = 0; axis < 3; ++axis) {
      float const dot =
          QVector3D::dotProduct(track[i].column(axis).toVector3D().normalized(),
                                track[i - 1].column(axis).toVector3D().normalized());
      float const degrees =
          std::acos(std::clamp(dot, -1.0F, 1.0F)) * 180.0F / std::numbers::pi_v<float>;
      result.max_angular_speed = std::max(result.max_angular_speed, degrees / dt);
    }
    if (i < 2) {
      continue;
    }
    auto const previous_step =
        track[i - 1].column(3).toVector3D() - track[i - 2].column(3).toVector3D();

    bool reverses =
        step.length() > k_step_floor && previous_step.length() > k_step_floor &&
        QVector3D::dotProduct(step.normalized(), previous_step.normalized()) < -0.5F;
    for (int axis = 0; axis < 3; ++axis) {
      auto const direction = track[i].column(axis).toVector3D().normalized();
      auto const previous = track[i - 1].column(axis).toVector3D().normalized();
      auto const before = track[i - 2].column(axis).toVector3D().normalized();
      auto const turn = direction - previous;
      auto const previous_turn = previous - before;
      reverses =
          reverses ||
          (turn.length() > k_turn_floor && previous_turn.length() > k_turn_floor &&
           QVector3D::dotProduct(turn.normalized(), previous_turn.normalized()) <
               -0.5F);
    }
    if (reverses) {
      reversals.push_back(static_cast<int>(i));
    }
    std::erase_if(reversals, [&](int frame) {
      return static_cast<float>(static_cast<int>(i) - frame) * dt > 0.2F;
    });
    result.rapid_reversals =
        std::max(result.rapid_reversals, static_cast<int>(reversals.size()));
  }
  return result;
}

TEST(HumanoidMotionQuality, DetectorDistinguishesSmoothMotionFromShakeAndSnap) {
  std::vector<QMatrix4x4> smooth, shaking, spinning, rocking;
  for (int frame = 0; frame <= 60; ++frame) {
    float const t = static_cast<float>(frame) / 60.0F;
    QMatrix4x4 pose;
    pose.translate(0.1F * std::sin(t * 2.0F * std::numbers::pi_v<float>), 0, 0);
    smooth.push_back(pose);
    pose.setToIdentity();
    pose.translate(frame % 2 == 0 ? 0.02F : -0.02F, 0, 0);
    shaking.push_back(pose);
    pose.setToIdentity();
    pose.rotate(static_cast<float>(frame) * 30.0F, 0, 1, 0);
    spinning.push_back(pose);
    pose.setToIdentity();
    pose.rotate(frame % 2 == 0 ? 1.0F : -1.0F, 0, 1, 0);
    rocking.push_back(pose);
  }
  EXPECT_LT(measure_motion(smooth, 1.0F / 60.0F).rapid_reversals, 3);
  EXPECT_GE(measure_motion(shaking, 1.0F / 60.0F).rapid_reversals, 3);
  EXPECT_GE(measure_motion(rocking, 1.0F / 60.0F).rapid_reversals, 3);
  EXPECT_GT(measure_motion(spinning, 1.0F / 60.0F).max_angular_speed, 360.0F);
  smooth[30].translate(0.3F, 0, 0);
  EXPECT_GT(measure_motion(smooth, 1.0F / 60.0F).max_speed, 4.0F);
}

TEST(HumanoidMotionQuality, WholeBodyTurnKeepsItsDirectionAcrossTheCrossfade) {
  ScopedFlatTerrain const terrain(0.0F);
  Engine::Core::StandaloneEntity scratch(7347U);
  auto& entity = scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1, 12);
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  unit->render_individuals_per_unit_override = 1;
  entity.add_component<Engine::Core::TransformComponent>();
  Render::GL::DrawContext ctx{};
  ctx.entity = &entity;
  ctx.allow_template_cache = false;
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  Render::GL::HumanoidRendererBase const owner;
  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(owner, ctx, {}, test_runtime(0U), prep);
  ASSERT_FALSE(prep.bodies.requests().empty());
  auto request = prep.bodies.requests().front();
  request.state = Render::Creature::AnimationStateId::AttackSword;
  request.clip_id = Animation::k_humanoid_rpg_sword_spin_clip;
  request.transition.archetype = request.archetype;
  request.transition.sources[0] = {
      .state = Render::Creature::AnimationStateId::RpgSwordSlashRight,
      .clip_id = Animation::k_humanoid_rpg_sword_slash_right_clip,
      .phase = 0.83F,
      .upper_body_share = 1.0F,
      .lower_body_share = 1.0F,
  };
  Render::Creature::Pipeline::CreaturePipeline const pipeline;
  QVector3D previous;
  float turned = 0.0F;
  for (int frame = 0; frame <= 11; ++frame) {
    float const t = static_cast<float>(frame) / 30.0F;
    request.phase = 0.156F + t / 0.92F;
    float const weight = Animation::humanoid_transition_link_weight(t, 0.26F);
    request.transition.upper_body_weight = weight;
    request.transition.lower_body_weight = weight;
    MotionProbeSubmitter sink;
    pipeline.submit_requests(std::span(&request, 1), sink);
    ASSERT_EQ(sink.bones.size(), Render::Humanoid::k_bone_count);
    constexpr auto pelvis =
        static_cast<std::size_t>(Render::Humanoid::HumanoidBone::Pelvis);
    auto axis = sink.bones[pelvis].column(0).toVector3D();
    axis.setY(0.0F);
    axis.normalize();
    if (frame > 0) {
      float const delta =
          qRadiansToDegrees(std::atan2(QVector3D::crossProduct(previous, axis).y(),
                                       QVector3D::dotProduct(previous, axis)));
      EXPECT_GE(delta, -3.0F) << frame;
      EXPECT_LT(delta, 80.0F) << frame;
      turned += delta;
    }
    previous = axis;
  }
  EXPECT_NEAR(turned, 360.0F, 12.0F);
}

TEST(HumanoidMotionQuality, ABlowShowsInTheTrunkAtOnceAndLeavesTheFootHeStandsOn) {
  using Bone = Render::Humanoid::HumanoidBone;
  ScopedFlatTerrain const terrain(0.0F);
  Engine::Core::StandaloneEntity scratch(881U);
  auto& entity = scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1, 12);
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  unit->render_individuals_per_unit_override = 1;
  entity.add_component<Engine::Core::TransformComponent>();
  Render::GL::DrawContext ctx{};
  ctx.entity = &entity;
  ctx.allow_template_cache = false;
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  Render::GL::HumanoidRendererBase const owner;
  Render::Creature::Pipeline::CreaturePipeline const pipeline;

  constexpr int k_struck_at = 30;
  std::vector<std::vector<QMatrix4x4>> frames;
  for (int frame = 0; frame <= k_struck_at + 40; ++frame) {
    Render::GL::AnimationInputs anim{};
    anim.time = static_cast<float>(frame) / 60.0F;
    anim.simulation_owns_root_motion = true;
    anim.is_in_melee_lock = true;
    float const since = static_cast<float>(frame - k_struck_at) / 60.0F;
    anim.is_hit_reacting = since >= 0.0F && since < 0.3F;
    anim.hit_reaction_progress = std::clamp(since / 0.3F, 0.0F, 1.0F);
    anim.hit_reaction_intensity = 1.0F;
    anim.hit_recoil_z = -0.2F;
    Render::Humanoid::HumanoidPreparation prep;
    Render::Humanoid::prepare_humanoid_instances(
        owner, ctx, anim, test_runtime(static_cast<std::uint32_t>(frame)), prep);
    ASSERT_FALSE(prep.bodies.requests().empty());
    MotionProbeSubmitter sink;
    pipeline.submit_requests(prep.bodies.requests().first(1), sink);
    ASSERT_EQ(sink.bones.size(), Render::Humanoid::k_bone_count);
    frames.push_back(sink.bones);
  }
  auto const moved = [&](int after, Bone bone) {
    auto const place = [&](int frame) {
      return frames[static_cast<std::size_t>(frame)][static_cast<std::size_t>(bone)]
          .column(3)
          .toVector3D();
    };
    return place(k_struck_at + after) - place(k_struck_at - 1);
  };

  EXPECT_LT(moved(3, Bone::Head).z(), -0.10F)
      << "a blow to a man facing it has to throw his head back at once";
  EXPECT_LT(moved(3, Bone::Head).z(), 1.5F * moved(3, Bone::Chest).z());
  // He catches himself with the right one.
  for (int after = 0; after <= 3; ++after) {
    EXPECT_LT(moved(after, Bone::FootL).length(), 0.02F) << after << " frames in";
  }
  EXPECT_LT(moved(40, Bone::Head).length(), 0.04F)
      << "and he comes back to where he stood, but for a breath";
}

TEST(HumanoidMotionQuality, MeleeHitsRecoveryAndRetargetingStayVisuallyContinuous) {
  using Bone = Render::Humanoid::HumanoidBone;
  auto const bind = Render::Humanoid::humanoid_bind_palette();
  constexpr auto chest = static_cast<std::size_t>(Bone::Chest);
  auto const bind_local = bind[chest].inverted();
  constexpr std::array observed{Bone::FootL,
                                Bone::FootR,
                                Bone::Pelvis,
                                Bone::Chest,
                                Bone::Head,
                                Bone::HandL,
                                Bone::HandR};
  ScopedFlatTerrain const terrain(0.0F);
  for (int fps : {30, 60, 120}) {
    for (auto family : {Engine::Core::CombatAttackFamily::Sword,
                        Engine::Core::CombatAttackFamily::Spear}) {
      for (unsigned seed : {17U, 91U}) {
        SCOPED_TRACE(::testing::Message()
                     << "fps=" << fps << " family=" << static_cast<int>(family)
                     << " seed=" << seed);
        Engine::Core::StandaloneEntity scratch(seed);
        auto& entity = scratch.entity();
        auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1, 12);
        unit->spawn_type = family == Engine::Core::CombatAttackFamily::Sword
                               ? Game::Units::SpawnType::Swordsman
                               : Game::Units::SpawnType::Spearman;
        unit->render_individuals_per_unit_override = 2;
        auto* transform = entity.add_component<Engine::Core::TransformComponent>();
        transform->scale = {1.0F, 1.0F, 1.0F};
        Render::GL::DrawContext ctx{};
        ctx.entity = &entity;
        ctx.allow_template_cache = false;
        ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
        Render::GL::HumanoidRendererBase const owner;
        Render::Creature::Pipeline::CreaturePipeline const pipeline;
        std::array<std::vector<QMatrix4x4>, observed.size()> tracks;
        float const dt = 1.0F / static_cast<float>(fps);
        for (int frame = 0; frame <= 5 * fps; ++frame) {
          float const t = static_cast<float>(frame) * dt;
          Render::GL::AnimationInputs anim{};
          anim.time = t;
          anim.is_in_melee_lock = true;
          anim.is_melee = true;
          anim.attack_family = family;
          // A blow traced from its clip has the whole body and is thrown to the
          // end, so with seed 91 the attacking stops where a swing does.
          anim.is_attacking = t >= 0.5F && t < (seed == 91U ? 2.5F : 3.0F);
          if (seed == 91U) {
            anim.has_authored_action_clip = true;
            anim.has_authored_action_phase = anim.is_attacking;
            anim.authored_action_clip =
                family == Engine::Core::CombatAttackFamily::Sword
                    ? Animation::k_humanoid_attack_sword_a_clip
                    : Animation::k_humanoid_attack_spear_a_clip;
            anim.authored_action_phase = std::fmod(std::max(0.0F, t - 0.5F), 1.0F);
          }

          float const hit_start = t < 2.0F ? 1.2F : 2.2F;
          float const hit_duration = t < 2.0F ? 0.3F : 0.6F;
          anim.is_hit_reacting = t >= hit_start && t < hit_start + hit_duration;
          anim.hit_reaction_kind = t < 2.0F ? Engine::Core::HitReactionKind::Flinch
                                            : Engine::Core::HitReactionKind::Stagger;
          anim.hit_reaction_progress =
              std::clamp((t - hit_start) / hit_duration, 0.0F, 1.0F);
          anim.hit_reaction_intensity =
              anim.is_hit_reacting ? 1.0F - anim.hit_reaction_progress : 0.0F;
          anim.hit_recoil_z = -0.1F * anim.hit_reaction_intensity;
          transform->rotation.y = t < 3.5F ? 0.0F : 90.0F;
          Render::Humanoid::HumanoidPreparation prep;
          Render::Humanoid::prepare_humanoid_instances(
              owner, ctx, anim, test_runtime(static_cast<std::uint32_t>(frame)), prep);
          ASSERT_FALSE(prep.bodies.requests().empty());
          MotionProbeSubmitter sink;
          pipeline.submit_requests(prep.bodies.requests().first(1), sink);
          ASSERT_EQ(sink.bones.size(), Render::Humanoid::k_bone_count)
              << "motion checks require the actual rendered skeleton";
          // Check the final blend as well as the individual baked poses. The
          // attack and the stride can be drawn from different clips.
          auto const local = sink.bones[chest].inverted();
          for (auto const bone : {Bone::ShoulderL, Bone::ShoulderR}) {
            auto const joint = static_cast<std::size_t>(bone);
            auto const anchor = bind_local.map(bind[joint].column(3).toVector3D());
            auto const drawn = local.map(sink.bones[joint].column(3).toVector3D());
            EXPECT_LT((drawn - anchor).length(),
                      0.5F * Render::GL::HumanProportions::UPPER_ARM_R)
                << "frame=" << frame << " bone=" << Render::Humanoid::bone_name(bone);
          }
          for (std::size_t b = 0; b < observed.size(); ++b) {
            auto const& bone = sink.bones[static_cast<std::size_t>(observed[b])];
            for (int element = 0; element < 16; ++element) {
              ASSERT_TRUE(std::isfinite(bone.constData()[element]))
                  << "frame=" << frame << " bone=" << static_cast<int>(observed[b]);
            }
            tracks[b].push_back(bone);
          }
        }
        for (std::size_t b = 0; b < observed.size(); ++b) {
          SCOPED_TRACE(Render::Humanoid::bone_name(observed[b]));
          auto const motion = measure_motion(tracks[b], dt);
          bool const hand = observed[b] == Bone::HandL || observed[b] == Bone::HandR;

          EXPECT_LT(motion.max_speed, hand ? 15.0F : 4.5F);
          // Such a blow turns the chest as fast as its clip does, about 420
          // degrees a second in a one-second sword cut.
          bool const chest_in_a_traced_blow = seed == 91U && observed[b] == Bone::Chest;
          EXPECT_LT(motion.max_angular_speed,
                    hand                     ? 1440.0F
                    : chest_in_a_traced_blow ? 480.0F
                                             : 360.0F);
          EXPECT_LT(motion.rapid_reversals, 3);

          std::vector<QMatrix4x4> const combat_track(tracks[b].begin(),
                                                     tracks[b].begin() + 3 * fps);
          if (hand) {
            EXPECT_GT(measure_motion(combat_track, dt).excursion, 0.05F)
                << "a frozen attack must not pass";
          }
        }
      }
    }
  }
}

TEST(HumanoidPrepare, CombatAttackEmphasisScalesUpperBodyOverlayWeight) {
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::CombatVisualTransactionPhase;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/emphasis_overlay_selection";
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.movement_state = Render::Creature::MovementAnimationState::Walk;
  anim.inputs.is_attacking = true;
  anim.inputs.is_melee = true;
  anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Sword;
  anim.inputs.combat_visual.authoritative = true;
  anim.inputs.combat_visual.active = true;
  anim.inputs.combat_visual.prioritize_action_over_locomotion = true;
  anim.inputs.combat_visual.is_melee = true;
  anim.inputs.combat_visual.phase = CombatVisualTransactionPhase::Anticipation;
  anim.inputs.combat_visual.phase_progress = 0.5F;
  anim.inputs.combat_visual.attack_family = Animation::CombatAttackFamily::Sword;

  anim.inputs.combat_visual.attack_emphasis = 0.75F;
  auto const restrained = resolve_humanoid_animation_selection(spec, anim, 29U);

  anim.inputs.combat_visual.attack_emphasis = 1.18F;
  auto const forceful = resolve_humanoid_animation_selection(spec, anim, 29U);

  ASSERT_TRUE(restrained.upper_body_overlay.active());
  ASSERT_TRUE(forceful.upper_body_overlay.active());
  EXPECT_GT(forceful.upper_body_overlay.weight,
            restrained.upper_body_overlay.weight + 0.15F);
}

TEST(HumanoidPrepare, ExitBlendSelectionCarriesFullBodyOutgoingClip) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::CombatVisualTransactionPhase;
  using Render::Creature::PlaybackLayerMode;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/exit_blend_selection";
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.is_attacking = true;
  anim.inputs.is_melee = true;
  anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Sword;
  anim.inputs.combat_visual.authoritative = true;
  anim.inputs.combat_visual.active = true;
  anim.inputs.combat_visual.is_melee = true;
  anim.inputs.combat_visual.phase = CombatVisualTransactionPhase::ExitBlend;
  anim.inputs.combat_visual.exit_blend_progress = 0.2F;
  anim.inputs.combat_visual.attack_family = Animation::CombatAttackFamily::Sword;

  auto const selection = resolve_humanoid_animation_selection(spec, anim, 31U);

  EXPECT_EQ(selection.state, AnimationStateId::AttackSword);
  EXPECT_TRUE(selection.full_body_blend.active());
  EXPECT_EQ(selection.full_body_blend.mode, PlaybackLayerMode::FullBodyBlend);
  EXPECT_NE(selection.full_body_blend.state, selection.state);
  EXPECT_GT(selection.full_body_blend.weight, 0.2F);
}

TEST(HumanoidPrepare, CreaturePipelineUpperBodyOverlayKeepsLegsOnBaseClip) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::CreatureLOD;
  using Render::Creature::CreatureRenderRequest;
  using Render::Creature::PlaybackLayerMode;
  using Bone = Render::Humanoid::HumanoidBone;

  CreatureRenderRequest walk{};
  walk.archetype = ArchetypeRegistry::k_humanoid_base;
  walk.state = AnimationStateId::Walk;
  walk.phase = 0.23F;
  walk.lod = CreatureLOD::Full;

  auto const walk_palette = request_bone_palette_copy(walk);

  CreatureRenderRequest attack = walk;
  attack.state = AnimationStateId::AttackSword;
  attack.phase = 0.41F;
  auto const attack_palette = request_bone_palette_copy(attack);

  CreatureRenderRequest overlay = walk;
  overlay.upper_body_overlay.archetype = ArchetypeRegistry::k_humanoid_base;
  overlay.upper_body_overlay.state = AnimationStateId::AttackSword;
  overlay.upper_body_overlay.phase = 0.41F;
  overlay.upper_body_overlay.weight = 1.0F;
  overlay.upper_body_overlay.mode = PlaybackLayerMode::UpperBodyOverlay;
  auto const overlay_palette = request_bone_palette_copy(overlay);

  auto const foot_index = static_cast<std::size_t>(Bone::FootL);
  auto const hand_index = static_cast<std::size_t>(Bone::HandR);
  auto const forearm_index = static_cast<std::size_t>(Bone::ForearmR);
  auto const pelvis_index = static_cast<std::size_t>(Bone::Pelvis);
  auto const neck_index = static_cast<std::size_t>(Bone::Neck);
  CreatureRenderRequest stepping = attack;
  stepping.upper_body_overlay.archetype = walk.archetype;
  stepping.upper_body_overlay.state = walk.state;
  stepping.upper_body_overlay.phase = walk.phase;
  stepping.upper_body_overlay.weight = 1.0F;
  stepping.upper_body_overlay.mode = PlaybackLayerMode::LegsOverlay;
  auto const stepping_palette = request_bone_palette_copy(stepping);
  ASSERT_GT(stepping_palette.size(), foot_index);
  ASSERT_GT(attack_palette.size(), foot_index);
  for (auto bone : {Bone::Pelvis, Bone::Chest, Bone::HandL, Bone::HandR}) {
    auto const index = static_cast<std::size_t>(bone);
    EXPECT_LT(max_matrix_delta(stepping_palette[index], attack_palette[index]),
              1.0e-5F);
  }
  EXPECT_GT(max_matrix_delta(stepping_palette[foot_index], attack_palette[foot_index]),
            1.0e-3F);
  stepping.upper_body_overlay.phase = 0.73F;
  auto const later = request_bone_palette_copy(stepping);
  ASSERT_GT(later.size(), foot_index);
  EXPECT_GT(max_matrix_delta(stepping_palette[foot_index], later[foot_index]), 1.0e-3F);
  EXPECT_LT(max_matrix_delta(stepping_palette[hand_index], later[hand_index]), 1.0e-5F);

  ASSERT_GT(overlay_palette.size(), hand_index);
  ASSERT_GT(attack_palette.size(), hand_index);
  ASSERT_GT(walk_palette.size(), hand_index);

  EXPECT_LT(max_matrix_delta(overlay_palette[foot_index], walk_palette[foot_index]),
            1.0e-5F);
  EXPECT_GT(max_matrix_delta(overlay_palette[foot_index], attack_palette[foot_index]),
            1.0e-3F);
  EXPECT_GT(max_matrix_delta(overlay_palette[hand_index], walk_palette[hand_index]),
            1.0e-3F);

  overlay.upper_body_overlay.mode = PlaybackLayerMode::UpperBodyAndLegsOverlay;
  auto const planted_palette = request_bone_palette_copy(overlay);
  auto const lead_foot_index = static_cast<std::size_t>(Bone::FootR);
  ASSERT_GT(planted_palette.size(), lead_foot_index);
  ASSERT_GT(walk_palette.size(), lead_foot_index);
  EXPECT_LT(max_matrix_delta(planted_palette[pelvis_index], walk_palette[pelvis_index]),
            1.0e-5F);
  EXPECT_LT(max_matrix_delta(planted_palette[hand_index], overlay_palette[hand_index]),
            1.0e-5F);
  auto const& planted_foot = planted_palette[lead_foot_index];
  EXPECT_GT(max_matrix_delta(planted_foot, walk_palette[lead_foot_index]), 1.0e-3F);

  auto const bind = Render::Humanoid::humanoid_bind_palette();
  auto posed_global = [&](const auto& palette, std::size_t bone) {
    return palette[bone] * bind[bone];
  };
  QMatrix4x4 const overlay_hand_local =
      posed_global(overlay_palette, forearm_index).inverted() *
      posed_global(overlay_palette, hand_index);
  QMatrix4x4 const attack_hand_local =
      posed_global(attack_palette, forearm_index).inverted() *
      posed_global(attack_palette, hand_index);
  EXPECT_LT(max_matrix_delta(overlay_hand_local, attack_hand_local), 1.0e-4F);

  QVector3D const pelvis =
      posed_global(overlay_palette, pelvis_index).column(3).toVector3D();
  QVector3D const neck =
      posed_global(overlay_palette, neck_index).column(3).toVector3D();
  ASSERT_GT((neck - pelvis).lengthSquared(), 1.0e-6F);
  EXPECT_GT((neck - pelvis).normalized().y(), 0.72F);
}

TEST(HumanoidPrepare, CreaturePipelineSpearOverlayKeepsArmChainAnatomical) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::CreatureLOD;
  using Render::Creature::CreatureRenderRequest;
  using Render::Creature::PlaybackLayerMode;
  using Bone = Render::Humanoid::HumanoidBone;

  CreatureRenderRequest request{};
  request.archetype = ArchetypeRegistry::k_humanoid_base;
  request.state = AnimationStateId::Idle;
  request.phase = 0.30F;
  request.lod = CreatureLOD::Full;
  request.upper_body_overlay.archetype = ArchetypeRegistry::k_humanoid_base;
  request.upper_body_overlay.state = AnimationStateId::AttackSpear;
  request.upper_body_overlay.phase = 0.61F;
  request.upper_body_overlay.mode = PlaybackLayerMode::UpperBodyOverlay;

  auto const bind = Render::Humanoid::humanoid_bind_palette();
  auto const shoulder_l = static_cast<std::size_t>(Bone::ShoulderL);
  auto const hand_l = static_cast<std::size_t>(Bone::HandL);
  auto const shoulder_r = static_cast<std::size_t>(Bone::ShoulderR);
  auto const hand_r = static_cast<std::size_t>(Bone::HandR);
  auto max_arm_reach = [&](const auto& palette) {
    auto position = [&](std::size_t bone) {
      return (palette[bone] * bind[bone]).column(3).toVector3D();
    };
    return std::max((position(hand_l) - position(shoulder_l)).length(),
                    (position(hand_r) - position(shoulder_r)).length());
  };

  CreatureRenderRequest attack = request;
  attack.state = AnimationStateId::AttackSpear;
  attack.phase = 0.61F;
  attack.upper_body_overlay = {};
  auto const attack_palette = request_bone_palette_copy(attack);
  ASSERT_GT(attack_palette.size(), hand_r);
  EXPECT_LE(max_arm_reach(attack_palette), 0.60F);

  for (float const weight : {0.25F, 0.50F, 0.75F, 1.0F}) {
    request.upper_body_overlay.weight = weight;
    auto const palette = request_bone_palette_copy(request);
    ASSERT_GT(palette.size(), hand_r);
    EXPECT_LE(max_arm_reach(palette), 0.60F) << "overlay weight=" << weight;
  }
}

TEST(HumanoidPrepare, MountedSpearFrameInterpolationKeepsArmChainAnatomical) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::CreatureLOD;
  using Render::Creature::CreatureRenderRequest;
  using Bone = Render::Humanoid::HumanoidBone;

  CreatureRenderRequest request{};
  request.archetype = ArchetypeRegistry::k_rider_base;
  request.state = AnimationStateId::RidingCharge;
  request.lod = CreatureLOD::Full;

  auto const bind = Render::Humanoid::humanoid_bind_palette();
  auto const shoulder_l = static_cast<std::size_t>(Bone::ShoulderL);
  auto const hand_l = static_cast<std::size_t>(Bone::HandL);
  auto const shoulder_r = static_cast<std::size_t>(Bone::ShoulderR);
  auto const hand_r = static_cast<std::size_t>(Bone::HandR);
  auto max_arm_reach = [&](const auto& palette) {
    auto position = [&](std::size_t bone) {
      return (palette[bone] * bind[bone]).column(3).toVector3D();
    };
    return std::max((position(hand_l) - position(shoulder_l)).length(),
                    (position(hand_r) - position(shoulder_r)).length());
  };

  for (auto const clip : {Animation::k_humanoid_riding_spear_thrust_clip,
                          Animation::k_humanoid_riding_charge_clip}) {
    request.clip_id = clip;
    for (int frame = 0; frame <= 100; ++frame) {
      request.phase = static_cast<float>(frame) / 100.0F;
      auto const palette = request_bone_palette_copy(request);
      ASSERT_GT(palette.size(), hand_r);
      EXPECT_LE(max_arm_reach(palette), 0.60F)
          << "clip=" << clip << " phase=" << request.phase;
    }
  }

  request.clip_id = Animation::k_humanoid_riding_spear_thrust_clip;
  request.full_body_blend.archetype = ArchetypeRegistry::k_rider_base;
  request.full_body_blend.state = AnimationStateId::RidingCharge;
  request.full_body_blend.clip_id = Animation::k_humanoid_riding_charge_clip;
  request.full_body_blend.mode = Render::Creature::PlaybackLayerMode::FullBodyBlend;
  for (float const action_phase : {0.25F, 0.50F, 0.75F}) {
    request.phase = action_phase;
    for (float const base_phase : {0.0F, 0.25F, 0.50F, 0.75F}) {
      request.full_body_blend.phase = base_phase;
      for (float const weight : {0.25F, 0.50F, 0.75F}) {
        request.full_body_blend.weight = weight;
        auto const palette = request_bone_palette_copy(request);
        ASSERT_GT(palette.size(), hand_r);
        EXPECT_LE(max_arm_reach(palette), 0.60F)
            << "action_phase=" << action_phase << " base_phase=" << base_phase
            << " weight=" << weight;
      }
    }
  }
}

TEST(HumanoidPrepare, CreaturePipelineReportsBlendRequestStats) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::CreatureLOD;
  using Render::Creature::CreatureRenderRequest;
  using Render::Creature::PlaybackLayerMode;

  CreatureRenderRequest request{};
  request.archetype = ArchetypeRegistry::k_humanoid_base;
  request.state = AnimationStateId::AttackSword;
  request.phase = 0.35F;
  request.lod = CreatureLOD::Full;
  request.full_body_blend.archetype = ArchetypeRegistry::k_humanoid_base;
  request.full_body_blend.state = AnimationStateId::Walk;
  request.full_body_blend.phase = 0.2F;
  request.full_body_blend.weight = 0.4F;
  request.full_body_blend.mode = PlaybackLayerMode::FullBodyBlend;
  request.upper_body_overlay.archetype = ArchetypeRegistry::k_humanoid_base;
  request.upper_body_overlay.state = AnimationStateId::AttackSword;
  request.upper_body_overlay.phase = 0.35F;
  request.upper_body_overlay.weight = 0.75F;
  request.upper_body_overlay.mode = PlaybackLayerMode::UpperBodyOverlay;

  auto const stats = submit_request_stats(request);

  EXPECT_EQ(stats.entities_submitted, 1U);
  EXPECT_EQ(stats.full_body_blend_requests, 1U);
  EXPECT_EQ(stats.upper_body_overlay_requests, 1U);
}

TEST(HumanoidPrepare, AStruckManGivesOverHisHipsAndStandsWhereHeStood) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(421);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(transform, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  transform->position = {2.0F, 0.0F, 3.0F};
  ctx.entity = &entity;

  Render::GL::AnimationInputs anim{};
  anim.movement_state = Render::Creature::MovementAnimationState::Idle;
  // A commander led in person: the simulation alone moves his feet.
  anim.simulation_owns_root_motion = true;
  auto const drawn = [&] {
    Render::Humanoid::HumanoidPreparation prep;
    Render::Humanoid::prepare_humanoid_instances(
        owner, ctx, anim, test_runtime(1U), prep);
    return prep.bodies.requests().front();
  };
  auto const standing = drawn();
  EXPECT_TRUE(standing.trunk_give_degrees.isNull());

  anim.is_hit_reacting = true;
  anim.hit_reaction_intensity = 1.0F;
  anim.hit_reaction_progress =
      Animation::impact_peak(Engine::Core::HitReactionKind::Flinch);
  anim.hit_recoil_x = 0.2F;
  auto const struck = drawn();

  EXPECT_NEAR(struck.trunk_give_degrees.x(), 16.0F, 0.1F)
      << "he bends the way the blow went";
  EXPECT_NEAR(struck.trunk_give_degrees.y(), 0.0F, 0.1F);
  EXPECT_LT((struck.world.column(3) - standing.world.column(3)).length(), 1.0e-4F);
  EXPECT_LT((struck.world.column(1) - standing.world.column(1)).length(), 1.0e-4F)
      << "a flinch bends the man, it does not tip or squash him";
  EXPECT_FLOAT_EQ(struck.trunk_turn_degrees, 0.0F);

  anim.hit_twist = 1.0F;
  EXPECT_NEAR(drawn().trunk_turn_degrees, 17.0F, 0.1F)
      << "a cut across him brings his shoulders round with it";
  anim.hit_twist = 0.0F;

  // The simulation goes on calling him the hero of his last action after it is
  // over. That used to cost a rival every recoil from his first blow on.
  anim.has_authored_action_clip = true;
  anim.authored_action_clip = Animation::k_humanoid_rpg_sword_slash_left_clip;
  EXPECT_NEAR(drawn().trunk_give_degrees.x(), 16.0F, 0.1F);

  anim.is_attacking = true;
  anim.has_authored_action_phase = true;
  EXPECT_NEAR(drawn().trunk_give_degrees.x(), 8.0F, 0.1F)
      << "in mid-blow the blade is traced from the clip, so he gives less";

  anim.has_authored_action_clip = false;
  anim.is_attacking = false;
  anim.has_authored_action_phase = false;
  anim.defensive_layout_amount = 1.0F;
  EXPECT_TRUE(drawn().trunk_give_degrees.isNull())
      << "an arrow on the roof of a testudo does not shake the men under it";
}

TEST(CombatRootPose, ADroppedLungeIsWalkedOutOfInsteadOfPopping) {
  using namespace Render::Humanoid;
  constexpr float k_dt = 1.0F / 60.0F;
  CombatRootMemory body{
      .time = 1.0F,
      .wanted = {.offset = {0.27F, 0.0F}, .pitch_degrees = 8.0F, .in_a_swing = true}};
  auto before = body.shown();
  float longest = 0.0F;
  for (int frame = 1; frame <= 30; ++frame) {
    body = follow_combat_root(body, {}, 1.0F + static_cast<float>(frame) * k_dt);
    auto const now = body.shown();
    float const step = before.offset.x() - now.offset.x();
    EXPECT_GE(step, 0.0F) << "frame " << frame;
    EXPECT_LT(now.pitch_degrees, before.pitch_degrees + 1.0e-4F);
    longest = std::max(longest, step);
    before = now;
  }
  EXPECT_LT(longest, 0.035F) << "he pops";
  EXPECT_NEAR(before.offset.x(), 0.0F, 0.003F);
  EXPECT_NEAR(before.pitch_degrees, 0.0F, 0.1F);
}

// A strike runs on unseen while he flinches. When the flinch is over it is a third
// of the way through its windup.
TEST(CombatRootPose, AStrikeThatShowsAgainHalfwayDoesNotJerkHim) {
  using namespace Render::Humanoid;
  constexpr float k_dt = 1.0F / 30.0F;
  CombatRootMemory body{};
  body = follow_combat_root(
      body,
      {.offset = {0.0F, -0.04F}, .pitch_degrees = -3.0F, .in_a_swing = true},
      k_dt);
  EXPECT_LT(std::abs(body.shown().offset.y()), 0.01F);
  EXPECT_LT(std::abs(body.shown().pitch_degrees), 1.0F);
}

TEST(CombatRootPose, AnAuthoredStepPassesThroughUnchanged) {
  using namespace Render::Humanoid;
  CombatRootMemory body{};
  for (int frame = 1; frame <= 5; ++frame) {
    CombatRootPose const wanted{
        .offset = {0.0F, -0.10F * static_cast<float>(frame) / 5.0F}};
    body = follow_combat_root(body, wanted, static_cast<float>(frame) / 60.0F);
    EXPECT_NEAR(body.shown().offset.y(), wanted.offset.y(), 1.0e-5F)
        << "frame " << frame;
  }
}

TEST(CombatRootPose, AStepTakenWhileHeStillSettlesIsNotHeldUp) {
  using namespace Render::Humanoid;
  constexpr float k_dt = 1.0F / 60.0F;
  // Thrown out of a lunge he steps the other way. What is left of the lunge fades
  // out under the step.
  CombatRootMemory body{.wanted = {.offset = {0.0F, 0.27F}}};
  float before = body.shown().offset.y();
  for (int frame = 1; frame <= 24; ++frame) {
    CombatRootPose const wanted{
        .offset = {0.0F, -0.15F * std::min(1.0F, static_cast<float>(frame) / 12.0F)}};
    body = follow_combat_root(body, wanted, static_cast<float>(frame) * k_dt);
    float const now = body.shown().offset.y();
    EXPECT_LT(now, before + 1.0e-5F) << "he turns back at frame " << frame;
    before = now;
  }
  EXPECT_NEAR(before, -0.15F, 0.01F);
}

TEST(CombatRootPose, ABlowShowsAtOnceAndASecondOneRunsOnFromTheFirst) {
  using namespace Render::Humanoid;
  constexpr float k_dt = 1.0F / 60.0F;
  auto const bent = [](float give) {
    return CombatRootPose{.give_degrees = {0.0F, give}};
  };
  auto const one = follow_combat_root({}, bent(16.0F), k_dt);
  EXPECT_GT(one.shown().give_degrees.y(), 6.0F) << "nothing to see on the first frame";
  auto const two = follow_combat_root(one, bent(16.0F), 2.0F * k_dt);
  EXPECT_GT(two.shown().give_degrees.y(), 10.0F);

  // Struck again from the other side at the height of it.
  auto const turned = follow_combat_root(two, bent(-16.0F), 3.0F * k_dt);
  EXPECT_LT(std::abs(turned.shown().give_degrees.y() - two.shown().give_degrees.y()),
            13.0F);
}

} // namespace
