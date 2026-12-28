#include <algorithm>
#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "render/creature/wildlife/monkey.h"
#include "render/creature/wildlife/wildlife_breed.h"
#include "render/creature/wildlife/wildlife_rig.h"
#include "render/creature/wildlife/wildlife_stride.h"
#include "render/entity/wildlife/wildlife_coats.h"

namespace {

using Render::Wildlife::Breed;
using Render::Wildlife::Clip;
using Render::Wildlife::RigPose;

struct BoneLength {
  std::string name;
  float metres;
};

auto bone_lengths(const RigPose& pose) -> std::vector<BoneLength> {
  std::vector<BoneLength> bones{
      {"neck", (pose.poll - pose.withers).length()},
      {"head", (pose.muzzle - pose.poll).length()},
      {"jaw", (pose.jaw_tip - pose.jaw_hinge).length()},
      {"left ear", (pose.ear_tip_l - pose.ear_base_l).length()},
      {"right ear", (pose.ear_tip_r - pose.ear_base_r).length()},
      {"tail base", (pose.tail_mid - pose.tail_base).length()},
      {"tail tip", (pose.tail_tip - pose.tail_mid).length()},
  };
  for (std::size_t i = 0; i < pose.legs.size(); ++i) {
    auto const& leg = pose.legs[i];
    std::string const name = "leg " + std::to_string(i);
    bones.push_back({name + " upper", (leg.knee - leg.shoulder).length()});
    bones.push_back({name + " lower", (leg.foot - leg.knee).length()});
    bones.push_back({name + " paw", (leg.toe - leg.foot).length()});
  }
  return bones;
}

template <typename Check>
void for_every_clip(Check&& check) {
  for (auto const& assets : Render::Wildlife::breed_assets()) {
    for (const Clip& clip : assets.breed->clips) {
      SCOPED_TRACE(std::string(assets.breed->name) + ":" + std::string(clip.desc.name));
      check(*assets.breed, clip);
    }
  }
}

auto joints_of(const RigPose& pose) -> std::vector<QVector3D> {
  std::vector<QVector3D> joints{pose.body_rear,
                                pose.body_front,
                                pose.withers,
                                pose.poll,
                                pose.muzzle,
                                pose.jaw_tip,
                                pose.tail_mid,
                                pose.tail_tip};
  for (auto const& leg : pose.legs) {
    joints.insert(joints.end(), {leg.shoulder, leg.knee, leg.foot, leg.toe});
  }
  return joints;
}

auto largest_move(const RigPose& from, const RigPose& to) -> float {
  auto const a = joints_of(from);
  auto const b = joints_of(to);
  float largest = 0.0F;
  for (std::size_t i = 0; i < a.size(); ++i) {
    largest = std::max(largest, (b[i] - a[i]).length());
  }
  return largest;
}

} // namespace

TEST(WildlifeRigIntegrity, MacaqueKeepsItsFaceAndEyePlacementAcrossDetailLevels) {
  using namespace Render::Wildlife;
  using Render::Creature::Pipeline::CreatureKind;
  using Render::Creature::Quadruped::EllipsoidNode;
  const auto& assets = breed_assets(CreatureKind::Monkey);
  const auto& rig = *assets.recipe->runtime;
  const auto coat = Render::GL::Wildlife::wildlife_coat(
      CreatureKind::Monkey, {0.6F, 0.5F, 0.3F}, 42U);
  ASSERT_EQ(coat.role_count, assets.breed->role_count);
  ASSERT_LE(coat.role_count, coat.roles.size());
  const auto eyes = [&](const auto& lod) {
    std::vector<QVector3D> centres;
    bool has_head = false;
    for (const auto& part : lod.mesh_nodes) {
      EXPECT_GE(part.color_role, 1U);
      EXPECT_LE(part.color_role, coat.role_count);
      if (part.debug_name == "monkey.head") {
        has_head = true;
        EXPECT_EQ(part.color_role, static_cast<std::uint8_t>(MonkeyRole::Coat))
            << "face and fur are one surface; its tone says which is which";
      }
      if (part.debug_name == "monkey.eye") {
        EXPECT_EQ(part.anchor_bone, bone_index(Bone::Head));
        EXPECT_EQ(part.color_role, static_cast<std::uint8_t>(MonkeyRole::Eye));
        if (const auto* eye = std::get_if<EllipsoidNode>(&part.data)) {
          centres.push_back(eye->center);
        }
      }
    }
    EXPECT_TRUE(has_head);
    return centres;
  };
  const auto full = eyes(rig.lod_full);
  ASSERT_EQ(full.size(), 2U);
  EXPECT_EQ(full[0], mirrored(full[1]));
  EXPECT_EQ(eyes(rig.lod_minimal), full);
}

