#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>
#include <numbers>
#include <string>
#include <vector>

#include "animation/clip_manifest.h"
#include "animation/locomotion_manifest.h"
#include "animation/rig/humanoid_proportions.h"
#include "animation/rig/issue_weapons.h"
#include "animation/selection_manifest.h"
#include "game/core/component.h"
#include "game/core/entity.h"
#include "game/core/world.h"
#include "game/session/session_context.h"
#include "game/systems/combat_actions/combat_action_definition.h"
#include "render/creature/humanoid/animation/animation_inputs.h"
#include "render/creature/humanoid/asset/humanoid_manifest.h"
#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/schema/skeleton_schema.h"
#include "render/creature/pipeline/humanoid_transition_continuity.h"
#include "render/equipment/weapons/spear_renderer.h"
#include "render/equipment/weapons/sword_renderer.h"
#include "render/frame/draw_context.h"
#include "render/frame/world_view.h"

namespace {

namespace Actions = Game::Systems::CombatActions;
using Id = Actions::CombatActionId;
using Render::Humanoid::BakeProfile;
using Render::Humanoid::HumanoidBone;

TEST(WeaponHandling, ArmyBlowsMakeContactAndRepeatWithoutHoldingTheOldSwing) {
  Engine::Core::World world;
  auto* fighter = world.create_entity();
  auto* action = fighter->add_component<Engine::Core::RpgCommanderActionComponent>();
  ASSERT_NE(action, nullptr);
  action->action_running = true;
  fighter->add_component<Engine::Core::UnitComponent>();
  auto* commander = fighter->add_component<Engine::Core::CommanderComponent>();
  Render::GL::DrawContext ctx{};
  ctx.world = &world;
  ctx.entity = fighter;
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  auto sample = [&](float phase) {
    action->normalized_action_time = phase;
    Engine::Core::publish_creature_presentation(fighter, &world);
    return Render::GL::sample_anim_state(ctx);
  };
  using Event = Actions::CombatActionEventType;
  for (auto const id : {Id::RtsSwordStrike, Id::RtsSpearThrust, Id::RtsHeavyOverhead}) {
    action->combat_action_id = static_cast<std::uint8_t>(id);
    auto const* def = Actions::find_combat_action_definition(id);
    ASSERT_NE(def, nullptr);
    float const hit =
        Actions::action_event_normalized_time(*def, Event::ActiveStart, -1.0F);
    float const end =
        Actions::action_event_normalized_time(*def, Event::WeaponTraceEnd, -1.0F);
    commander->fpv_controlled = false;
    action->melee_attack_sequence = 1U;
    auto const contact = sample(hit);
    ASSERT_TRUE(contact.timed_melee_gesture());
    EXPECT_NEAR(contact.authored_action_phase, 0.5F, 0.025F);
    EXPECT_LT(sample(hit * 0.7F).authored_action_phase, 0.32F);
    EXPECT_GT(sample(end).authored_action_phase, 0.9F);
    float previous = 0.0F;
    for (int i = 0; i <= 100; ++i) {
      auto const pose = sample(i / 100.0F);
      EXPECT_GE(pose.authored_action_phase, previous);
      EXPECT_EQ(pose.attack_variant, contact.attack_variant);
      previous = pose.authored_action_phase;
    }
    ++action->melee_attack_sequence;
    auto const second = sample(0.0F);
    EXPECT_FLOAT_EQ(second.authored_action_phase, 0.0F);
    EXPECT_NE(second.attack_variant, contact.attack_variant);

    commander->fpv_controlled = true;
    auto const traced = sample(hit);
    EXPECT_TRUE(traced.action_owns_the_body());
    EXPECT_FLOAT_EQ(traced.authored_action_phase, hit);
    EXPECT_EQ(traced.authored_action_clip, Actions::drawn_clip(*def));
  }
}

TEST(WeaponHandling, ANewTimedCutOwnsTheHandsEvenWhenHitPauseCutRecoveryShort) {
  using namespace Render::Creature;
  using namespace Render::Creature::Pipeline;
  for (int hz : {24, 30, 60, 120}) {
    SCOPED_TRACE(hz);
    HumanoidOverlayMemory memory{};
    PlaybackLayerRequest attack{.archetype = 1U,
                                .state = AnimationStateId::AttackSword,
                                .phase = 0.56F,
                                .weight = 1.0F,
                                .clip_id = Animation::k_humanoid_attack_sword_a_clip,
                                .mode = PlaybackLayerMode::UpperBodyAndLegsOverlay};
    (void)advance_humanoid_overlay(
        attack,
        memory,
        {.time = 0.0F, .combat_pose = true, .timed_melee_gesture = true});
    attack.clip_id = Animation::k_humanoid_attack_sword_b_clip;
    for (int frame = 1; frame <= hz / 2; ++frame) {
      float const t = static_cast<float>(frame) / static_cast<float>(hz);
      attack.phase = t;
      auto const policy = Animation::resolve_combat_playback_layer_policy({
          .has_authoritative_combat = true,
          .phase = t < 0.35F ? Animation::CombatTransactionPhase::Anticipation
                             : Animation::CombatTransactionPhase::Strike,
          .rooted_action = true,
          .action_state_differs_from_base = true,
          .melee_gesture_phase = t,
      });
      attack.weight = policy.upper_body_weight;
      auto const shown = advance_humanoid_overlay(
          attack,
          memory,
          {.time = t, .combat_pose = true, .timed_melee_gesture = true});
      if (t >= 0.3F) {
        EXPECT_FLOAT_EQ(shown.weight, 1.0F);
        EXPECT_FLOAT_EQ(shown.phase, t);
        EXPECT_EQ(shown.clip_id, attack.clip_id);
      }
    }
  }
}

TEST(WeaponHandling, MountedSwordAimSurvivesTheShieldPoseBake) {
  constexpr auto k_clip = Animation::k_humanoid_riding_sword_strike_clip;
  for (auto profile : {BakeProfile::SwordReady, BakeProfile::Skeleton}) {
    SCOPED_TRACE(static_cast<int>(profile));
    auto const& recipe = Render::Humanoid::humanoid_bake_recipe(profile);
    auto const last = recipe.clips[k_clip].frame_count - 1U;
    QVector3D guard;
    for (auto f : {0U, 2U * last / 3U, last}) {
      std::vector<QMatrix4x4> frame;
      recipe.bake_clip_frame(k_clip, f, frame, nullptr);
      ASSERT_GE(frame.size(), Render::Humanoid::k_bone_count);
      auto const joint = [&](HumanoidBone bone) {
        return frame[static_cast<std::size_t>(bone)].column(3).toVector3D();
      };
      auto const neck = joint(HumanoidBone::Head) - joint(HumanoidBone::Neck);
      auto const up = neck.normalized();
      if (f == 0U) {
        guard = up;
      } else if (f == last) {
        EXPECT_GT(QVector3D::dotProduct(up, guard), 0.999F);
      } else {
        EXPECT_LT(QVector3D::dotProduct(up, guard), 0.96F);
      }
    }
  }
}

TEST(WeaponHandling, SideCutsLeadWithTheEdge) {
  auto const& recipe = Render::Humanoid::humanoid_bake_recipe(BakeProfile::SwordReady);
  auto const hand = static_cast<std::size_t>(HumanoidBone::HandR);
  auto const blade_in_hand =
      Render::Humanoid::humanoid_bind_palette()[hand].inverted() *
      Render::GL::sword_make_static_attachment({}, 0U).local_offset;
  for (auto clip : {Animation::k_humanoid_attack_sword_a_clip,
                    Animation::k_humanoid_attack_sword_b_clip,
                    Animation::k_humanoid_rpg_sword_slash_left_clip,
                    Animation::k_humanoid_rpg_sword_slash_right_clip,
                    Animation::k_humanoid_rpg_sword_spin_clip}) {
    auto const& spec = recipe.clips[clip];
    SCOPED_TRACE(std::string(spec.name));
    auto sword_at = [&](std::uint32_t f) {
      std::vector<QMatrix4x4> frame;
      recipe.bake_clip_frame(clip, f, frame, nullptr);
      float const phase = static_cast<float>(f) / (spec.frame_count - 1U);
      QMatrix4x4 undo;
      undo.rotate(-Render::Humanoid::baked_body_turn_degrees(spec.name, phase),
                  0.0F,
                  1.0F,
                  0.0F);
      return undo * frame.at(hand) * blade_in_hand;
    };
    auto const mid = spec.frame_count / 2U;
    auto const edge = sword_at(mid).column(0).toVector3D().normalized();
    auto const before = sword_at(mid - 1U).column(1).toVector3D();
    auto const after = sword_at(mid + 1U).column(1).toVector3D();
    EXPECT_GT(QVector3D::dotProduct(edge, (after - before).normalized()), 0.84F);
  }
}

TEST(WeaponHandling, SwordGripsKeepThePommelAndShieldClearOfTheForearms) {
  auto const hand = static_cast<std::size_t>(HumanoidBone::HandR);
  auto const blade_in_hand =
      Render::Humanoid::humanoid_bind_palette()[hand].inverted() *
      Render::GL::sword_make_static_attachment({}, 0U).local_offset;
  for (auto profile : {BakeProfile::SwordReady, BakeProfile::Skeleton}) {
    SCOPED_TRACE(static_cast<int>(profile));
    auto const& recipe = Render::Humanoid::humanoid_bake_recipe(profile);
    for (auto clip : {Animation::k_humanoid_combat_ready_clip,
                      Animation::k_humanoid_guard_clip,
                      Animation::k_humanoid_guard_struck_clip,
                      Animation::k_humanoid_react_flinch_clip,
                      Animation::k_humanoid_react_block_clip,
                      Animation::k_humanoid_react_evade_clip,
                      Animation::k_humanoid_react_stagger_clip,
                      Animation::k_humanoid_attack_sword_a_clip,
                      Animation::k_humanoid_attack_sword_b_clip,
                      Animation::k_humanoid_attack_sword_c_clip,
                      Animation::k_humanoid_rpg_sword_slash_left_clip,
                      Animation::k_humanoid_rpg_sword_slash_right_clip,
                      Animation::k_humanoid_rpg_sword_overhead_clip,
                      Animation::k_humanoid_rpg_sword_thrust_clip,
                      Animation::k_humanoid_rpg_sword_finisher_clip,
                      Animation::k_humanoid_rpg_sword_spin_clip}) {
      auto const& spec = recipe.clips[clip];
      SCOPED_TRACE(std::string(spec.name));
      for (std::uint32_t f = 0; f < spec.frame_count; ++f) {
        SCOPED_TRACE(f);
        std::vector<QMatrix4x4> frame;
        recipe.bake_clip_frame(clip, f, frame, nullptr);
        auto const joint = [&](HumanoidBone bone) -> const QMatrix4x4& {
          return frame.at(static_cast<std::size_t>(bone));
        };
        auto const forearm = [&](HumanoidBone elbow, HumanoidBone fist) {
          return (joint(fist).column(3) - joint(elbow).column(3))
              .toVector3D()
              .normalized();
        };
        auto const right = forearm(HumanoidBone::ForearmR, HumanoidBone::HandR);
        auto const left = forearm(HumanoidBone::ForearmL, HumanoidBone::HandL);
        auto const sword = joint(HumanoidBone::HandR) * blade_in_hand;
        auto const blade = sword.column(1).toVector3D().normalized();
        auto const knuckles =
            joint(HumanoidBone::HandR).column(2).toVector3D().normalized();
        auto const shield =
            joint(HumanoidBone::HandL).column(2).toVector3D().normalized();
        // Keep at least 30 degrees between forearm and blade, with both
        // elbows behind their respective grips even during the spin.
        EXPECT_LT(std::abs(QVector3D::dotProduct(right, blade)), 0.8661F);
        EXPECT_GT(QVector3D::dotProduct(right, knuckles), 0.4F);
        EXPECT_GT(QVector3D::dotProduct(left, shield), 0.4F);
        if (clip == Animation::k_humanoid_guard_clip ||
            clip == Animation::k_humanoid_combat_ready_clip) {
          EXPECT_GT(right.z(), 0.6F);
          EXPECT_GT(left.z(), 0.6F);
        }
      }
    }
  }
}

TEST(WeaponHandling, CommanderSwordCutsBraceAtContactAndReturnToGuard) {
  auto const& recipe = Render::Humanoid::humanoid_bake_recipe(BakeProfile::SwordReady);
  auto const hand = static_cast<std::size_t>(HumanoidBone::HandR);
  auto const blade_in_hand =
      Render::Humanoid::humanoid_bind_palette()[hand].inverted() *
      Render::GL::sword_make_static_attachment({}, 0U).local_offset;
  for (auto clip : {Animation::k_humanoid_rpg_sword_slash_left_clip,
                    Animation::k_humanoid_rpg_sword_slash_right_clip,
                    Animation::k_humanoid_rpg_sword_overhead_clip,
                    Animation::k_humanoid_rpg_sword_thrust_clip,
                    Animation::k_humanoid_rpg_sword_finisher_clip,
                    Animation::k_humanoid_rpg_sword_spin_clip}) {
    auto const& spec = recipe.clips[clip];
    SCOPED_TRACE(std::string(spec.name));
    auto const markers = Animation::authored_humanoid_clip_markers(clip);
    auto const last = spec.frame_count - 1U;
    auto const contact = static_cast<std::uint32_t>(
        std::lround(markers.contact * static_cast<float>(last)));
    bool const left_leads = clip == Animation::k_humanoid_rpg_sword_slash_right_clip;
    QVector3D start;
    QVector3D support;
    QVector3D guard;
    QVector3D guard_edge;
    QVector3D previous;
    QVector3D previous_edge;
    for (std::uint32_t f = 0; f <= last; ++f) {
      SCOPED_TRACE(f);
      std::vector<QMatrix4x4> frame;
      recipe.bake_clip_frame(clip, f, frame, nullptr);
      ASSERT_GE(frame.size(), Render::Humanoid::k_bone_count);
      auto joint = [&](HumanoidBone bone) {
        return frame[static_cast<std::size_t>(bone)].column(3).toVector3D();
      };
      auto const lead = joint(left_leads ? HumanoidBone::FootL : HumanoidBone::FootR);
      auto const rear = joint(left_leads ? HumanoidBone::FootR : HumanoidBone::FootL);

      // Measure the edge in the fighter's frame, even during the spin.
      float const phase = static_cast<float>(f) / static_cast<float>(last);
      QMatrix4x4 undo;
      undo.rotate(-Render::Humanoid::baked_body_turn_degrees(spec.name, phase),
                  0.0F,
                  1.0F,
                  0.0F);
      auto const sword = undo * frame[hand] * blade_in_hand;
      auto const blade = sword.column(1).toVector3D().normalized();
      auto const edge = sword.column(0).toVector3D().normalized();
      if (f == 0U) {
        start = lead;
        support = rear;
        guard = blade;
        guard_edge = edge;
      } else {
        EXPECT_GT(QVector3D::dotProduct(previous_edge, edge), 0.75F)
            << "the wrist flipped between frames";
        EXPECT_GT(QVector3D::dotProduct(previous, blade), 0.80F)
            << "blade snapped between frames";
      }
      previous = blade;
      previous_edge = edge;
      EXPECT_LT((rear - support).length(), 0.001F);
      EXPECT_GT((joint(HumanoidBone::HandR) - joint(HumanoidBone::Head)).length(),
                0.17F);
      if (f == contact) {
        EXPECT_NEAR(lead.y(), start.y(), 0.001F);
        EXPECT_GT(lead.z() - start.z(), 0.35F);
      }
      if (f == last) {
        EXPECT_LT((lead - start).length(), 0.001F);
        EXPECT_GT(QVector3D::dotProduct(guard, blade), 0.999F);
        EXPECT_GT(QVector3D::dotProduct(guard_edge, edge), 0.999F);
      }
    }
  }
}

TEST(WeaponHandling, ThrowersPlantTheFrontFootAndRollOverTheRearToe) {
  auto const& recipe = Render::Humanoid::humanoid_bake_recipe(BakeProfile::Default);
  // At a right angle the contact lift is the full ankle-to-toe distance.
  float const toe =
      Animation::humanoid_foot_contact_lift(-std::numbers::pi_v<float> * 0.5F);
  for (auto clip : {Animation::k_humanoid_sling_throw_clip,
                    Animation::k_humanoid_javelin_throw_clip}) {
    auto const& spec = recipe.clips[clip];
    SCOPED_TRACE(std::string(spec.name));
    auto const markers = Animation::authored_humanoid_clip_markers(clip);
    auto const last = spec.frame_count - 1U;
    auto const release = static_cast<std::uint32_t>(
        std::lround(markers.weapon_release * static_cast<float>(last)));
    QVector3D start;
    QVector3D pivot;
    float recovery_lift = 0.0F;
    for (std::uint32_t f = 0; f <= last; ++f) {
      std::vector<QMatrix4x4> frame;
      recipe.bake_clip_frame(clip, f, frame, nullptr);
      ASSERT_GE(frame.size(), Render::Humanoid::k_bone_count);
      auto const& back = frame[static_cast<std::size_t>(HumanoidBone::FootR)];
      auto const& lead = frame[static_cast<std::size_t>(HumanoidBone::FootL)];
      auto const front = lead.column(3).toVector3D();
      auto const contact = back.map(QVector3D(0.0F, 0.0F, toe));
      if (f == 0U) {
        start = front;
        pivot = contact;
      }
      EXPECT_LT((contact - pivot).length(), 0.0001F) << f;
      if (f == release) {
        EXPECT_NEAR(front.y(), start.y(), 0.0001F);
        EXPECT_GT(front.z() - start.z(), 0.15F);
        EXPECT_GT(back.column(3).y() - pivot.y(), 0.018F);
        auto const& head = frame[static_cast<std::size_t>(HumanoidBone::Head)];
        EXPECT_GT(head.column(2).z(), 0.99F);
      } else if (f > release) {
        recovery_lift = std::max(recovery_lift, front.y() - start.y());
      }
      if (f == last) {
        EXPECT_LT((front - start).length(), 0.0001F);
      }
    }
    EXPECT_GT(recovery_lift, 0.025F);
  }
}

TEST(WeaponHandling, ShouldersStayOnTheTurningChestWithoutStretchingEitherArm) {
  using HP = Render::GL::HumanProportions;
  using Bone = HumanoidBone;
  auto const bind = Render::Humanoid::humanoid_bind_palette();
  auto const index = [](Bone bone) {
    return static_cast<std::size_t>(bone);
  };
  auto const chest = index(Bone::Chest);
  auto const bind_local = bind[chest].inverted();
  for (auto const profile : Render::Humanoid::humanoid_bake_profiles()) {
    SCOPED_TRACE(static_cast<int>(profile));
    auto const& recipe = Render::Humanoid::humanoid_bake_recipe(profile);
    for (std::size_t c = 0; c < recipe.clips.size(); ++c) {
      auto const& clip = recipe.clips[c];
      SCOPED_TRACE(std::string(clip.name));
      float drift = 0.0F;
      float length_error = 0.0F;
      std::vector<QMatrix4x4> previous;
      for (std::uint32_t f = 0; f < clip.frame_count; ++f) {
        std::vector<QMatrix4x4> frame;
        recipe.bake_clip_frame(c, f, frame, nullptr);
        ASSERT_GE(frame.size(), Render::Humanoid::k_bone_count);
        auto pos = [&](Bone bone) {
          return frame[index(bone)].column(3).toVector3D();
        };
        auto check = [&](Bone shoulder, Bone arm, Bone forearm, Bone hand) {
          auto const anchor = frame[chest].map(
              bind_local.map(bind[index(shoulder)].column(3).toVector3D()));
          drift = std::max(drift, (pos(shoulder) - anchor).length());
          length_error = std::max(
              {length_error,
               (pos(arm) - pos(shoulder)).length(),
               std::abs((pos(forearm) - pos(arm)).length() - HP::UPPER_ARM_LEN),
               std::abs((pos(hand) - pos(forearm)).length() - HP::FORE_ARM_LEN)});
          if (!previous.empty()) {
            // A fast strike moves the entire arm. Catch the elbow flipping
            // across the body while its two endpoints barely move.
            auto travel = [&](Bone bone) {
              return (pos(bone) - previous[index(bone)].column(3).toVector3D())
                  .length();
            };
            EXPECT_LT(travel(forearm),
                      travel(shoulder) + travel(hand) + 0.5F * HP::UPPER_ARM_LEN)
                << "elbow flip at frame " << f;
          }
        };
        check(Bone::ShoulderL, Bone::UpperArmL, Bone::ForearmL, Bone::HandL);
        check(Bone::ShoulderR, Bone::UpperArmR, Bone::ForearmR, Bone::HandR);
        previous.swap(frame);
      }
      EXPECT_LT(drift, 0.5F * HP::UPPER_ARM_R);
      EXPECT_LT(length_error, 0.0011F);
    }
  }
}

TEST(WeaponHandling, BakedTraceFollowsTheEquippedMeshThroughEveryFrame) {
  namespace Weapon = Animation::Rig::IssueWeapon;
  auto const sword = Render::GL::sword_make_static_attachment({}, 0U);
  auto const spear = Render::GL::spear_make_static_attachment({}, 0U);
  auto const hand = static_cast<std::size_t>(HumanoidBone::HandR);
  auto const bind_inverse = Render::Humanoid::humanoid_bind_palette()[hand].inverted();
  for (auto const profile : {BakeProfile::SwordReady, BakeProfile::SpearReady}) {
    bool const is_spear = profile == BakeProfile::SpearReady;
    auto const& recipe = Render::Humanoid::humanoid_bake_recipe(profile);
    int clips = 0;
    for (std::size_t c = 0; c < recipe.clips.size(); ++c) {
      auto const& clip = recipe.clips[c];
      bool const carriage = clip.name == "combat_ready" ||
                            clip.name.starts_with("react_") ||
                            clip.name.starts_with("guard");
      if (!carriage &&
          clip.name.find(is_spear ? "spear" : "sword") == std::string_view::npos) {
        continue;
      }
      SCOPED_TRACE(std::string(clip.name));
      ++clips;
      for (std::uint32_t f = 0; f < clip.frame_count; ++f) {
        SCOPED_TRACE(f);
        std::vector<QMatrix4x4> palette;
        std::vector<QMatrix4x4> sockets;
        recipe.bake_clip_frame(c, f, palette, &sockets);
        ASSERT_EQ(sockets.size(), recipe.sockets.size());
        ASSERT_GE(palette.size(), Render::Humanoid::k_bone_count);
        auto const transform = palette[hand] * bind_inverse;
        auto check = [&](std::string_view name, const QVector3D& mesh_point) {
          for (std::size_t i = 0; i < sockets.size(); ++i) {
            if (recipe.sockets[i].name == name) {
              EXPECT_LT((sockets[i].column(3).toVector3D() - mesh_point).length(),
                        1.0e-4F)
                  << name;
              return;
            }
          }
          FAIL() << "Missing trace socket " << name;
        };
        if (is_spear) {
          auto const held = transform * spear.local_offset;
          check("spear_shaft_base_r",
                held.map(QVector3D{0.0F, -Weapon::spear_butt_behind_grip, 0.0F}));
          check("spear_shaft_tip_r",
                held.map(QVector3D{0.0F, Weapon::spear_shaft_length, 0.0F}));
          check("spear_head_tip_r",
                held.map(QVector3D{0.0F, Weapon::spear_length, 0.0F}));
          if (carriage || clip.name.starts_with("attack_spear") ||
              clip.name.starts_with("rpg_spear")) {
            auto const lead = palette[static_cast<std::size_t>(HumanoidBone::HandL)]
                                  .column(3)
                                  .toVector3D();
            auto const between = lead - palette[hand].column(3).toVector3D();
            auto const shaft = held.column(1).toVector3D().normalized();
            EXPECT_LT(QVector3D::crossProduct(between, shaft).length(), 0.035F);
            EXPECT_GT(QVector3D::dotProduct(between, shaft), 0.13F);
          }
        } else {
          auto const blade = transform * sword.local_offset;
          check("sword_blade_base_r", blade.map(QVector3D{}));
          check("sword_blade_tip_r",
                blade.map(QVector3D{0.0F, Weapon::sword_blade_length, 0.0F}));
        }
      }
    }
    EXPECT_GE(clips, 6);
  }
}

} // namespace
