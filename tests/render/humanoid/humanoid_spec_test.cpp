

#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <limits>
#include <span>
#include <string_view>
#include <utility>

#include "animation/locomotion_manifest.h"
#include "animation/rig/humanoid_proportions.h"
#include "render/creature/gpu/rigged_mesh_bake.h"
#include "render/creature/humanoid/asset/humanoid_beard_mesh.h"
#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/runtime/skeleton_evaluator.h"
#include "render/creature/pipeline/unit_visual_spec.h"
#include "render/creature/primitive_geometry.h"
#include "render/creature/spec.h"
#include "render/frame/submitter.h"
#include "render/geom/garment_shell.h"

namespace {

using Render::Creature::CreatureLOD;
using Render::Creature::CreatureSpec;
using Render::Creature::PrimitiveInstance;
using Render::GL::ISubmitter;
using Render::Humanoid::humanoid_creature_spec;
using Render::Humanoid::HumanoidBone;
using Render::Humanoid::k_bone_count;
using Render::Humanoid::skeleton_humanoid_creature_spec;

class NullSubmitter : public ISubmitter {
public:
  std::size_t mesh_calls{0};
  std::size_t part_calls{0};

  void mesh(Render::GL::Mesh*,
            const QMatrix4x4&,
            const QVector3D&,
            Render::GL::Texture*,
            float,
            int) override {
    ++mesh_calls;
  }
  void part(Render::GL::Mesh*,
            Render::GL::Material*,
            const QMatrix4x4&,
            const QVector3D&,
            Render::GL::Texture*,
            float,
            int) override {
    ++part_calls;
  }
  void cylinder(
      const QVector3D&, const QVector3D&, float, const QVector3D&, float) override {}
  void ground_marker(const Render::GL::GroundMarkerCmd&) override {}
  void grid(const QMatrix4x4&, const QVector3D&, float, float, float) override {}
  void selection_smoke(const QMatrix4x4&, const QVector3D&, float) override {}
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

} // namespace

TEST(HumanoidSpecTest, SpeciesNameIsPopulated) {
  CreatureSpec const& s = humanoid_creature_spec();
  EXPECT_EQ(s.species_name, "humanoid");
}

TEST(HumanoidSpecTest, TopologyBoneCountMatchesEnum) {
  CreatureSpec const& s = humanoid_creature_spec();
  EXPECT_EQ(s.topology.bones.size(), k_bone_count);
  EXPECT_EQ(s.topology.bones.size(), static_cast<std::size_t>(HumanoidBone::Count));
}

TEST(HumanoidSpecTest, TopologyValidatesAsGenericSkeleton) {
  CreatureSpec const& s = humanoid_creature_spec();
  EXPECT_TRUE(Render::Creature::validate_topology(s.topology));
}

TEST(HumanoidSpecTest, ParentIndexIsAlwaysLessThanChild) {
  CreatureSpec const& s = humanoid_creature_spec();
  for (std::size_t i = 0; i < s.topology.bones.size(); ++i) {
    auto const parent = s.topology.bones[i].parent;
    if (parent == Render::Creature::k_invalid_bone) {
      continue;
    }
    EXPECT_LT(static_cast<std::size_t>(parent), i)
        << "bone " << i << " has out-of-order parent " << parent;
  }
}

TEST(HumanoidSpecTest, RootHasNoParent) {
  CreatureSpec const& s = humanoid_creature_spec();
  ASSERT_FALSE(s.topology.bones.empty());
  EXPECT_EQ(s.topology.bones[0].parent, Render::Creature::k_invalid_bone);
}

TEST(HumanoidSpecTest, FindBoneByNameAgreesWithEnumIndex) {
  CreatureSpec const& s = humanoid_creature_spec();
  auto check = [&](HumanoidBone expected, const char* name) {
    auto idx = Render::Creature::find_bone(s.topology, name);
    ASSERT_NE(idx, Render::Creature::k_invalid_bone) << "no bone named " << name;
    EXPECT_EQ(idx, static_cast<std::uint16_t>(expected)) << "mismatch for " << name;
  };
  check(HumanoidBone::Root, "Root");
  check(HumanoidBone::Pelvis, "Pelvis");
  check(HumanoidBone::Head, "Head");
  check(HumanoidBone::HandL, "HandL");
  check(HumanoidBone::HandR, "HandR");
  check(HumanoidBone::FootL, "FootL");
  check(HumanoidBone::FootR, "FootR");
}

TEST(HumanoidSpecTest, SocketsResolveToValidBones) {
  CreatureSpec const& s = humanoid_creature_spec();
  for (auto const& sock : s.topology.sockets) {
    EXPECT_LT(sock.bone, s.topology.bones.size())
        << "socket " << sock.name << " references out-of-range bone";
  }
}

TEST(HumanoidSpecTest, ValidateSpecAcceptsEmptyLodGraphs) {
  CreatureSpec const& s = humanoid_creature_spec();
  EXPECT_TRUE(Render::Creature::validate_creature_spec(s));
}

TEST(HumanoidSpecTest, BillboardLodProducesNoDraws) {
  CreatureSpec const& s = humanoid_creature_spec();

  std::array<QMatrix4x4, k_bone_count> palette;
  std::span<const QMatrix4x4> const palette_view(palette);

  QMatrix4x4 const identity;
  NullSubmitter sub;
  auto stats = Render::Creature::submit_creature(
      s, palette_view, CreatureLOD::Culled, identity, sub);
  EXPECT_EQ(stats.submitted, 0U);
  EXPECT_EQ(stats.skipped_lod, 0U);
  EXPECT_EQ(stats.skipped_invalid, 0U);
  EXPECT_EQ(sub.mesh_calls, 0U);
  EXPECT_EQ(sub.part_calls, 0U);
}

TEST(HumanoidSpecTest, SpecReferenceIsStable) {

  auto const& a = humanoid_creature_spec();
  auto const& b = humanoid_creature_spec();
  EXPECT_EQ(&a, &b);
}

#include <vector>

#include "animation/rig/humanoid_proportions.h"
#include "render/creature/humanoid/runtime/humanoid_math.h"
#include "render/creature/part_graph.h"
#include "render/geom/mesh.h"
#include "render/geom/primitives.h"
#include "render/geom/transforms.h"

namespace {

using Render::Creature::CreatureLOD;
using Render::Creature::PrimitiveInstance;
using Render::GL::HumanoidPose;
using HP = Render::GL::HumanProportions;

class RecordingSubmitter : public Render::GL::ISubmitter {
public:
  struct PartCall {
    Render::GL::Mesh* mesh{nullptr};
    Render::GL::Material* material{nullptr};
    QMatrix4x4 model;
    QVector3D color;
    Render::GL::Texture* texture{nullptr};
    float alpha{1.0F};
    int material_id{0};
  };
  std::vector<PartCall> parts;
  std::size_t mesh_calls{0};