TEST(WildlifeRigIntegrity, BonesKeepTheirLengthInEveryClip) {
  constexpr float k_tolerance = 0.02F;
  for_every_clip([](const Breed& breed, const Clip& clip) {
    auto const rest = bone_lengths(pose_animal(*breed.anatomy, {}));
    for (int step = 0; step <= 48; ++step) {
      float const phase = static_cast<float>(step) / 48.0F;
      auto const live = bone_lengths(breed.pose(clip, phase));
      for (std::size_t i = 0; i < rest.size(); ++i) {
        ASSERT_NEAR(live[i].metres / rest[i].metres, 1.0F, k_tolerance)
            << rest[i].name << " at phase " << phase;
      }
    }
  });
}

TEST(WildlifeRigIntegrity, NothingSinksIntoTheGround) {
  for_every_clip([](const Breed& breed, const Clip& clip) {
    for (int step = 0; step <= 48; ++step) {
      float const phase = static_cast<float>(step) / 48.0F;
      for (auto const& joint : joints_of(breed.pose(clip, phase))) {
        ASSERT_GE(joint.y(), -0.05F) << "at phase " << phase;
      }
    }
  });
}

TEST(WildlifeRigIntegrity, LoopsCloseAndNoFrameJumps) {
  for_every_clip([](const Breed& breed, const Clip& clip) {
    if (clip.desc.loops) {
      EXPECT_LT(largest_move(breed.pose(clip, 0.0F), breed.pose(clip, 1.0F)), 1.0e-3F);
    }
    // Ten samples a frame: a real jump stays the same size however finely it is cut.
    auto const samples = static_cast<int>(clip.desc.frame_count) * 10;
    auto previous = breed.pose(clip, 0.0F);
    for (int i = 1; i <= samples; ++i) {
      float const phase = static_cast<float>(i) / static_cast<float>(samples);
      auto const pose = breed.pose(clip, phase);
      ASSERT_LT(largest_move(previous, pose), 0.03F) << "at phase " << phase;
      previous = pose;
    }
  });
}

TEST(WildlifeRigIntegrity, APlantedFootMovesBackAtTheSpeedOfTheGround) {
  using namespace Render::Wildlife;
  for_every_clip([](const Breed&, const Clip& clip) {
    if (clip.gait == nullptr) {
      return;
    }
    const Gait& gait = *clip.gait;
    float const step = gait.stance * 0.2F;
    for (float phase = step; phase + step < gait.stance; phase += step) {
      float const travelled =
          foot_at(gait, phase).shift.z() - foot_at(gait, phase + step).shift.z();
      EXPECT_NEAR(travelled, step * gait_advance(gait), 0.004F) << phase;
      EXPECT_NEAR(foot_at(gait, phase).shift.y(), 0.0F, 1.0e-4F) << phase;
    }
  });
}

TEST(WildlifeRigIntegrity, SwingMeetsStanceWithoutAStopOrVelocitySnap) {
  using namespace Render::Wildlife;
  constexpr float k_step = 0.0002F;
  for_every_clip([](const Breed&, const Clip& clip) {
    if (clip.gait == nullptr) {
      return;
    }
    auto const at = [&](float phase) {
      return foot_at(*clip.gait, phase - std::floor(phase)).shift;
    };
    for (float const boundary : {0.0F, clip.gait->stance}) {
      auto const incoming = (at(boundary) - at(boundary - k_step)) / k_step;
      auto const outgoing = (at(boundary + k_step) - at(boundary)) / k_step;
      EXPECT_LT((incoming - outgoing).length(), 0.10F) << boundary;
      EXPECT_LT(incoming.z(), -0.2F) << boundary;
    }
  });
}
