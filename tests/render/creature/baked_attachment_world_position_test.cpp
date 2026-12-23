

#include <QMatrix4x4>
#include <QVector3D>
#include <QVector4D>

#include <algorithm>
#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <limits>

#include "animation/rig/humanoid_proportions.h"
#include "render/cache/static_attachment_spec.h"
#include "render/creature/gpu/rigged_mesh_bake.h"
#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/humanoid_types.h"
#include "render/equipment/armor/cloak_renderer.h"
#include "render/equipment/armor/roman_greaves.h"
#include "render/equipment/armor/roman_shoulder_cover.h"
#include "render/equipment/armor/shoulder_cover_archetype.h"
#include "render/equipment/equipment_submit.h"
#include "render/equipment/helmets/carthage_heavy_helmet.h"
#include "render/equipment/helmets/carthage_light_helmet.h"
#include "render/equipment/helmets/headwrap.h"
#include "render/equipment/helmets/roman_heavy_helmet.h"
#include "render/equipment/helmets/roman_light_helmet.h"
#include "render/equipment/humanoid_attachment_archetype.h"
#include "render/equipment/weapons/bow_renderer.h"
#include "render/equipment/weapons/roman_scutum.h"
#include "render/equipment/weapons/shield_carthage.h"
#include "render/equipment/weapons/shield_renderer.h"
#include "render/equipment/weapons/sword_renderer.h"
#include "render/frame/render_archetype.h"
#include "render/geom/primitives.h"

namespace {

struct AABB {
  QVector3D mn{std::numeric_limits<float>::infinity(),
               std::numeric_limits<float>::infinity(),
               std::numeric_limits<float>::infinity()};
  QVector3D mx{-std::numeric_limits<float>::infinity(),
               -std::numeric_limits<float>::infinity(),
               -std::numeric_limits<float>::infinity()};

