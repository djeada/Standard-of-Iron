#include "render/equipment/armor/armor_heavy_carthage.h"

#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>

#include "animation/rig/humanoid_proportions.h"
#include "render/creature/humanoid/asset/humanoid_derived_meshes.h"
#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/asset/mesh_helpers.h"
#include "render/creature/humanoid/runtime/humanoid_math.h"
#include "render/creature/humanoid/runtime/humanoid_renderer.h"
#include "render/equipment/armor/torso_local_archetype_utils.h"
#include "render/equipment/attachment_builder.h"
#include "render/equipment/equipment_archetype_helpers.h"
#include "render/equipment/equipment_submit.h"
#include "render/geom/garment_shell.h"
#include "render/geom/parts.h"
#include "render/geom/primitives.h"

namespace Render::GL {

using Render::Geom::oriented_cylinder;

namespace {

enum ArmorHeavyCarthagePaletteSlot : std::uint8_t {
  k_carthage_heavy_chainmail_slot = 0U,
  k_carthage_heavy_bronze_slot = 1U,
  k_carthage_heavy_bronze_core_slot = 2U,
};

struct ArmorHeavyCarthageCacheTag {};

struct ArmorHeavyCarthageKey {
  std::string value;

  auto operator==(const ArmorHeavyCarthageKey& other) const -> bool {
    return value == other.value;
  }
};

auto armor_heavy_carthage_archetype(const std::array<QMatrix4x4, 2>& torsos)
    -> const RenderArchetype& {
  ArmorHeavyCarthageKey key{"carthage_heavy_armor_"};
  for (const auto& m : torsos) {
    append_exact_key(key.value, m);
  }

  Mesh* torso_mesh = Render::Humanoid::humanoid_mesh_part(
      Render::Humanoid::HumanoidMeshPart::TorsoNoBottomCap);
  if (torso_mesh == nullptr) {
    torso_mesh = get_unit_torso();
  }

  RenderArchetypeBuilder builder{key.value};
  builder.add_palette_mesh(
      torso_mesh, torsos[0], k_carthage_heavy_chainmail_slot, nullptr, 1.0F, 1);
  builder.add_palette_mesh(
      torso_mesh, torsos[1], k_carthage_heavy_bronze_slot, nullptr, 1.0F, 1);
  static const auto bronze_rim = make_garment_shell(
      {
          {0.36F, 0.938F, 0.913F},
          {0.375F, 0.985F, 0.965F, 0.0F, 0.012F},
          {0.47F, 1.005F, 0.983F, 0.0F, 0.024F},
          {0.495F, 1.018F, 0.993F},
          {0.51F, 0.96F, 0.92F},
      },
      32,
      2,
      false,
      8,
      GarmentDetail::Belt);
  builder.add_palette_mesh(
      bronze_rim.get(), torsos[1], k_carthage_heavy_bronze_core_slot, nullptr, 1.0F, 1);

  static std::deque<
      GeneratedArchetypeCacheEntry<ArmorHeavyCarthageCacheTag, ArmorHeavyCarthageKey>>
      cache;
  for (const auto& entry : cache) {
    if (entry.key == key) {
      return entry.archetype;
    }
  }
  cache.push_back({key, std::move(builder).build()});
  return cache.back().archetype;
}

} // namespace

void ArmorHeavyCarthageRenderer::render(const DrawContext& ctx,
                                        const BodyFrames& frames,
                                        const HumanoidPalette& palette,
                                        const HumanoidAnimationContext& anim,
                                        EquipmentBatch& batch) {
  submit({}, ctx, frames, palette, anim, batch);
}

void ArmorHeavyCarthageRenderer::submit(const ArmorHeavyCarthageConfig&,
                                        const DrawContext& ctx,
                                        const BodyFrames& frames,
                                        const HumanoidPalette& palette,
                                        const HumanoidAnimationContext& anim,
                                        EquipmentBatch& batch) {
  (void)anim;
  (void)palette;

  const AttachmentFrame& torso = frames.torso;
  const AttachmentFrame& waist = frames.waist;
  const AttachmentFrame& head = frames.head;

  if (torso.radius <= 0.0F) {
    return;
  }

  QVector3D const up = safe_attachment_axis(torso.up, QVector3D(0.0F, 1.0F, 0.0F));
  QVector3D right = safe_attachment_axis(torso.right, QVector3D(1.0F, 0.0F, 0.0F));
  QVector3D const forward =
      safe_attachment_axis(torso.forward, QVector3D(0.0F, 0.0F, 1.0F));
  QVector3D const waist_up = safe_attachment_axis(waist.up, up);
  QVector3D const head_up = safe_attachment_axis(head.up, up);
  TorsoLocalFrame const torso_local = make_torso_local_frame(ctx.model, torso);

  float const torso_r = torso.radius;
  float const torso_depth = (torso.depth > 0.0F) ? torso.depth : torso.radius * 0.75F;
  auto depth_scale_for = [&](float base) {
    float const ratio = torso_depth / std::max(0.001F, torso_r);
    return std::max(0.08F, base * ratio);
  };
  float const waist_r = waist.radius > 0.0F ? waist.radius : torso.radius * 0.90F;
  float const head_r = head.radius > 0.0F ? head.radius : torso.radius * 0.60F;

  QVector3D top = torso.origin + up * (torso_r * 0.64F);
  QVector3D const head_guard = head.origin - head_up * (head_r * 1.35F);
  if (QVector3D::dotProduct(top - head_guard, up) > 0.0F) {
    top = head_guard - up * (torso_r * 0.06F);
  }

  QVector3D bottom = waist.origin - waist_up * (waist_r * 0.30F);
  QVector3D chainmail_bottom = waist.origin - waist_up * (waist_r * 0.36F);

  top += forward * (torso_r * 0.010F);
  bottom += forward * (torso_r * 0.010F);
  chainmail_bottom += forward * (torso_r * 0.010F);

  QVector3D const bronze_color = QVector3D(0.72F, 0.53F, 0.28F);
  QVector3D const bronze_core = bronze_color * 0.92F;
  QVector3D const chainmail_color = QVector3D(0.50F, 0.52F, 0.58F);

  auto build_torso = [&](const QVector3D& a,
                         const QVector3D& b,
                         float radius,
                         float scale_x,
                         float base_z) {
    QMatrix4x4 m = oriented_cylinder(torso_local.point(a),
                                     torso_local.point(b),
                                     torso_local.direction(right),
                                     radius * scale_x,
                                     radius * depth_scale_for(base_z));
    align_torso_mesh_forward(m);
    return m;
  };

  std::array<QMatrix4x4, 2> const torso_layers{
      build_torso(top, chainmail_bottom, torso_r * 1.10F, 1.07F, 1.38F),
      build_torso(top + forward * (torso_r * 0.02F),
                  bottom + forward * (torso_r * 0.02F),
                  torso_r * 1.16F,
                  1.10F,
                  1.38F),
  };

  std::array<QVector3D, 3> const palette_slots{
      chainmail_color, bronze_color, bronze_core};
  append_equipment_archetype(batch,
                             armor_heavy_carthage_archetype(torso_layers),
                             torso_local.world,
                             palette_slots);
}

auto armor_heavy_carthage_fill_role_colors(const HumanoidPalette& palette,
                                           QVector3D* out,
                                           std::size_t max) -> std::uint32_t {
  (void)palette;
  return fill_role_colors(
      std::array<QVector3D, k_armor_heavy_carthage_role_count>{
          QVector3D(0.50F, 0.52F, 0.58F),
          QVector3D(0.72F, 0.53F, 0.28F),
          QVector3D(0.72F, 0.53F, 0.28F) * 0.92F},
      out,
      max);
}

auto armor_heavy_carthage_make_static_attachment(std::uint16_t torso_socket_bone_index,
                                                 std::uint8_t base_role_byte)
    -> Render::Creature::StaticAttachmentSpec {
  const auto& bind_frames = Render::Humanoid::humanoid_bind_body_frames();
  const AttachmentFrame& torso = bind_frames.torso;
  const AttachmentFrame& waist = bind_frames.waist;
  const AttachmentFrame& head = bind_frames.head;

  QVector3D const up = safe_attachment_axis(torso.up, QVector3D(0.0F, 1.0F, 0.0F));
  QVector3D right = safe_attachment_axis(torso.right, QVector3D(1.0F, 0.0F, 0.0F));
  QVector3D const forward =
      safe_attachment_axis(torso.forward, QVector3D(0.0F, 0.0F, 1.0F));
  QVector3D const waist_up = safe_attachment_axis(waist.up, up);
  QVector3D const head_up = safe_attachment_axis(head.up, up);
  TorsoLocalFrame const torso_local = make_torso_local_frame(QMatrix4x4{}, torso);

  float const torso_r = torso.radius;
  float const torso_depth = (torso.depth > 0.0F) ? torso.depth : torso.radius * 0.75F;
  auto depth_scale_for = [&](float base) {
    float const ratio = torso_depth / std::max(0.001F, torso_r);
    return std::max(0.08F, base * ratio);
  };
  float const waist_r = waist.radius > 0.0F ? waist.radius : torso.radius * 0.90F;
  float const head_r = head.radius > 0.0F ? head.radius : torso.radius * 0.60F;

  QVector3D top = torso.origin + up * (torso_r * 0.64F);
  QVector3D const head_guard = head.origin - head_up * (head_r * 1.35F);
  if (QVector3D::dotProduct(top - head_guard, up) > 0.0F) {
    top = head_guard - up * (torso_r * 0.06F);
  }

  QVector3D bottom = waist.origin - waist_up * (waist_r * 0.30F);
  QVector3D chainmail_bottom = waist.origin - waist_up * (waist_r * 0.36F);

  top += forward * (torso_r * 0.010F);
  bottom += forward * (torso_r * 0.010F);
  chainmail_bottom += forward * (torso_r * 0.010F);

  auto build_torso = [&](const QVector3D& a,
                         const QVector3D& b,
                         float radius,
                         float scale_x,
                         float base_z) {
    QMatrix4x4 m = oriented_cylinder(torso_local.point(a),
                                     torso_local.point(b),
                                     torso_local.direction(right),
                                     radius * scale_x,
                                     radius * depth_scale_for(base_z));
    align_torso_mesh_forward(m);
    return m;
  };

  std::array<QMatrix4x4, 2> const torso_layers{
      build_torso(top, chainmail_bottom, torso_r * 1.10F, 1.07F, 1.38F),
      build_torso(top + forward * (torso_r * 0.02F),
                  bottom + forward * (torso_r * 0.02F),
                  torso_r * 1.16F,
                  1.10F,
                  1.38F),
  };

  auto spec = Render::Equipment::build_static_attachment({
      .archetype = &armor_heavy_carthage_archetype(torso_layers),
      .socket_bone_index = torso_socket_bone_index,
      .unit_local_pose_at_bind = torso_local.world,
  });
  fit_armor_over_tunic(spec);
  fill_sequential_role_remap(spec, base_role_byte, k_armor_heavy_carthage_role_count);
  polish_metal_slots(spec,
                     {k_carthage_heavy_bronze_slot, k_carthage_heavy_bronze_core_slot});
  return spec;
}

} // namespace Render::GL