  void mesh(Render::GL::Mesh*,
            const QMatrix4x4&,
            const QVector3D&,
            Render::GL::Texture*,
            float,
            int) override {
    ++mesh_calls;
  }
  void part(Render::GL::Mesh* m,
            Render::GL::Material* mat,
            const QMatrix4x4& mdl,
            const QVector3D& c,
            Render::GL::Texture* t,
            float a,
            int mid) override {
    parts.push_back({m, mat, mdl, c, t, a, mid});
  }
  void cylinder(
      const QVector3D&, const QVector3D&, float, const QVector3D&, float) override {}
  void ground_marker(const Render::GL::GroundMarkerCmd&) override {}
  void grid(const QMatrix4x4&, const QVector3D&, float, float, float) override {}
  void selection_smoke(const QMatrix4x4&, const QVector3D&, float) override {}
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

auto make_upright_pose() -> HumanoidPose {
  HumanoidPose p{};
  p.pelvis_pos = QVector3D(0.0F, 1.0F, 0.0F);
  p.neck_base = QVector3D(0.0F, 1.5F, 0.0F);
  p.head_pos = QVector3D(0.0F, 1.8F, 0.0F);
  p.head_r = HP::HEAD_RADIUS;

  p.shoulder_l = QVector3D(-0.25F, 1.5F, 0.0F);
  p.shoulder_r = QVector3D(0.25F, 1.5F, 0.0F);
  p.elbow_l = QVector3D(-0.25F, 1.2F, 0.0F);
  p.elbow_r = QVector3D(0.25F, 1.2F, 0.0F);
  p.hand_l = QVector3D(-0.25F, 0.95F, 0.0F);
  p.hand_r = QVector3D(0.25F, 0.95F, 0.0F);

  p.knee_l = QVector3D(-0.15F, 0.5F, 0.0F);
  p.knee_r = QVector3D(0.15F, 0.5F, 0.0F);
  p.foot_l = QVector3D(-0.15F, 0.0F, 0.0F);
  p.foot_r = QVector3D(0.15F, 0.0F, 0.0F);
  return p;
}

auto find_primitive(std::span<const PrimitiveInstance> primitives,
                    std::string_view name) -> const PrimitiveInstance* {
  for (auto const& primitive : primitives) {
    if (!primitive.debug_name.empty() && primitive.debug_name == name) {
      return &primitive;
    }
  }
  return nullptr;
}

} // namespace

TEST(HumanoidSpecTest, MinimalLodDrawsAWholeBody) {
  CreatureSpec const& s = humanoid_creature_spec();
  HumanoidPose const pose = make_upright_pose();

  std::array<QMatrix4x4, k_bone_count> palette;
  Render::Humanoid::evaluate_skeleton(pose, QVector3D(1.0F, 0.0F, 0.0F), palette);
  std::span<const QMatrix4x4> const palette_view(palette);

  QMatrix4x4 const identity;
  RecordingSubmitter sub;
  auto stats = Render::Creature::submit_creature(
      s, palette_view, CreatureLOD::Minimal, identity, sub);

  EXPECT_EQ(stats.skipped_invalid, 0U);
  EXPECT_EQ(stats.submitted, s.lod_minimal.primitives.size());
  EXPECT_EQ(sub.parts.size(), s.lod_minimal.primitives.size());
  EXPECT_EQ(sub.mesh_calls, 0U);

  for (auto const* name : {"humanoid_full_cranium",
                           "humanoid_full_chest",
                           "humanoid_full_pelvis_block",
                           "humanoid_minimal_upper_arm_l",
                           "humanoid_minimal_upper_arm_r",
                           "humanoid_minimal_forearm_l",
                           "humanoid_minimal_forearm_r",
                           "humanoid_minimal_thigh_l",
                           "humanoid_minimal_thigh_r",
                           "humanoid_minimal_calf_l",
                           "humanoid_minimal_calf_r",
                           "humanoid_full_foot_l",
                           "humanoid_full_foot_r"}) {
    EXPECT_NE(find_primitive(s.lod_minimal.primitives, name), nullptr)
        << "minimal body is missing " << name;
  }
}

TEST(HumanoidSpecTest, MinimalLodIsCheaperThanTheFullBody) {
  CreatureSpec const& s = humanoid_creature_spec();

  EXPECT_LT(s.lod_minimal.primitives.size(), s.lod_full.primitives.size());

  auto const* chest = find_primitive(s.lod_minimal.primitives, "humanoid_full_chest");
  auto const* full_chest = find_primitive(s.lod_full.primitives, "humanoid_full_chest");
  ASSERT_NE(chest, nullptr);
  ASSERT_NE(full_chest, nullptr);
  auto* full_mesh =
      Render::Creature::primitive_unit_mesh(*full_chest, CreatureLOD::Full);
  auto* minimal_mesh =
      Render::Creature::primitive_unit_mesh(*chest, CreatureLOD::Minimal);
  ASSERT_NE(full_mesh, nullptr);
  ASSERT_NE(minimal_mesh, nullptr);
  EXPECT_NE(full_mesh, minimal_mesh);
  EXPECT_LT(minimal_mesh->get_indices().size(), full_mesh->get_indices().size());
}

TEST(HumanoidSpecTest, MinimalLodOtherLodsEmitNothing) {
  CreatureSpec const& s = humanoid_creature_spec();
  HumanoidPose const pose = make_upright_pose();

  std::array<QMatrix4x4, k_bone_count> palette;
  Render::Humanoid::evaluate_skeleton(pose, QVector3D(1.0F, 0.0F, 0.0F), palette);
  std::span<const QMatrix4x4> const palette_view(palette);

  QMatrix4x4 const identity;

  RecordingSubmitter sub;
  auto stats = Render::Creature::submit_creature(
      s, palette_view, CreatureLOD::Culled, identity, sub);
  EXPECT_EQ(stats.submitted, 0U);
  EXPECT_TRUE(sub.parts.empty());
}

TEST(HumanoidSpecTest, FullSpecPreservesShoulderWaistTaperAndHeadHierarchy) {
  auto const& spec = humanoid_creature_spec();

  auto const* chest = find_primitive(spec.lod_full.primitives, "humanoid_full_chest");
  auto const* pelvis =
      find_primitive(spec.lod_full.primitives, "humanoid_full_pelvis_block");
  auto const* neck = find_primitive(spec.lod_full.primitives, "humanoid_full_neck");
  auto const* cranium =
      find_primitive(spec.lod_full.primitives, "humanoid_full_cranium");

  ASSERT_NE(chest, nullptr);
  ASSERT_NE(chest->custom_mesh, nullptr);
  ASSERT_NE(pelvis, nullptr);
  ASSERT_NE(neck, nullptr);
  ASSERT_NE(cranium, nullptr);

  ASSERT_EQ(pelvis->shape, Render::Creature::PrimitiveShape::Mesh);
  ASSERT_NE(pelvis->custom_mesh, nullptr);
  float top = -std::numeric_limits<float>::max();
  for (auto const& vertex : pelvis->custom_mesh->get_vertices()) {
    top = std::max(top, vertex.position[1]);
  }
  float hips = 0.0F;
  float waist = 0.0F;
  for (auto const& vertex : pelvis->custom_mesh->get_vertices()) {
    float const half_width = std::abs(vertex.position[0]);
    hips = std::max(hips, half_width);
    if (vertex.position[1] >= top - 1.0e-4F) {
      waist = std::max(waist, half_width);
    }
  }
  float rib_width = 0.0F;
  float rib_depth = 0.0F;
  float belly_width = 0.0F;
  float belly_depth = 0.0F;
  for (auto const& v : chest->custom_mesh->get_vertices()) {
    auto const y = v.position[1];
    auto const x = std::abs(v.position[0]);
    auto const z = std::abs(v.position[2]);
    if (y > 0.30F) {
      rib_width = std::max(rib_width, x);
      rib_depth = std::max(rib_depth, z);
    } else if (y > 0.04F && y < 0.14F) {
      belly_width = std::max(belly_width, x);
      belly_depth = std::max(belly_depth, z);
    }
    EXPECT_NEAR(v.bone_weights[0] + v.bone_weights[1] + v.bone_weights[2], 1.0F, 1e-5F);
  }
  EXPECT_GT(belly_width, 0.0F);
  EXPECT_GT(rib_width, belly_width);
  EXPECT_GT(rib_width, waist);
  EXPECT_GT(hips, belly_width);
  EXPECT_GT(rib_depth, belly_depth);
  EXPECT_LT(neck->params.radius, cranium->params.half_extents.x());
}

TEST(HumanoidSpecTest, FullSpecKeepsArmsAndLegsTaperedTowardExtremities) {
  auto const& spec = humanoid_creature_spec();

  auto const* upper_arm_top =
      find_primitive(spec.lod_full.primitives, "humanoid_full_upper_arm_l_top");
  auto const* upper_arm_bot =
      find_primitive(spec.lod_full.primitives, "humanoid_full_upper_arm_l_bot");
  auto const* forearm_top =
      find_primitive(spec.lod_full.primitives, "humanoid_full_forearm_l_top");
  auto const* forearm_bot =
      find_primitive(spec.lod_full.primitives, "humanoid_full_forearm_l_bot");
  auto const* thigh_top =
      find_primitive(spec.lod_full.primitives, "humanoid_full_thigh_l_top");
  auto const* thigh_bot =
      find_primitive(spec.lod_full.primitives, "humanoid_full_thigh_l_bot");
  auto const* calf_top =
      find_primitive(spec.lod_full.primitives, "humanoid_full_calf_l_top");
  auto const* calf_bot =
      find_primitive(spec.lod_full.primitives, "humanoid_full_calf_l_bot");
  auto const* knee = find_primitive(spec.lod_full.primitives, "humanoid_full_knee_l");
  auto const* ankle = find_primitive(spec.lod_full.primitives, "humanoid_full_ankle_l");
  auto const* foot = find_primitive(spec.lod_full.primitives, "humanoid_full_foot_l");

  ASSERT_NE(upper_arm_top, nullptr);
  ASSERT_NE(upper_arm_bot, nullptr);
  ASSERT_NE(forearm_top, nullptr);
  ASSERT_NE(forearm_bot, nullptr);
  ASSERT_NE(thigh_top, nullptr);
  ASSERT_NE(thigh_bot, nullptr);
  ASSERT_NE(calf_top, nullptr);
  ASSERT_NE(calf_bot, nullptr);
  ASSERT_NE(knee, nullptr);
  ASSERT_NE(ankle, nullptr);
  ASSERT_NE(foot, nullptr);

  auto const distal_radius = [](const Render::Creature::PrimitiveInstance* prim) {
    return prim->params.tail_radius > 0.0F ? prim->params.tail_radius
                                           : prim->params.radius;
  };

  EXPECT_EQ(foot->shape, Render::Creature::PrimitiveShape::Mesh);

  for (auto const* segment : {upper_arm_top,
                              upper_arm_bot,
                              forearm_top,
                              forearm_bot,
                              thigh_top,
                              thigh_bot,
                              calf_top,
                              calf_bot}) {
    EXPECT_EQ(segment->shape, Render::Creature::PrimitiveShape::TaperedCylinder);
    EXPECT_GT(segment->params.tail_radius, 0.0F);
  }

  EXPECT_GT(upper_arm_top->params.radius, distal_radius(upper_arm_bot));
  EXPECT_GT(forearm_top->params.radius, distal_radius(forearm_bot));
  EXPECT_GT(thigh_top->params.radius, distal_radius(thigh_bot));
  EXPECT_GT(calf_top->params.radius, distal_radius(calf_bot));

  EXPECT_FLOAT_EQ(distal_radius(upper_arm_top), upper_arm_bot->params.radius);
  EXPECT_FLOAT_EQ(distal_radius(forearm_top), forearm_bot->params.radius);
  EXPECT_FLOAT_EQ(distal_radius(thigh_top), thigh_bot->params.radius);
  EXPECT_FLOAT_EQ(distal_radius(calf_top), calf_bot->params.radius);

  EXPECT_GT(distal_radius(upper_arm_bot), distal_radius(forearm_bot));
  EXPECT_GT(distal_radius(thigh_bot), distal_radius(calf_bot));
  EXPECT_GT(knee->params.radius, ankle->params.radius);
}

TEST(HumanoidSpecTest, ShoeSoleMatchesGaitContactsAtBothDetailLevels) {
  auto const& spec = humanoid_creature_spec();
  for (auto const* lod : {&spec.lod_full, &spec.lod_minimal}) {
    auto const* foot = find_primitive(lod->primitives, "humanoid_full_foot_l");
    ASSERT_NE(foot, nullptr);
    ASSERT_NE(foot->custom_mesh, nullptr);
    for (float const pitch : {-0.66F, -0.44F, 0.0F, 0.28F}) {
      float const height = Render::GL::HumanProportions::FOOT_Y_OFFSET_DEFAULT +
                           Animation::humanoid_foot_contact_lift(pitch);
      float lowest = std::numeric_limits<float>::max();
      for (auto const& v : foot->custom_mesh->get_vertices()) {
        lowest = std::min(lowest,
                          height + v.position[1] * std::cos(pitch) +
                              v.position[2] * std::sin(pitch));
      }
      EXPECT_NEAR(lowest, 0.0F, 0.005F);
    }
  }
}

TEST(HumanoidSpecTest, ShoeSoleAndCuffFollowTheCorrectBonesAtBothDetailLevels) {
  auto const& spec = humanoid_creature_spec();
  auto const bind = Render::Humanoid::humanoid_bind_palette();
  constexpr float u = static_cast<float>(Render::GL::GarmentDetail::Shoe);
  constexpr float sole = -Render::GL::HumanProportions::FOOT_Y_OFFSET_DEFAULT;
  for (auto const* lod : {&spec.lod_full, &spec.lod_minimal}) {
    for (bool left : {true, false}) {
      auto const* foot = find_primitive(
          lod->primitives, left ? "humanoid_full_foot_l" : "humanoid_full_foot_r");
      ASSERT_NE(foot, nullptr);
      ASSERT_NE(foot->custom_mesh, nullptr);
      EXPECT_EQ(foot->mesh_skinning, Render::Creature::MeshSkinning::Authored);
      auto const ankle = foot->params.anchor_bone;
      auto const shin =
          static_cast<std::size_t>(left ? HumanoidBone::KneeL : HumanoidBone::KneeR);
      auto const up = (bind[ankle].inverted() * bind[shin]).mapVector({0, -1, 0});
      int flexible = 0;
      int rim = 0;
      for (auto const& v : foot->custom_mesh->get_vertices()) {
        EXPECT_GE(v.tex_coord[0], u);
        EXPECT_LE(v.tex_coord[0], u + 1.0F);
        EXPECT_EQ(v.bone_indices[0], ankle);
        EXPECT_EQ(v.bone_indices[1], shin);
        EXPECT_NEAR(v.bone_weights[0] + v.bone_weights[1], 1.0F, 1e-5F);
        if (v.tex_coord[1] < 0.4F) {
          EXPECT_FLOAT_EQ(v.bone_weights[0], 1.0F);
          EXPECT_NEAR(v.tex_coord[1], (v.position[1] - sole) / (0.077F - sole), 1e-5F);
        } else if (v.tex_coord[1] > 0.99F) {
          ++rim;
          EXPECT_FLOAT_EQ(v.bone_weights[1], 1.0F);
          QVector3D const point{v.position[0], v.position[1], v.position[2]};
          EXPECT_NEAR(QVector3D::dotProduct(up, point), 0.077F, 1e-5F);
        } else if (v.bone_weights[0] > 0.0F && v.bone_weights[1] > 0.0F) {
          ++flexible;
        }
      }
      EXPECT_GT(flexible, 0);
      EXPECT_GT(rim, 0);
    }
  }
}

TEST(HumanoidSpecTest, TunicBorderClearsBothThighsInTheBindPose) {
  auto const& parts = humanoid_creature_spec().lod_full.primitives;
  auto const* hem = find_primitive(parts, "humanoid_full_pelvis_block");
  ASSERT_NE(hem, nullptr);
  ASSERT_NE(hem->custom_mesh, nullptr);
  auto const bind = Render::Humanoid::humanoid_bind_palette();
  for (auto hip : {HumanoidBone::HipL, HumanoidBone::HipR}) {
    auto const to_thigh =
        bind[static_cast<std::size_t>(hip)].inverted() * bind[hem->params.anchor_bone];
    int checked = 0;
    for (auto const& v : hem->custom_mesh->get_vertices()) {
      if (v.tex_coord[1] > 0.20F) {
        continue;
      }
      QVector3D const p =
          to_thigh.map(QVector3D(v.position[0], v.position[1], v.position[2]));
      EXPECT_GT(std::hypot(p.x(), p.z()), HP::UPPER_LEG_R * 1.12F);
      ++checked;
    }
    EXPECT_GT(checked, 0);
  }
}

TEST(HumanoidSpecTest, CurvedLimbSectionsMeetWithContinuousSurfaceNormals) {
  auto const& spec = humanoid_creature_spec();
  auto const bind = Render::Humanoid::humanoid_bind_palette();
  for (auto const& proximal : spec.lod_full.primitives) {
    if (proximal.shape != Render::Creature::PrimitiveShape::TaperedCylinder ||
        proximal.params.anchor_bone != proximal.params.tail_bone) {
      continue;
    }
    SCOPED_TRACE(proximal.debug_name);
    auto const distal =
        std::find_if(spec.lod_full.primitives.begin(),
                     spec.lod_full.primitives.end(),
                     [&](auto const& part) {
                       return part.shape == proximal.shape &&
                              part.params.anchor_bone == proximal.params.anchor_bone &&
                              part.params.tail_bone != proximal.params.tail_bone;
                     });
    ASSERT_NE(distal, spec.lod_full.primitives.end());
    ASSERT_NE(proximal.custom_mesh, nullptr);
    ASSERT_NE(distal->custom_mesh, nullptr);
    auto model = [&](auto const& part) {
      QMatrix4x4 matrix;
      EXPECT_TRUE(Render::Creature::primitive_unit_model(
          part, bind[part.params.anchor_bone], bind[part.params.tail_bone], matrix));
      return matrix;
    };
    auto const proximal_model = model(proximal);
    auto const distal_model = model(*distal);
    auto normal = [](auto const& matrix, auto const& vertex) {
      auto const m = matrix.normalMatrix();
      QVector3D result;
      for (int row = 0; row < 3; ++row) {
        result[row] = m(row, 0) * vertex.normal[0] + m(row, 1) * vertex.normal[1] +
                      m(row, 2) * vertex.normal[2];
      }
      return result.normalized();
    };
    auto position = [](auto const& matrix, auto const& vertex) {
      return matrix.map(
          QVector3D(vertex.position[0], vertex.position[1], vertex.position[2]));
    };
    for (auto const& a : proximal.custom_mesh->get_vertices()) {
      if (std::abs(a.position[1] - 0.5F) > 1.0e-5F) {
        continue;
      }
      bool matched = false;
      for (auto const& b : distal->custom_mesh->get_vertices()) {
        if (std::abs(b.position[1] + 0.5F) < 1.0e-5F &&
            (position(proximal_model, a) - position(distal_model, b)).length() <
                1.0e-5F) {
          EXPECT_GT(
              QVector3D::dotProduct(normal(proximal_model, a), normal(distal_model, b)),
              0.9999F);
          matched = true;
          break;
        }
      }
      EXPECT_TRUE(matched);
    }
    for (auto const* part : {&proximal, &*distal}) {
      auto const matrix = model(*part);
      auto const& vertices = part->custom_mesh->get_vertices();
      auto const& indices = part->custom_mesh->get_indices();
      for (std::size_t i = 0; i < indices.size(); i += 3) {
        auto const& a = vertices[indices[i]];
        auto const& b = vertices[indices[i + 1]];
        auto const& c = vertices[indices[i + 2]];
        auto const face =
            QVector3D::crossProduct(position(matrix, b) - position(matrix, a),
                                    position(matrix, c) - position(matrix, a));
        EXPECT_GT(QVector3D::dotProduct(face, normal(matrix, a)), 0.0F);
      }
    }
  }
}

TEST(HumanoidSpecTest, LimbSurfacesStayRigidWhenTheNextJointBendsOrTwists) {
  using namespace Render::Creature;
  auto const bind = Render::Humanoid::humanoid_bind_palette();
  constexpr std::array chains{
      std::pair{HumanoidBone::UpperArmL, HumanoidBone::ForearmL},
      std::pair{HumanoidBone::UpperArmR, HumanoidBone::ForearmR},
      std::pair{HumanoidBone::ForearmL, HumanoidBone::HandL},
      std::pair{HumanoidBone::ForearmR, HumanoidBone::HandR},
      std::pair{HumanoidBone::HipL, HumanoidBone::KneeL},
      std::pair{HumanoidBone::HipR, HumanoidBone::KneeR},
      std::pair{HumanoidBone::KneeL, HumanoidBone::FootL},
      std::pair{HumanoidBone::KneeR, HumanoidBone::FootR}};
  for (auto const* spec :
       {&humanoid_creature_spec(), &skeleton_humanoid_creature_spec()}) {
    for (auto const* graph : {&spec->lod_full, &spec->lod_minimal}) {
      auto const lod =
          graph == &spec->lod_full ? CreatureLOD::Full : CreatureLOD::Minimal;
      for (auto const [from, to] : chains) {
        auto const anchor = static_cast<BoneIndex>(from);
        auto const joint = static_cast<BoneIndex>(to);
        int checked = 0;
        for (auto const& part : graph->primitives) {
          if (part.params.anchor_bone != anchor ||
              (part.params.tail_bone != anchor && part.params.tail_bone != joint)) {
            continue;
          }
          SCOPED_TRACE(part.debug_name);
          PartGraph const isolated{std::span(&part, 1)};
          auto const baked = bake_rigged_mesh_cpu({&isolated, bind, {}, lod});
          ASSERT_FALSE(baked.vertices.empty());
          ++checked;

          QMatrix4x4 motion;
          motion.translate(0.2F, -0.1F, 0.3F);
          motion.rotate(38.0F, QVector3D(1.0F, 0.0F, 1.0F));
          for (auto const axis :
               {QVector3D(1.0F, 0.0F, 0.0F), bind[anchor].column(1).toVector3D()}) {
            std::array<QMatrix4x4, k_bone_count> skin;
            skin.fill(motion);
            auto const pivot = bind[joint].column(3).toVector3D();
            skin[joint].translate(pivot);
            skin[joint].rotate(110.0F, axis);
            skin[joint].translate(-pivot);
            float max_position_error = 0.0F;
            float max_normal_error = 0.0F;
            for (auto const& v : baked.vertices) {
              QVector3D const p(v.position_bone_local[0],
                                v.position_bone_local[1],
                                v.position_bone_local[2]);
              QVector3D const n(v.normal_bone_local[0],
                                v.normal_bone_local[1],
                                v.normal_bone_local[2]);
              QVector3D posed, normal;
              for (std::size_t i = 0; i < v.bone_indices.size(); ++i) {
                posed += skin[v.bone_indices[i]].map(p) * v.bone_weights[i];
                normal += skin[v.bone_indices[i]].mapVector(n) * v.bone_weights[i];
              }
              max_position_error =
                  std::max(max_position_error, (posed - motion.map(p)).length());
              max_normal_error =
                  std::max(max_normal_error, (normal - motion.mapVector(n)).length());
            }
            EXPECT_LT(max_position_error, 1.0e-5F);
            EXPECT_LT(max_normal_error, 1.0e-5F);
          }
        }
        EXPECT_GT(checked, 0) << "missing limb " << static_cast<int>(anchor);
      }
    }
  }
}

TEST(HumanoidSpecTest, SlingerHeadAndFaceKeepTheirFitAcrossLods) {
  using namespace Render::Humanoid;
  auto const* slinger = humanoid_creature_spec_for_body_variant(
      static_cast<std::uint8_t>(HumanoidBodyVariant::BalearicSlinger));
  ASSERT_NE(slinger, nullptr);
  auto const& base = humanoid_creature_spec();
  auto const* elbow = find_primitive(base.lod_full.primitives, "humanoid_full_elbow_l");
  ASSERT_NE(elbow, nullptr);
  std::uint8_t const skin_role = elbow->color_role;
  for (auto lod : {&CreatureSpec::lod_full, &CreatureSpec::lod_minimal}) {
    for (const auto& source : (base.*lod).primitives) {
      auto const* part = find_primitive((slinger->*lod).primitives, source.debug_name);
      ASSERT_NE(part, nullptr) << source.debug_name;
      std::string_view const name(source.debug_name);
      bool const shoulder = name.find("deltoid") != std::string_view::npos;
      bool const bare_arm =
          shoulder || name.find("upper_arm") != std::string_view::npos;
      bool const head =
          source.params.anchor_bone == static_cast<std::uint16_t>(HumanoidBone::Head);
      float const offset_scale = head ? k_slinger_head_scale : 1.0F;
      float const extent_scale =
          offset_scale * (shoulder ? k_slinger_shoulder_scale : 1.0F);
      EXPECT_EQ(part->params.half_extents, source.params.half_extents * extent_scale)
          << source.debug_name;
      EXPECT_EQ(part->params.head_offset, source.params.head_offset * offset_scale)
          << source.debug_name;
      // The sleeveless island tunic leaves shoulders and upper arms bare.
      EXPECT_EQ(part->color_role, bare_arm ? skin_role : source.color_role)
          << source.debug_name;
    }
  }
}

TEST(HumanoidSpecTest, SkeletonSpecReusesHumanoidTopologyWithBoneGraph) {
  auto const& base = humanoid_creature_spec();
  auto const& skeleton = skeleton_humanoid_creature_spec();

  EXPECT_EQ(skeleton.species_name, "skeleton_humanoid");
  EXPECT_EQ(skeleton.topology.bones.size(), base.topology.bones.size());
  EXPECT_TRUE(Render::Creature::validate_creature_spec(skeleton));
  EXPECT_GT(skeleton.lod_full.primitives.size(), base.lod_full.primitives.size());
  EXPECT_GT(skeleton.lod_minimal.primitives.size(), 8U);

  auto const* minimal_spine =
      find_primitive(skeleton.lod_minimal.primitives, "skeleton_minimal_spine");
  auto const* minimal_rib =
      find_primitive(skeleton.lod_minimal.primitives, "skeleton_minimal_rib_l_high");
  auto const* minimal_skull =
      find_primitive(skeleton.lod_minimal.primitives, "skeleton_minimal_skull");

  auto const* spine = find_primitive(skeleton.lod_full.primitives, "skeleton_spine");
  auto const* upper_spine =
      find_primitive(skeleton.lod_full.primitives, "skeleton_upper_spine");
  auto const* high_rib =
      find_primitive(skeleton.lod_full.primitives, "skeleton_rib_l_high");
  auto const* rib = find_primitive(skeleton.lod_full.primitives, "skeleton_rib_l_mid");
  auto const* low_rib =
      find_primitive(skeleton.lod_full.primitives, "skeleton_rib_l_floating");
  auto const* neck_base =
      find_primitive(skeleton.lod_full.primitives, "skeleton_neck_base");
  auto const* neck = find_primitive(skeleton.lod_full.primitives, "skeleton_neck");
  auto const* sternum =
      find_primitive(skeleton.lod_full.primitives, "skeleton_sternum");
  auto const* ribcage_blob =
      find_primitive(skeleton.lod_full.primitives, "skeleton_ribcage_front_l");
  auto const* sternum_blob =
      find_primitive(skeleton.lod_full.primitives, "skeleton_sternum_top");
  auto const* skull = find_primitive(skeleton.lod_full.primitives, "skeleton_skull");
  auto const* eye =
      find_primitive(skeleton.lod_full.primitives, "skeleton_eye_socket_l");
  auto const* nasal_cavity =
      find_primitive(skeleton.lod_full.primitives, "skeleton_nasal_cavity");
  auto const* cheek = find_primitive(skeleton.lod_full.primitives, "skeleton_cheek_l");
  auto const* thigh = find_primitive(skeleton.lod_full.primitives, "skeleton_thigh_l");

  ASSERT_NE(minimal_spine, nullptr);
  ASSERT_NE(minimal_rib, nullptr);
  ASSERT_NE(minimal_skull, nullptr);
  ASSERT_NE(spine, nullptr);
  ASSERT_NE(upper_spine, nullptr);
  ASSERT_NE(high_rib, nullptr);
  ASSERT_NE(rib, nullptr);
  ASSERT_NE(low_rib, nullptr);
  ASSERT_NE(neck_base, nullptr);
  ASSERT_NE(neck, nullptr);
  ASSERT_NE(sternum, nullptr);
  ASSERT_NE(skull, nullptr);
  ASSERT_NE(eye, nullptr);
  ASSERT_NE(nasal_cavity, nullptr);
  ASSERT_NE(cheek, nullptr);
  ASSERT_NE(thigh, nullptr);

  EXPECT_EQ(spine->params.anchor_bone,
            static_cast<std::uint16_t>(HumanoidBone::Pelvis));
  EXPECT_EQ(skeleton.topology.bones.size(), Render::Humanoid::k_bone_count);
  EXPECT_EQ(spine->params.tail_bone, static_cast<std::uint16_t>(HumanoidBone::Chest));
  EXPECT_EQ(upper_spine->params.tail_bone,
            static_cast<std::uint16_t>(HumanoidBone::Neck));
  EXPECT_GT(neck_base->params.radius, neck->params.radius);
  EXPECT_GT(neck_base->params.head_offset.y(), 0.0F);
  EXPECT_LT(neck->params.radius, upper_spine->params.radius);
  EXPECT_GT(std::abs(sternum->params.head_offset.y() - sternum->params.tail_offset.y()),
            std::abs(neck->params.head_offset.y() - neck->params.tail_offset.y()) *
                3.0F);
  EXPECT_GT(
      std::abs(high_rib->params.head_offset.y() - low_rib->params.head_offset.y()),
      0.28F);
  EXPECT_GT(std::abs(high_rib->params.tail_offset.x()), 0.19F);
  EXPECT_GT(std::abs(minimal_rib->params.tail_offset.x()), 0.19F);
  EXPECT_LT(sternum->params.tail_offset.y(), 0.0F);
  EXPECT_GT(std::abs(rib->params.tail_offset.x() - rib->params.head_offset.x()),
            std::abs(rib->params.tail_offset.y() - rib->params.head_offset.y()));
  EXPECT_EQ(ribcage_blob, nullptr);
  EXPECT_EQ(sternum_blob, nullptr);
  EXPECT_EQ(rib->shape, Render::Creature::PrimitiveShape::OrientedCylinder);
  EXPECT_EQ(minimal_rib->shape, Render::Creature::PrimitiveShape::OrientedCylinder);
  EXPECT_EQ(minimal_skull->shape, Render::Creature::PrimitiveShape::OrientedSphere);
  EXPECT_EQ(skull->shape, Render::Creature::PrimitiveShape::OrientedSphere);
  EXPECT_EQ(eye->color_role, Render::Humanoid::k_skeleton_cavity_role);
  EXPECT_EQ(nasal_cavity->color_role, Render::Humanoid::k_skeleton_cavity_role);
  EXPECT_EQ(cheek->color_role, Render::Humanoid::k_skeleton_bone_role);
  unsigned int sockets = 0;
  unsigned int embers = 0;
  for (auto const& part : skeleton.lod_full.primitives) {
    if (part.color_role == Render::Humanoid::k_skeleton_cavity_role) {
      ++sockets;
    } else if (part.color_role == Render::Humanoid::k_skeleton_ember_role) {
      ++embers;
    } else {
      EXPECT_EQ(part.color_role, Render::Humanoid::k_skeleton_bone_role)
          << part.debug_name;
    }
  }
  EXPECT_EQ(sockets, 4U);
  EXPECT_EQ(embers, 2U);
  for (auto const& part : skeleton.lod_minimal.primitives) {
    EXPECT_EQ(part.color_role, Render::Humanoid::k_skeleton_bone_role)
        << part.debug_name;
  }
  EXPECT_LT(thigh->params.radius,
            find_primitive(base.lod_full.primitives, "humanoid_full_thigh_l_bot")
                ->params.radius);
}

TEST(HumanoidSpecTest, SkeletonProportionLayerSeatsSkullCloserToRibCage) {
  HumanoidPose pose = make_upright_pose();
  float const before = (pose.head_pos - pose.neck_base).length();
  Render::Humanoid::apply_skeleton_proportion_pose(pose);

  float const after = (pose.head_pos - pose.neck_base).length();
  EXPECT_NEAR(after, before * 0.70F, 0.0001F);
  EXPECT_LT(after, before - 0.08F);
}

TEST(HumanoidSpecTest, MinimalLodSpansHeadToFootInUprightPose) {
  CreatureSpec const& s = humanoid_creature_spec();
  HumanoidPose const pose = make_upright_pose();

  std::array<QMatrix4x4, k_bone_count> palette;
  Render::Humanoid::evaluate_skeleton(pose, QVector3D(1.0F, 0.0F, 0.0F), palette);
  std::span<const QMatrix4x4> const palette_view(palette);

  QMatrix4x4 const identity;
  RecordingSubmitter sub;
  Render::Creature::submit_creature(
      s, palette_view, CreatureLOD::Minimal, identity, sub);
  ASSERT_FALSE(sub.parts.empty());

  float lowest = std::numeric_limits<float>::max();
  float highest = std::numeric_limits<float>::lowest();
  float leftmost = std::numeric_limits<float>::max();
  float rightmost = std::numeric_limits<float>::lowest();
  for (auto const& part : sub.parts) {
    for (float const y : {0.5F, -0.5F}) {
      QVector3D const endpoint = part.model.map(QVector3D(0.0F, y, 0.0F));
      lowest = std::min(lowest, endpoint.y());
      highest = std::max(highest, endpoint.y());
      leftmost = std::min(leftmost, endpoint.x());
      rightmost = std::max(rightmost, endpoint.x());
    }
  }

  EXPECT_LE(lowest, pose.foot_l.y() + 0.05F);
  EXPECT_GE(highest, pose.head_pos.y() - 0.05F);
  EXPECT_LE(leftmost, pose.hand_l.x() + 0.05F);
  EXPECT_GE(rightmost, pose.hand_r.x() - 0.05F);
}

TEST(HumanoidSpecTest, MinimalLodRespectsWorldFromUnit) {

  CreatureSpec const& s = humanoid_creature_spec();
  HumanoidPose const pose = make_upright_pose();

  std::array<QMatrix4x4, k_bone_count> palette;
  Render::Humanoid::evaluate_skeleton(pose, QVector3D(1.0F, 0.0F, 0.0F), palette);
  std::span<const QMatrix4x4> const palette_view(palette);

  RecordingSubmitter base_sub;
  QMatrix4x4 const identity;
  Render::Creature::submit_creature(
      s, palette_view, CreatureLOD::Minimal, identity, base_sub);
  ASSERT_FALSE(base_sub.parts.empty());

  QMatrix4x4 world;
  world.translate(10.0F, 0.0F, 0.0F);
  RecordingSubmitter moved_sub;
  Render::Creature::submit_creature(
      s, palette_view, CreatureLOD::Minimal, world, moved_sub);
  ASSERT_EQ(moved_sub.parts.size(), base_sub.parts.size());

  for (std::size_t i = 0; i < base_sub.parts.size(); ++i) {
    for (float const y : {0.5F, -0.5F}) {
      QVector3D const base = base_sub.parts[i].model.map(QVector3D(0.0F, y, 0.0F));
      QVector3D const moved = moved_sub.parts[i].model.map(QVector3D(0.0F, y, 0.0F));
      EXPECT_NEAR(moved.x() - base.x(), 10.0F, 1.0e-4F);
      EXPECT_NEAR(moved.y() - base.y(), 0.0F, 1.0e-4F);
      EXPECT_NEAR(moved.z() - base.z(), 0.0F, 1.0e-4F);
    }
  }
}

TEST(HumanoidSpecTest, DetailedHandsSurroundTheGripAndMirrorAcrossTheBody) {
  using Render::Humanoid::skeleton_humanoid_creature_spec;
  for (auto const* spec :
       {&humanoid_creature_spec(), &skeleton_humanoid_creature_spec()}) {
    auto const parts = spec->lod_full.primitives;
    bool const living = spec == &humanoid_creature_spec();
    auto const* left =
        find_primitive(parts, living ? "humanoid_full_hand_l" : "skeleton_hand_l");
    auto const* right =
        find_primitive(parts, living ? "humanoid_full_hand_r" : "skeleton_hand_r");
    ASSERT_NE(left, nullptr);
    ASSERT_NE(right, nullptr);
    ASSERT_NE(left->custom_mesh, nullptr);
    ASSERT_NE(right->custom_mesh, nullptr);
    auto const& a = left->custom_mesh->get_vertices();
    auto const& b = right->custom_mesh->get_vertices();
    ASSERT_EQ(a.size(), b.size());
    ASSERT_FALSE(a.empty());
    EXPECT_LT(left->custom_mesh->get_indices().size(), 1500U);
    std::array<bool, 4> quadrants{};
    for (std::size_t i = 0; i < a.size(); ++i) {
      auto const& p = a[i].position;
      EXPECT_NEAR(p[0], -b[i].position[0], 1.e-6F);
      EXPECT_NEAR(p[1], b[i].position[1], 1.e-6F);
      EXPECT_NEAR(p[2], b[i].position[2], 1.e-6F);
      auto const& n = a[i].normal;
      EXPECT_NEAR(QVector3D(n[0], n[1], n[2]).length(), 1.0F, 1.e-5F);
      if (std::abs(p[0]) > 0.25F && std::abs(p[2]) > 0.25F) {
        quadrants[(p[0] > 0.0F ? 1U : 0U) + (p[2] > 0.0F ? 2U : 0U)] = true;
      }
    }
    EXPECT_TRUE(
        std::all_of(quadrants.begin(), quadrants.end(), [](bool b) { return b; }));
  }
}

TEST(HumanoidSpecTest, FullBodyCarriesABakedFaceOnTheCraniumFront) {
  CreatureSpec const& spec = humanoid_creature_spec();
  auto const* face = find_primitive(spec.lod_full.primitives, "humanoid_full_face");
  auto const* cranium =
      find_primitive(spec.lod_full.primitives, "humanoid_full_cranium");
  ASSERT_NE(face, nullptr);
  ASSERT_NE(cranium, nullptr);
  EXPECT_EQ(find_primitive(spec.lod_minimal.primitives, "humanoid_full_face"), nullptr);
  ASSERT_EQ(face->shape, Render::Creature::PrimitiveShape::Mesh);
  ASSERT_NE(face->custom_mesh, nullptr);
  EXPECT_EQ(face->params.anchor_bone, static_cast<std::uint16_t>(HumanoidBone::Head));

  auto const* jaw = find_primitive(spec.lod_full.primitives, "humanoid_full_jaw");
  ASSERT_NE(jaw, nullptr);
  auto shell_radius = [](const Render::Creature::PrimitiveInstance& shell,
                         const std::array<float, 3>& position) {
    QVector3D const centre = shell.params.head_offset;
    QVector3D const radii = shell.params.half_extents * 2.0F;
    QVector3D const d(
        position[0] - centre.x(), position[1] - centre.y(), position[2] - centre.z());
    return std::sqrt((d.x() * d.x()) / (radii.x() * radii.x()) +
                     (d.y() * d.y()) / (radii.y() * radii.y()) +
                     (d.z() * d.z()) / (radii.z() * radii.z()));
  };
  auto const& vertices = face->custom_mesh->get_vertices();
  ASSERT_FALSE(vertices.empty());
  bool mouth_on_jaw = false;
  for (auto const& v : vertices) {

    float const on_cranium = shell_radius(*cranium, v.position);
    float const on_jaw = shell_radius(*jaw, v.position);
    float const r = on_cranium < 1.03F ? on_cranium : on_jaw;
    mouth_on_jaw = mouth_on_jaw || on_cranium >= 1.03F;
    EXPECT_GE(on_cranium, 1.0F);
    EXPECT_GE(on_jaw, 1.0F);
    EXPECT_GT(r, 1.0F);
    EXPECT_LT(r, 1.03F);
    EXPECT_GT(v.position[2], 0.0F);
    EXPECT_TRUE(v.color_role == 2U || v.color_role == 8U);
    EXPECT_EQ(v.bone_indices[0], static_cast<std::uint8_t>(HumanoidBone::Head));
    EXPECT_FLOAT_EQ(v.bone_weights[0], 1.0F);
  }
  EXPECT_TRUE(mouth_on_jaw) << "the mouth is drawn on the jaw, where it can be seen";

  auto const& indices = face->custom_mesh->get_indices();
  ASSERT_EQ(indices.size() % 3U, 0U);
  for (std::size_t i = 0; i < indices.size(); i += 3) {
    auto pos = [&](unsigned int k) {
      auto const& p = vertices[k].position;
      return QVector3D(p[0], p[1], p[2]);
    };
    QVector3D const n = QVector3D::crossProduct(pos(indices[i + 1]) - pos(indices[i]),
                                                pos(indices[i + 2]) - pos(indices[i]));
    EXPECT_GT(n.z(), 0.0F) << "triangle " << i / 3 << " faces into the head";
  }
}

TEST(HumanoidSpecTest, NoFullBodyHeadPartIsBuriedInsideTheCranium) {
  CreatureSpec const& spec = humanoid_creature_spec();
  auto const* cranium =
      find_primitive(spec.lod_full.primitives, "humanoid_full_cranium");
  ASSERT_NE(cranium, nullptr);
  QVector3D const centre = cranium->params.head_offset;
  QVector3D const radii = cranium->params.half_extents * 2.0F;
  auto outside = [&](const QVector3D& p) {
    QVector3D const d = p - centre;
    return (d.x() * d.x()) / (radii.x() * radii.x()) +
               (d.y() * d.y()) / (radii.y() * radii.y()) +
               (d.z() * d.z()) / (radii.z() * radii.z()) >
           1.0F;
  };
  for (auto const& part : spec.lod_full.primitives) {
    if (&part == cranium ||
        part.params.anchor_bone != static_cast<std::uint16_t>(HumanoidBone::Head) ||
        part.shape != Render::Creature::PrimitiveShape::OrientedSphere) {
      continue;
    }
    QVector3D const r = part.params.half_extents * 2.0F;
    bool visible = false;
    for (int i = 0; i < 64 && !visible; ++i) {
      for (int j = 0; j <= 16 && !visible; ++j) {
        float const az = 6.2831853F * static_cast<float>(i) / 64.0F;
        float const el = -1.5707963F + (3.1415927F * static_cast<float>(j) / 16.0F);
        visible = outside(part.params.head_offset +
                          QVector3D(r.x() * std::cos(el) * std::sin(az),
                                    r.y() * std::sin(el),
                                    r.z() * std::cos(el) * std::cos(az)));
      }
    }
    EXPECT_TRUE(visible) << part.debug_name << " is drawn entirely inside the cranium";
  }
}