  void include(const QVector3D& p) {
    mn.setX(std::min(mn.x(), p.x()));
    mn.setY(std::min(mn.y(), p.y()));
    mn.setZ(std::min(mn.z(), p.z()));
    mx.setX(std::max(mx.x(), p.x()));
    mx.setY(std::max(mx.y(), p.y()));
    mx.setZ(std::max(mx.z(), p.z()));
  }
  [[nodiscard]] auto valid() const noexcept -> bool {
    return mx.x() >= mn.x() && mx.y() >= mn.y() && mx.z() >= mn.z();
  }
  [[nodiscard]] auto extents() const noexcept -> QVector3D { return mx - mn; }
};

auto bone_matrix_from_frame(const Render::GL::AttachmentFrame& f) -> QMatrix4x4 {

  QMatrix4x4 m;
  m.setColumn(0, QVector4D(f.right, 0.0F));
  m.setColumn(1, QVector4D(f.up, 0.0F));
  m.setColumn(2, QVector4D(f.forward, 0.0F));
  m.setColumn(3, QVector4D(f.origin, 1.0F));
  return m;
}

auto legacy_archetype_aabb(const Render::GL::EquipmentBatch& batch) -> AABB {
  AABB box;
  for (const auto& prim : batch.archetypes) {
    if (prim.archetype == nullptr) {
      continue;
    }
    const auto& slice = prim.archetype->lods[0];
    for (const auto& draw : slice.draws) {
      const auto* mesh = draw.mesh;
      if (mesh == nullptr) {
        continue;
      }
      const QMatrix4x4 world = prim.world * draw.local_model;
      for (const auto& v : mesh->get_vertices()) {
        const QVector3D p{v.position[0], v.position[1], v.position[2]};
        box.include(world.map(p));
      }
    }
  }
  return box;
}

auto baked_aabb(const Render::Creature::BakedRiggedMeshCpu& baked) -> AABB {
  AABB box;
  for (const auto& v : baked.vertices) {
    box.include(QVector3D(
        v.position_bone_local[0], v.position_bone_local[1], v.position_bone_local[2]));
  }
  return box;
}

auto baked_skinned_aabb(const Render::Creature::BakedRiggedMeshCpu& baked,
                        std::span<const Render::Creature::BoneWorldMatrix> bind_pose)
    -> AABB {
  AABB box;
  for (const auto& v : baked.vertices) {
    QVector3D pos{
        v.position_bone_local[0], v.position_bone_local[1], v.position_bone_local[2]};
    const auto bone = static_cast<std::size_t>(v.bone_indices[0]);
    if (bone < bind_pose.size()) {
      pos = bind_pose[bone].map(pos);
    }
    box.include(pos);
  }
  return box;
}

constexpr float k_bake_eps = 1e-3F + Render::GL::k_bake_chord_tolerance;

void expect_aabb_close(const AABB& a, const AABB& b, float eps) {
  ASSERT_TRUE(a.valid()) << "legacy AABB is empty";
  ASSERT_TRUE(b.valid()) << "baked AABB is empty";
  EXPECT_NEAR(a.mn.x(), b.mn.x(), eps);
  EXPECT_NEAR(a.mn.y(), b.mn.y(), eps);
  EXPECT_NEAR(a.mn.z(), b.mn.z(), eps);
  EXPECT_NEAR(a.mx.x(), b.mx.x(), eps);
  EXPECT_NEAR(a.mx.y(), b.mx.y(), eps);
  EXPECT_NEAR(a.mx.z(), b.mx.z(), eps);
}

auto make_test_head_frame() -> Render::GL::AttachmentFrame {
  Render::GL::AttachmentFrame f;
  f.origin = QVector3D(0.0F, 1.7F, 0.0F);
  f.right = QVector3D(1.0F, 0.0F, 0.0F);
  f.up = QVector3D(0.0F, 1.0F, 0.0F);
  f.forward = QVector3D(0.0F, 0.0F, 1.0F);
  f.radius = 0.16F;
  return f;
}

TEST(BakedAttachmentWorldPosition, CarthageLightHelmetMatchesLegacySubmit) {
  const auto frame = make_test_head_frame();
  const QMatrix4x4 bone_world = bone_matrix_from_frame(frame);

  Render::GL::DrawContext ctx;
  ctx.model = QMatrix4x4{};
  Render::GL::BodyFrames frames{};
  frames.head = frame;
  Render::GL::HumanoidPalette const palette{};
  Render::GL::HumanoidAnimationContext const anim{};

  Render::GL::EquipmentBatch legacy_batch;
  legacy_batch.reserve(0, 0, 8);
  Render::GL::CarthageLightHelmetRenderer::submit(
      Render::GL::CarthageLightHelmetConfig{},
      ctx,
      frames,
      palette,
      anim,
      legacy_batch);
  ASSERT_FALSE(legacy_batch.archetypes.empty())
      << "renderer must emit at least one archetype prim";

  const AABB legacy = legacy_archetype_aabb(legacy_batch);

  constexpr std::uint16_t k_head_bone = 0;
  constexpr std::uint8_t k_base_role = 0;
  const std::array<Render::Creature::StaticAttachmentSpec, 6> k_attachments{
      Render::GL::carthage_light_helmet_make_static_attachment(
          Render::GL::carthage_light_helmet_shell_archetype(),
          k_head_bone,
          k_base_role,
          bone_world),
      Render::GL::carthage_light_helmet_make_static_attachment(
          Render::GL::carthage_light_helmet_neck_guard_archetype(),
          k_head_bone,
          k_base_role,
          bone_world),
      Render::GL::carthage_light_helmet_make_static_attachment(
          Render::GL::carthage_light_helmet_cheek_guards_archetype(),
          k_head_bone,
          k_base_role,
          bone_world),
      Render::GL::carthage_light_helmet_make_static_attachment(
          Render::GL::carthage_light_helmet_nasal_guard_archetype(),
          k_head_bone,
          k_base_role,
          bone_world),
      Render::GL::carthage_light_helmet_make_static_attachment(
          Render::GL::carthage_light_helmet_crest_archetype(true),
          k_head_bone,
          k_base_role,
          bone_world),
      Render::GL::carthage_light_helmet_make_static_attachment(
          Render::GL::carthage_light_helmet_rivets_archetype(),
          k_head_bone,
          k_base_role,
          bone_world),
  };

  std::array<Render::Creature::BoneWorldMatrix, 1> bind{bone_world};

  Render::Creature::BakeInput input{};
  input.bind_pose = bind;
  input.attachments = k_attachments;
  const auto baked = Render::Creature::bake_rigged_mesh_cpu(input);
  ASSERT_FALSE(baked.vertices.empty());

  const AABB bake = baked_aabb(baked);

  expect_aabb_close(legacy, bake, k_bake_eps);
}

TEST(BakedAttachmentWorldPosition, CarthageHeavyHelmetMatchesLegacySubmit) {
  const auto frame = make_test_head_frame();
  const QMatrix4x4 bone_world = bone_matrix_from_frame(frame);

  Render::GL::DrawContext ctx;
  ctx.model = QMatrix4x4{};
  Render::GL::BodyFrames frames{};
  frames.head = frame;
  Render::GL::HumanoidPalette const palette{};
  Render::GL::HumanoidAnimationContext const anim{};

  Render::GL::EquipmentBatch legacy_batch;
  legacy_batch.reserve(0, 0, 8);
  Render::GL::CarthageHeavyHelmetRenderer::submit(
      Render::GL::CarthageHeavyHelmetConfig{},
      ctx,
      frames,
      palette,
      anim,
      legacy_batch);
  ASSERT_FALSE(legacy_batch.archetypes.empty())
      << "renderer must emit at least one archetype prim";

  const AABB legacy = legacy_archetype_aabb(legacy_batch);

  constexpr std::uint16_t k_head_bone = 0;
  constexpr std::uint8_t k_base_role = 0;
  const std::array<Render::Creature::StaticAttachmentSpec, 6> k_attachments{
      Render::GL::carthage_heavy_helmet_make_static_attachment(
          Render::GL::carthage_heavy_helmet_shell_archetype(),
          k_head_bone,
          k_base_role,
          bone_world),
      Render::GL::carthage_heavy_helmet_make_static_attachment(
          Render::GL::carthage_heavy_helmet_neck_guard_archetype(),
          k_head_bone,
          k_base_role,
          bone_world),
      Render::GL::carthage_heavy_helmet_make_static_attachment(
          Render::GL::carthage_heavy_helmet_cheek_guards_archetype(),
          k_head_bone,
          k_base_role,
          bone_world),
      Render::GL::carthage_heavy_helmet_make_static_attachment(
          Render::GL::carthage_heavy_helmet_face_plate_archetype(),
          k_head_bone,
          k_base_role,
          bone_world),
      Render::GL::carthage_heavy_helmet_make_static_attachment(
          Render::GL::carthage_heavy_helmet_crest_archetype(),
          k_head_bone,
          k_base_role,
          bone_world),
      Render::GL::carthage_heavy_helmet_make_static_attachment(
          Render::GL::carthage_heavy_helmet_rivets_archetype(),
          k_head_bone,
          k_base_role,
          bone_world),
  };

  std::array<Render::Creature::BoneWorldMatrix, 1> bind{bone_world};

  Render::Creature::BakeInput input{};
  input.bind_pose = bind;
  input.attachments = k_attachments;
  const auto baked = Render::Creature::bake_rigged_mesh_cpu(input);
  ASSERT_FALSE(baked.vertices.empty());

  const AABB bake = baked_aabb(baked);

  expect_aabb_close(legacy, bake, k_bake_eps);
}

TEST(BakedAttachmentWorldPosition, RomanHeavyHelmetMatchesLegacySubmit) {
  const auto frame = make_test_head_frame();
  const QMatrix4x4 bone_world = bone_matrix_from_frame(frame);

  Render::GL::DrawContext ctx;
  ctx.model = QMatrix4x4{};
  Render::GL::BodyFrames frames{};
  frames.head = frame;
  Render::GL::HumanoidPalette const palette{};
  Render::GL::HumanoidAnimationContext const anim{};

  Render::GL::EquipmentBatch legacy_batch;
  legacy_batch.reserve(0, 0, 2);
  Render::GL::RomanHeavyHelmetRenderer::submit(
      Render::GL::RomanHeavyHelmetConfig{}, ctx, frames, palette, anim, legacy_batch);
  ASSERT_FALSE(legacy_batch.archetypes.empty())
      << "renderer must emit at least one archetype prim";

  const AABB legacy = legacy_archetype_aabb(legacy_batch);

  constexpr std::uint16_t k_head_bone = 0;
  constexpr std::uint8_t k_base_role = 0;
  const std::array<Render::Creature::StaticAttachmentSpec, 1> k_attachments{
      Render::GL::roman_heavy_helmet_make_static_attachment(
          k_head_bone, k_base_role, bone_world),
  };

  std::array<Render::Creature::BoneWorldMatrix, 1> bind{bone_world};

  Render::Creature::BakeInput input{};
  input.bind_pose = bind;
  input.attachments = k_attachments;
  const auto baked = Render::Creature::bake_rigged_mesh_cpu(input);
  ASSERT_FALSE(baked.vertices.empty());

  const AABB bake = baked_aabb(baked);

  expect_aabb_close(legacy, bake, k_bake_eps);
}

TEST(BakedAttachmentWorldPosition, RomanLightHelmetMatchesLegacySubmit) {
  const auto frame = make_test_head_frame();
  const QMatrix4x4 bone_world = bone_matrix_from_frame(frame);

  Render::GL::DrawContext ctx;
  ctx.model = QMatrix4x4{};
  Render::GL::BodyFrames frames{};
  frames.head = frame;
  Render::GL::HumanoidPalette const palette{};
  Render::GL::HumanoidAnimationContext const anim{};

  Render::GL::EquipmentBatch legacy_batch;
  legacy_batch.reserve(0, 0, 2);
  Render::GL::RomanLightHelmetRenderer::submit(
      Render::GL::RomanLightHelmetConfig{}, ctx, frames, palette, anim, legacy_batch);
  ASSERT_FALSE(legacy_batch.archetypes.empty())
      << "renderer must emit at least one archetype prim";

  const AABB legacy = legacy_archetype_aabb(legacy_batch);

  constexpr std::uint16_t k_head_bone = 0;
  constexpr std::uint8_t k_base_role = 0;
  const std::array<Render::Creature::StaticAttachmentSpec, 1> k_attachments{
      Render::GL::roman_light_helmet_make_static_attachment(
          k_head_bone, k_base_role, bone_world),
  };

  std::array<Render::Creature::BoneWorldMatrix, 1> bind{bone_world};

  Render::Creature::BakeInput input{};
  input.bind_pose = bind;
  input.attachments = k_attachments;
  const auto baked = Render::Creature::bake_rigged_mesh_cpu(input);
  ASSERT_FALSE(baked.vertices.empty());

  const AABB bake = baked_aabb(baked);

  expect_aabb_close(legacy, bake, k_bake_eps);
}

TEST(BakedAttachmentWorldPosition, HeadwrapMatchesLegacySubmit) {
  const auto frame = make_test_head_frame();
  const QMatrix4x4 bone_world = bone_matrix_from_frame(frame);

  Render::GL::DrawContext ctx;
  ctx.model = QMatrix4x4{};
  Render::GL::BodyFrames frames{};
  frames.head = frame;
  Render::GL::HumanoidPalette const palette{};
  Render::GL::HumanoidAnimationContext const anim{};

  Render::GL::EquipmentBatch legacy_batch;
  legacy_batch.reserve(0, 0, 4);
  Render::GL::HeadwrapRenderer::submit(
      Render::GL::HeadwrapConfig{}, ctx, frames, palette, anim, legacy_batch);
  ASSERT_FALSE(legacy_batch.archetypes.empty())
      << "renderer must emit at least one archetype prim";

  const AABB legacy = legacy_archetype_aabb(legacy_batch);

  constexpr std::uint16_t k_head_bone = 0;
  constexpr std::uint8_t k_base_role = 0;
  const std::array<Render::Creature::StaticAttachmentSpec, 1> k_attachments{
      Render::GL::headwrap_make_static_attachment(k_head_bone, k_base_role, bone_world),
  };

  std::array<Render::Creature::BoneWorldMatrix, 1> bind{bone_world};

  Render::Creature::BakeInput input{};
  input.bind_pose = bind;
  input.attachments = k_attachments;
  const auto baked = Render::Creature::bake_rigged_mesh_cpu(input);
  ASSERT_FALSE(baked.vertices.empty());

  const AABB bake = baked_aabb(baked);

  expect_aabb_close(legacy, bake, k_bake_eps);
}

TEST(BakedAttachmentWorldPosition, RomanGreavesMatchesLegacySubmit) {
  const auto& bind_frames = Render::Humanoid::humanoid_bind_body_frames();
  const auto shin_frame = bind_frames.shin_l;
  const QMatrix4x4 bone_world = bone_matrix_from_frame(shin_frame);

  Render::GL::DrawContext ctx;
  ctx.model = QMatrix4x4{};
  Render::GL::BodyFrames frames{};
  frames.shin_l = shin_frame;
  Render::GL::AttachmentFrame empty_shin{};
  empty_shin.radius = 0.0F;
  frames.shin_r = empty_shin;
  Render::GL::HumanoidPalette const palette{};
  Render::GL::HumanoidAnimationContext const anim{};

  Render::GL::EquipmentBatch legacy_batch;
  legacy_batch.reserve(0, 0, 4);
  Render::GL::RomanGreavesRenderer::submit(
      Render::GL::RomanGreavesConfig{}, ctx, frames, palette, anim, legacy_batch);
  ASSERT_FALSE(legacy_batch.archetypes.empty())
      << "renderer must emit at least one archetype prim";
  const AABB legacy = legacy_archetype_aabb(legacy_batch);

  constexpr std::uint16_t k_bone = 0;
  constexpr std::uint8_t k_base_role = 0;
  const std::array<Render::Creature::StaticAttachmentSpec, 1> k_attachments{
      Render::GL::roman_greaves_make_static_attachment(k_bone, k_base_role, bone_world),
  };
  std::array<Render::Creature::BoneWorldMatrix, 1> bind{bone_world};

  Render::Creature::BakeInput input{};
  input.bind_pose = bind;
  input.attachments = k_attachments;
  const auto baked = Render::Creature::bake_rigged_mesh_cpu(input);
  ASSERT_FALSE(baked.vertices.empty());

  const AABB bake = baked_aabb(baked);
  expect_aabb_close(legacy, bake, k_bake_eps);
}

TEST(BakedAttachmentWorldPosition, RomanShoulderCoverMatchesLegacySubmit) {
  const auto& bind_frames = Render::Humanoid::humanoid_bind_body_frames();
  const QMatrix4x4 bone_world =
      Render::GL::make_shoulder_cover_transform(QMatrix4x4{},
                                                bind_frames.shoulder_l.origin,
                                                -bind_frames.torso.right,
                                                bind_frames.torso.up);

  Render::GL::DrawContext ctx;
  ctx.model = QMatrix4x4{};
  Render::GL::BodyFrames frames{};
  frames.torso = bind_frames.torso;
  frames.shoulder_l = bind_frames.shoulder_l;
  frames.shoulder_r = bind_frames.shoulder_r;
  Render::GL::HumanoidPalette const palette{};
  Render::GL::HumanoidAnimationContext const anim{};

  Render::GL::EquipmentBatch full_batch;
  full_batch.reserve(0, 0, 4);
  Render::GL::RomanShoulderCoverRenderer::submit(
      Render::GL::RomanShoulderCoverConfig{}, ctx, frames, palette, anim, full_batch);
  ASSERT_GE(full_batch.archetypes.size(), 1U);

  Render::GL::EquipmentBatch legacy_batch;
  legacy_batch.archetypes.push_back(full_batch.archetypes[0]);
  const AABB legacy = legacy_archetype_aabb(legacy_batch);

  constexpr std::uint16_t k_bone = 0;
  constexpr std::uint8_t k_base_role = 0;
  const std::array<Render::Creature::StaticAttachmentSpec, 1> k_attachments{
      Render::GL::roman_shoulder_cover_make_static_attachment(
          k_bone, k_base_role, bone_world),
  };
  std::array<Render::Creature::BoneWorldMatrix, 1> bind{bone_world};

  Render::Creature::BakeInput input{};
  input.bind_pose = bind;
  input.attachments = k_attachments;
  const auto baked = Render::Creature::bake_rigged_mesh_cpu(input);
  ASSERT_FALSE(baked.vertices.empty());

  const AABB bake = baked_aabb(baked);
  expect_aabb_close(legacy, bake, k_bake_eps);
}

TEST(BakedAttachmentWorldPosition, RomanCloakMatchesLegacySubmit) {
  const auto& bind_frames = Render::Humanoid::humanoid_bind_body_frames();
  const auto torso_frame = bind_frames.torso;
  const QMatrix4x4 bone_world = bone_matrix_from_frame(torso_frame);

  Render::GL::DrawContext ctx;
  ctx.model = QMatrix4x4{};
  Render::GL::BodyFrames frames{};
  frames.torso = torso_frame;
  frames.shoulder_l = bind_frames.shoulder_l;
  frames.shoulder_r = bind_frames.shoulder_r;
  Render::GL::HumanoidPalette const palette{};
  Render::GL::HumanoidAnimationContext const anim{};

  Render::GL::EquipmentBatch legacy_batch;
  legacy_batch.reserve(0, 0, 4);
  Render::GL::CloakRenderer::submit(Render::GL::CloakConfig{},
                                    Render::GL::CloakRenderer{}.meshes(),
                                    ctx,
                                    frames,
                                    palette,
                                    anim,
                                    legacy_batch);
  ASSERT_FALSE(legacy_batch.archetypes.empty())
      << "renderer must emit at least one archetype prim";
  const AABB legacy = legacy_archetype_aabb(legacy_batch);

  constexpr std::uint16_t k_bone = 0;
  constexpr std::uint8_t k_base_role = 0;
  const std::array<Render::Creature::StaticAttachmentSpec, 1> k_attachments{
      Render::GL::cloak_make_static_attachment(Render::GL::CloakConfig{},
                                               Render::GL::CloakRenderer{}.meshes(),
                                               k_bone,
                                               k_base_role),
  };
  std::array<Render::Creature::BoneWorldMatrix, 1> bind{bone_world};

  Render::Creature::BakeInput input{};
  input.bind_pose = bind;
  input.attachments = k_attachments;
  const auto baked = Render::Creature::bake_rigged_mesh_cpu(input);
  ASSERT_FALSE(baked.vertices.empty());

  const AABB bake = baked_aabb(baked);
  expect_aabb_close(legacy, bake, k_bake_eps);
}

TEST(BakedAttachmentWorldPosition, GenericShieldUsesShieldSocketPose) {
  const auto& bind_palette = Render::Humanoid::humanoid_bind_palette();

  Render::GL::ShieldRenderConfig shield_cfg;
  shield_cfg.shield_radius = 0.18F;
  shield_cfg.shield_aspect = 1.3F;

  Render::GL::DrawContext ctx;
  ctx.model = QMatrix4x4{};
  Render::GL::BodyFrames frames = Render::Humanoid::humanoid_bind_body_frames();
  frames.shield_l = Render::GL::AttachmentFrame{};
  Render::GL::HumanoidPalette const palette{};
  Render::GL::HumanoidAnimationContext const anim{};

  Render::GL::EquipmentBatch legacy_batch;
  legacy_batch.reserve(0, 0, 8);
  Render::GL::ShieldRenderer::submit(
      shield_cfg, ctx, frames, palette, anim, legacy_batch);
  ASSERT_FALSE(legacy_batch.archetypes.empty());
  const AABB legacy = legacy_archetype_aabb(legacy_batch);

  constexpr std::uint8_t k_base_role = 0;
  const std::array<Render::Creature::StaticAttachmentSpec, 1> k_attachments{
      Render::GL::shield_make_static_attachment(shield_cfg, k_base_role),
  };
  std::array<Render::Creature::BoneWorldMatrix, Render::Humanoid::k_bone_count> bind{};
  std::copy(bind_palette.begin(), bind_palette.end(), bind.begin());
  Render::Creature::BakeInput input{};
  input.bind_pose = bind;
  input.attachments = k_attachments;
  const auto baked = Render::Creature::bake_rigged_mesh_cpu(input);
  ASSERT_FALSE(baked.vertices.empty());

  const AABB bake = baked_aabb(baked);
  expect_aabb_close(legacy, bake, k_bake_eps);
}

TEST(BakedAttachmentWorldPosition, RomanScutumUsesShieldSocketPose) {
  const auto& bind_palette = Render::Humanoid::humanoid_bind_palette();

  Render::GL::DrawContext ctx;
  ctx.model = QMatrix4x4{};
  Render::GL::BodyFrames frames = Render::Humanoid::humanoid_bind_body_frames();
  frames.shield_l = Render::GL::AttachmentFrame{};
  Render::GL::HumanoidPalette const palette{};
  Render::GL::HumanoidAnimationContext const anim{};

  Render::GL::EquipmentBatch legacy_batch;
  legacy_batch.reserve(0, 0, 8);
  Render::GL::RomanScutumRenderer::submit({}, ctx, frames, palette, anim, legacy_batch);
  ASSERT_FALSE(legacy_batch.archetypes.empty());
  const AABB legacy = legacy_archetype_aabb(legacy_batch);

  constexpr std::uint8_t k_base_role = 0;
  const std::array<Render::Creature::StaticAttachmentSpec, 1> k_attachments{
      Render::GL::roman_scutum_make_static_attachment(k_base_role),
  };
  std::array<Render::Creature::BoneWorldMatrix, Render::Humanoid::k_bone_count> bind{};
  std::copy(bind_palette.begin(), bind_palette.end(), bind.begin());
  Render::Creature::BakeInput input{};
  input.bind_pose = bind;
  input.attachments = k_attachments;
  const auto baked = Render::Creature::bake_rigged_mesh_cpu(input);
  ASSERT_FALSE(baked.vertices.empty());

  const AABB bake = baked_aabb(baked);
  expect_aabb_close(legacy, bake, k_bake_eps);
}

TEST(BakedAttachmentWorldPosition, CarthageShieldUsesShieldSocketPose) {
  const auto& bind_palette = Render::Humanoid::humanoid_bind_palette();

  Render::GL::DrawContext ctx;
  ctx.model = QMatrix4x4{};
  Render::GL::BodyFrames frames = Render::Humanoid::humanoid_bind_body_frames();
  frames.shield_l = Render::GL::AttachmentFrame{};
  Render::GL::HumanoidPalette const palette{};
  Render::GL::HumanoidAnimationContext const anim{};

  Render::GL::EquipmentBatch legacy_batch;
  legacy_batch.reserve(0, 0, 8);
  Render::GL::CarthageShieldRenderer::submit(
      Render::GL::CarthageShieldConfig{}, ctx, frames, palette, anim, legacy_batch);
  ASSERT_FALSE(legacy_batch.archetypes.empty());
  const AABB legacy = legacy_archetype_aabb(legacy_batch);

  constexpr std::uint8_t k_base_role = 0;
  const std::array<Render::Creature::StaticAttachmentSpec, 1> k_attachments{
      Render::GL::carthage_shield_make_static_attachment(
          Render::GL::CarthageShieldConfig{}, k_base_role),
  };
  std::array<Render::Creature::BoneWorldMatrix, Render::Humanoid::k_bone_count> bind{};
  std::copy(bind_palette.begin(), bind_palette.end(), bind.begin());
  Render::Creature::BakeInput input{};
  input.bind_pose = bind;
  input.attachments = k_attachments;
  const auto baked = Render::Creature::bake_rigged_mesh_cpu(input);
  ASSERT_FALSE(baked.vertices.empty());

  const AABB bake = baked_aabb(baked);
  expect_aabb_close(legacy, bake, k_bake_eps);
}

TEST(BakedAttachmentWorldPosition, GenericSwordUsesGripSocketPose) {
  const auto& bind_palette = Render::Humanoid::humanoid_bind_palette();

  Render::GL::SwordRenderConfig sword_cfg;
  sword_cfg.sword_length = 0.80F;
  sword_cfg.sword_width = 0.060F;

  constexpr std::uint8_t k_base_role = 0;
  const std::array<Render::Creature::StaticAttachmentSpec, 1> k_attachments{
      Render::GL::sword_make_static_attachment(sword_cfg, k_base_role),
  };
  std::array<Render::Creature::BoneWorldMatrix, Render::Humanoid::k_bone_count> bind{};
  std::copy(bind_palette.begin(), bind_palette.end(), bind.begin());
  Render::Creature::BakeInput input{};
  input.bind_pose = bind;
  input.attachments = k_attachments;
  const auto baked = Render::Creature::bake_rigged_mesh_cpu(input);
  ASSERT_FALSE(baked.vertices.empty());

  const AABB baked_world = baked_skinned_aabb(
      baked,
      std::span<const Render::Creature::BoneWorldMatrix>(bind.data(), bind.size()));
  EXPECT_GT(baked_world.extents().y(), baked_world.extents().z() * 2.0F);
  EXPECT_GT(baked_world.extents().y(), baked_world.extents().x());
}

TEST(BakedAttachmentWorldPosition, BowUsesGripSocketPose) {
  const auto& bind_palette = Render::Humanoid::humanoid_bind_palette();

  Render::GL::BowRenderConfig bow_cfg;
  bow_cfg.bow_top_y = Render::GL::HumanProportions::SHOULDER_Y + 0.55F;
  bow_cfg.bow_bot_y = Render::GL::HumanProportions::WAIST_Y - 0.25F;
  bow_cfg.bow_depth = 0.22F;
  bow_cfg.bow_forward_offset = 0.0F;

  Render::GL::DrawContext ctx;
  ctx.model = QMatrix4x4{};
  Render::GL::BodyFrames const frames = Render::Humanoid::humanoid_bind_body_frames();
  Render::GL::HumanoidPalette const palette{};
  Render::GL::HumanoidAnimationContext const anim{};

  Render::GL::EquipmentBatch legacy_batch;
  legacy_batch.reserve(0, 0, 8);
  Render::GL::BowRenderer::submit(bow_cfg, ctx, frames, palette, anim, legacy_batch);
  ASSERT_FALSE(legacy_batch.archetypes.empty());
  const AABB legacy = legacy_archetype_aabb(legacy_batch);

  constexpr std::uint8_t k_base_role = 0;
  const auto attachments =
      Render::GL::bow_make_static_attachments(bow_cfg, k_base_role);
  ASSERT_EQ(attachments.size(), 3U);
  std::array<Render::Creature::BoneWorldMatrix, Render::Humanoid::k_bone_count> bind{};
  std::copy(bind_palette.begin(), bind_palette.end(), bind.begin());

  Render::Creature::BakeInput bow_input{};
  bow_input.bind_pose = bind;
  bow_input.attachments =
      std::span<const Render::Creature::StaticAttachmentSpec>(attachments.data(), 2U);
  const auto baked_bow = Render::Creature::bake_rigged_mesh_cpu(bow_input);
  ASSERT_FALSE(baked_bow.vertices.empty());

  const AABB bake = baked_aabb(baked_bow);
  expect_aabb_close(legacy, bake, k_bake_eps);

  Render::Creature::BakeInput arrow_input{};
  arrow_input.bind_pose = bind;
  arrow_input.attachments =
      std::span<const Render::Creature::StaticAttachmentSpec>(&attachments[2], 1U);
  const auto baked_arrow = Render::Creature::bake_rigged_mesh_cpu(arrow_input);
  ASSERT_FALSE(baked_arrow.vertices.empty());

  const AABB arrow = baked_aabb(baked_arrow);
  EXPECT_GT(arrow.mx.z(), bake.mx.z());
}

} // namespace

