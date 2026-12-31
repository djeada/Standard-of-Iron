#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "animation/clip_manifest.h"
#include "animation/guard_manifest.h"
#include "render/cache/static_attachment_spec.h"
#include "render/creature/archetype_registry.h"
#include "render/creature/bake/creature_bake_recipe.h"
#include "render/creature/humanoid/asset/humanoid_face_mesh.h"
#include "render/creature/humanoid/asset/humanoid_manifest.h"
#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/humanoid_types.h"
#include "render/creature/humanoid/schema/skeleton_schema.h"
#include "render/creature/pipeline/creature_asset.h"
#include "render/creature/pipeline/creature_pipeline.h"
#include "render/creature/render_request.h"
#include "render/equipment/weapons/roman_scutum.h"
#include "render/equipment/weapons/shield_carthage.h"
#include "tests/render/creature/humanoid_prepare/prepare_test_support.h"

namespace {

using HumanoidTest::MotionProbeSubmitter;

struct GuardShieldFacingCase {
  Render::GL::ShieldFormationPose pose;
  std::string_view clip;
  QVector3D threat;
  // Which way a roof shield tips off level, when it does.
  QVector3D tips{};
};

constexpr auto k_guard_shield_hand_bone =
    static_cast<std::size_t>(Render::Humanoid::HumanoidBone::HandL);

struct ShieldCase {
  const char* name;
  Render::Creature::StaticAttachmentSpec attachment;
  float handle_z;
  float half_width;
  float half_height;
};

auto issued_shields() -> std::array<ShieldCase, 2> {
  // Measure from the actual board to the centre of its rear handle.
  constexpr std::uint8_t k_base_role = 6;
  return {{
      {"roman_scutum",
       Render::GL::roman_scutum_make_static_attachment(k_base_role),
       -0.034F - 0.065F,
       0.36F,
       0.55F},
      {"carthage_shield",
       Render::GL::carthage_shield_make_static_attachment({}, k_base_role),
       -0.030F,
       0.5525F,
       0.5525F},
  }};
}

auto baked_left_hand_skin(Render::Humanoid::BakeProfile profile,
                          std::string_view clip_name) -> std::optional<QMatrix4x4> {
  auto const& recipe = Render::Humanoid::humanoid_bake_recipe(profile);
  if (recipe.bake_clip_frame == nullptr) {
    return std::nullopt;
  }
  for (std::size_t i = 0; i < recipe.clips.size(); ++i) {
    if (recipe.clips[i].name != clip_name) {
      continue;
    }
    std::vector<QMatrix4x4> palettes;
    recipe.bake_clip_frame(i, 0U, palettes, nullptr);
    if (palettes.size() <= k_guard_shield_hand_bone) {
      return std::nullopt;
    }
    QMatrix4x4 const bind_hand =
        Render::Humanoid::humanoid_bind_palette()[k_guard_shield_hand_bone];
    return palettes[k_guard_shield_hand_bone] * bind_hand.inverted();
  }
  return std::nullopt;
}

TEST(HumanoidGuardShield, ShieldFrontFacesTheThreatInEveryGuardPose) {
  using Pose = Render::GL::ShieldFormationPose;
  constexpr QVector3D k_forward{0.0F, 0.0F, 1.0F};
  constexpr QVector3D k_left{-1.0F, 0.0F, 0.0F};
  constexpr QVector3D k_right{1.0F, 0.0F, 0.0F};
  constexpr QVector3D k_up{0.0F, 1.0F, 0.0F};
  std::array<GuardShieldFacingCase, 13> const cases{{
      {Pose::GuardDefault, "hold", k_forward},
      {Pose::GuardDefault, "idle", k_forward},
      {Pose::GuardDefault, "riding_idle", k_forward},
      {Pose::RomanFront, "hold", k_forward},
      {Pose::CarthageFront, "hold", k_forward},
      {Pose::RomanFront, "testudo_front", k_forward},
      {Pose::RomanTop, "testudo_top", k_up},
      {Pose::RomanLeft, "testudo_left", k_up, k_left},
      {Pose::RomanRight, "testudo_right", k_up, k_right},
      {Pose::RomanRear, "testudo_rear", k_up, -k_forward},
      {Pose::CarthageFront, "carthage_shield_wall_front", k_forward},
      {Pose::CarthageLeft, "carthage_shield_wall_left", k_left},
      {Pose::CarthageRight, "carthage_shield_wall_right", k_right},
  }};

  auto const shields = issued_shields();

  for (auto const& shield : shields) {
    for (auto const profile : {Render::Humanoid::BakeProfile::SwordReady,
                               Render::Humanoid::BakeProfile::Skeleton}) {
      for (auto const& c : cases) {
        auto const hand_skin = baked_left_hand_skin(profile, c.clip);
        ASSERT_TRUE(hand_skin.has_value()) << c.clip;
        auto const board = *hand_skin * shield.attachment.local_offset;
        QVector3D const front =
            board.mapVector(QVector3D(0.0F, 0.0F, 1.0F)).normalized();
        EXPECT_GT(QVector3D::dotProduct(front, c.threat), 0.4F)
            << shield.name << " " << c.clip << " pose " << static_cast<int>(c.pose)
            << " profile " << static_cast<int>(profile)
            << ": the painted face must look at the threat, front (" << front.x()
            << ", " << front.y() << ", " << front.z() << ")";
        if (!c.tips.isNull()) {
          EXPECT_GT(QVector3D::dotProduct(front, c.tips), 0.08F)
              << shield.name << " " << c.clip
              << ": the roof domes, so this tile sheds outward; front (" << front.x()
              << ", " << front.y() << ", " << front.z() << ")";
        }

        QVector3D const hand =
            (*hand_skin *
             Render::Humanoid::humanoid_bind_palette()[k_guard_shield_hand_bone])
                .column(3)
                .toVector3D();
        QVector3D const handle = board.map(QVector3D(0.0F, 0.0F, shield.handle_z));
        EXPECT_LT(hand.distanceToPoint(handle), 1.0e-4F)
            << shield.name << " " << c.clip << ": the shield left the hand";
      }
    }
  }
}

auto closest_point_on_segment(const QVector3D& a,
                              const QVector3D& b,
                              const QVector3D& p) -> QVector3D {
  QVector3D const ab = b - a;
  float const t = std::clamp(QVector3D::dotProduct(p - a, ab) /
                                 std::max(ab.lengthSquared(), 1.0e-6F),
                             0.0F,
                             1.0F);
  return a + ab * t;
}

struct ShieldFacing {
  QVector3D front;
  float toward_holder{0.0F};
};

auto measure_shield_facing(const std::vector<QMatrix4x4>& palettes,
                           const QMatrix4x4& local_offset) -> ShieldFacing {
  constexpr auto k_pelvis =
      static_cast<std::size_t>(Render::Humanoid::HumanoidBone::Pelvis);
  constexpr auto k_neck =
      static_cast<std::size_t>(Render::Humanoid::HumanoidBone::Neck);
  QMatrix4x4 const bind_hand_inverse =
      Render::Humanoid::humanoid_bind_palette()[k_guard_shield_hand_bone].inverted();
  QMatrix4x4 const shield_to_model =
      palettes[k_guard_shield_hand_bone] * bind_hand_inverse * local_offset;
  QVector3D const centre = shield_to_model.column(3).toVector3D();
  QVector3D const torso =
      closest_point_on_segment(palettes[k_pelvis].column(3).toVector3D(),
                               palettes[k_neck].column(3).toVector3D(),
                               centre);
  ShieldFacing facing;
  facing.front = shield_to_model.mapVector(QVector3D(0.0F, 0.0F, 1.0F)).normalized();
  facing.toward_holder =
      QVector3D::dotProduct(facing.front, (torso - centre).normalized());
  return facing;
}

// Undo a clip's baked whole-body turn so a check reads in the body's own frame:
// rpg_sword_spin pirouettes the whole palette, which would otherwise make a knee
// bent over the toes or a shield raised at the threat look turned away.
void unturn_body(const Render::Creature::BakeClipDescriptor& clip,
                 std::uint32_t frame,
                 std::vector<QMatrix4x4>& palette) {
  float const phase =
      (!clip.loops && clip.frame_count > 1U)
          ? static_cast<float>(frame) / static_cast<float>(clip.frame_count - 1U)
          : static_cast<float>(frame) / static_cast<float>(clip.frame_count);
  float const degrees = Render::Humanoid::baked_body_turn_degrees(clip.name, phase);
  if (degrees == 0.0F) {
    return;
  }
  QMatrix4x4 undo;
  undo.rotate(-degrees, 0.0F, 1.0F, 0.0F);
  for (auto& bone : palette) {
    bone = undo * bone;
  }
}

auto sword_bearer_clip_frames()
    -> std::vector<std::pair<std::string_view, std::vector<QMatrix4x4>>> {
  auto const& recipe =
      Render::Humanoid::humanoid_bake_recipe(Render::Humanoid::BakeProfile::SwordReady);
  auto const never_played_with_a_shield = [](std::string_view clip) {
    // The string hand cannot carry a shield during bow locomotion.
    if (clip.ends_with("_bow")) {
      return true;
    }
    for (std::string_view const prefix : {"attack_spear",
                                          "rpg_spear",
                                          "hold_spear",
                                          "attack_bow",
                                          "rpg_bow",
                                          "hold_bow",
                                          "idle_bow",
                                          "riding_bow",
                                          "riding_spear",
                                          "archer_melee",
                                          "sling_throw",
                                          "construct_",
                                          "crew_",
                                          "resource_carry",
                                          "showcase_spear_throw",
                                          "showcase_front_flip",
                                          "showcase_handstand",
                                          "showcase_side_aerial",
                                          "dead_"}) {
      if (clip.starts_with(prefix)) {
        return true;
      }
    }
    return false;
  };
  std::vector<std::pair<std::string_view, std::vector<QMatrix4x4>>> out;
  if (recipe.bake_clip_frame == nullptr) {
    return out;
  }
  for (std::size_t clip = 0; clip < recipe.clips.size(); ++clip) {
    std::string_view const name = recipe.clips[clip].name;
    if (never_played_with_a_shield(name)) {
      continue;
    }
    std::uint32_t const frames = recipe.clips[clip].frame_count;
    std::uint32_t const last = name.starts_with("die_") ? 1U : frames;
    for (std::uint32_t frame = 0; frame < last;
         frame += std::max<std::uint32_t>(1U, frames / 8U)) {
      std::vector<QMatrix4x4> palettes;
      recipe.bake_clip_frame(clip, frame, palettes, nullptr);
      unturn_body(recipe.clips[clip], frame, palettes);
      if (palettes.size() > k_guard_shield_hand_bone) {
        out.emplace_back(name, std::move(palettes));
      }
    }
  }
  return out;
}

auto is_guard_clip(std::string_view clip) -> bool {
  return clip == "hold" || clip == "combat_ready" || clip == "react_block" ||
         clip.starts_with("guard") || clip.starts_with("testudo_") ||
         clip.starts_with("carthage_shield_wall_") ||
         clip.starts_with("attack_sword_") || clip.starts_with("rpg_sword_") ||
         clip == "riding_sword_strike";
}

TEST(HumanoidGuardShield, CarryAndStrikesKeepTheHandleInThePalmAndTheViewClear) {
  using namespace Render::Humanoid;
  constexpr auto k_head = static_cast<std::size_t>(HumanoidBone::Head);
  auto const eye = humanoid_face_layout().eye_centre;
  auto const sight = humanoid_face_point({0.0F, eye.y()}).position;
  auto const inverse_hand =
      humanoid_bind_palette()[k_guard_shield_hand_bone].inverted();
  auto const& recipe = humanoid_bake_recipe(BakeProfile::SwordReady);
  ASSERT_NE(recipe.bake_clip_frame, nullptr);
  auto const shields = issued_shields();
  std::vector<QMatrix4x4> palette;
  for (std::size_t i = 0; i < recipe.clips.size(); ++i) {
    auto const& clip = recipe.clips[i];
    std::string_view const name = clip.name;
    // The testudo has its own overhead poses. A personal block must leave
    // the attacker in sight, even at the peak of the impact.
    if (!(name == "idle" || name == "walk" || name == "run" || name == "combat_ready" ||
          name == "riding_idle" || name == "riding_charge" ||
          name == "riding_sword_strike" || name.starts_with("attack_sword_") ||
          name.starts_with("rpg_sword_") || name == "hold" ||
          name.starts_with("guard") || name.starts_with("react_"))) {
      continue;
    }
    for (std::uint32_t frame = 0; frame < clip.frame_count; ++frame) {
      recipe.bake_clip_frame(i, frame, palette, nullptr);
      unturn_body(clip, frame, palette);
      auto const& hand = palette.at(k_guard_shield_hand_bone);
      for (auto const& shield : shields) {
        SCOPED_TRACE(::testing::Message()
                     << shield.name << " " << name << " " << frame);
        auto const board = hand * inverse_hand * shield.attachment.local_offset;
        auto const handle = board.map(QVector3D(0.0F, 0.0F, shield.handle_z));
        EXPECT_LT(handle.distanceToPoint(hand.column(3).toVector3D()), 1.0e-4F);

        if (name == "react_block" || name == "hold" || name == "combat_ready" ||
            name.starts_with("guard")) {
          auto const top = board.map(QVector3D(0.0F, shield.half_height, 0.0F));
          EXPECT_LT(top.y(), palette.at(k_head).map(sight).y() - 0.05F);
        }

        // Intersect a forward ray between the eyes with the shield plane.
        auto const inverse = board.inverted();
        auto const eye_on_board = inverse.map(palette.at(k_head).map(sight));
        auto const forward = inverse.mapVector({0.0F, 0.0F, 1.0F});
        if (forward.z() <= 0.0F || eye_on_board.z() >= 0.0F) {
          continue;
        }
        auto const hit = eye_on_board - forward * (eye_on_board.z() / forward.z());
        if (shield.half_height == shield.half_width) {
          EXPECT_GT(hit.length(), shield.half_width);
        } else {
          EXPECT_TRUE(std::abs(hit.x()) > shield.half_width ||
                      std::abs(hit.y()) > shield.half_height);
        }
      }
    }
  }
}

TEST(HumanoidGuardShield, RaisingTheShieldMidStrideNeverFlipsTheWrist) {
  using namespace Render::Creature;
  using namespace Render::Creature::Pipeline;
  using Bone = Render::Humanoid::HumanoidBone;
  using State = AnimationStateId;
  CreaturePipeline const pipeline;
  auto const shields = issued_shields();
  auto const inverse_hand =
      Render::Humanoid::humanoid_bind_palette()[k_guard_shield_hand_bone].inverted();
  for (auto clip : {Animation::k_humanoid_hold_clip,
                    Animation::k_humanoid_testudo_front_clip,
                    Animation::k_humanoid_testudo_top_clip,
                    Animation::k_humanoid_testudo_left_clip,
                    Animation::k_humanoid_testudo_right_clip,
                    Animation::k_humanoid_testudo_rear_clip,
                    Animation::k_humanoid_carthage_shield_wall_front_clip,
                    Animation::k_humanoid_carthage_shield_wall_left_clip,
                    Animation::k_humanoid_carthage_shield_wall_right_clip}) {
    bool const wall = clip >= Animation::k_humanoid_carthage_shield_wall_first_clip;
    auto const& shield = shields[wall ? 1U : 0U];
    CreatureRenderRequest request{};
    request.archetype = ArchetypeRegistry::k_humanoid_base;
    request.creature_asset_id = k_humanoid_sword_asset;
    auto& guard = request.upper_body_overlay;
    guard.archetype = request.archetype;
    guard.mode = clip == Animation::k_humanoid_hold_clip
                     ? PlaybackLayerMode::ArmsOverlay
                     : PlaybackLayerMode::UpperBodyOverlay;
    guard.state = State::Hold;
    guard.clip_id = clip;
    for (auto movement : {State::Walk, State::Run}) {
      request.state = movement;
      for (float start : {0.0F, 0.25F, 0.5F, 0.75F}) {
        QVector3D previous_front;
        QVector3D previous_up;
        for (int i = 0; i <= 60; ++i) {
          SCOPED_TRACE(::testing::Message()
                       << shield.name << " clip " << clip << " movement "
                       << static_cast<int>(movement) << " start " << start << " frame "
                       << i);
          guard.weight = static_cast<float>(i) / 60.0F;
          request.phase = std::fmod(start + guard.weight, 1.0F);
          MotionProbeSubmitter sink;
          pipeline.submit_requests(std::span(&request, 1), sink);
          ASSERT_EQ(sink.bones.size(), Render::Humanoid::k_bone_count);
          auto const board = sink.bones[k_guard_shield_hand_bone] * inverse_hand *
                             shield.attachment.local_offset;
          auto const front = board.column(2).toVector3D().normalized();
          auto const up = board.column(1).toVector3D().normalized();
          if (i > 0) {
            EXPECT_GT(QVector3D::dotProduct(previous_front, front), 0.94F);
            EXPECT_GT(QVector3D::dotProduct(previous_up, up), 0.94F);
          }
          previous_front = front;
          previous_up = up;
          auto const head =
              sink.bones[static_cast<std::size_t>(Bone::Head)].column(3).toVector3D();
          EXPECT_GT(QVector3D::dotProduct(board.column(3).toVector3D() - head, front),
                    0.06F)
              << "the board swept through the helmet";
        }
      }
    }
  }
}

TEST(HumanoidGuardShield, ShieldFrontNeverFacesItsBearerInAnyState) {
  auto const clip_frames = sword_bearer_clip_frames();
  ASSERT_FALSE(clip_frames.empty());
  for (auto const& shield : issued_shields()) {
    for (auto const& [clip, palettes] : clip_frames) {
      auto const facing =
          measure_shield_facing(palettes, shield.attachment.local_offset);
      EXPECT_LT(facing.toward_holder, 0.0F)
          << shield.name << " " << clip << " painted face turned onto the bearer";
      if (!is_guard_clip(clip) &&
          (clip.starts_with("idle") || clip.starts_with("walk") ||
           clip.starts_with("run") || clip.starts_with("riding_"))) {
        EXPECT_LT(facing.front.x(), -0.5F)
            << shield.name << " " << clip << " carry faces out from the left flank";
      }
      if (is_guard_clip(clip) && !clip.starts_with("testudo_") &&
          !clip.starts_with("carthage_shield_wall_")) {
        EXPECT_GT(facing.front.z(), 0.4F)
            << shield.name << " " << clip << " a raised shield faces the threat";
      }
    }
  }
}

} // namespace