TEST(BakedAttachmentWorldPosition, RomanScutumHandleMeetsTheGripSocket) {
  auto const spec = Render::GL::roman_scutum_make_static_attachment(0);
  ASSERT_NE(spec.archetype, nullptr);
  auto const& frames = Render::Humanoid::humanoid_bind_body_frames();
  bool found_handle = false;
  for (auto const& draw : spec.archetype->lods[0].draws) {
    if (draw.palette_slot != 6U) {
      continue;
    }
    found_handle = true;
    QVector3D low(1.0F, 1.0F, 1.0F);
    QVector3D high = -low;
    for (auto const& vertex : draw.mesh->get_vertices()) {
      for (int axis = 0; axis < 3; ++axis) {
        low[axis] =
            std::min(low[axis], vertex.position[static_cast<std::size_t>(axis)]);
        high[axis] =
            std::max(high[axis], vertex.position[static_cast<std::size_t>(axis)]);
      }
    }
    // The bar is the part of the handle furthest from the board.
    QVector3D const fist =
        (spec.local_offset * draw.local_model).inverted().map(frames.grip_l.origin);
    EXPECT_NEAR(fist.x(), (low.x() + high.x()) * 0.5F, 0.005F);
    EXPECT_NEAR(fist.y(), (low.y() + high.y()) * 0.5F, 0.005F);
    EXPECT_GT(fist.z(), low.z());
    EXPECT_LT(fist.z(), low.z() + 0.03F)
        << "The handle must sit inside the fist, not float beside it";
  }
  EXPECT_TRUE(found_handle);
}
