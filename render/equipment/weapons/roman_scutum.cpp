#include "render/equipment/weapons/roman_scutum.h"

#include <QMatrix4x4>
#include <QVector2D>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <numbers>
#include <utility>

#include "animation/rig/humanoid_proportions.h"
#include "render/creature/humanoid/asset/bind_skeleton.h"
#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/runtime/humanoid_math.h"
#include "render/creature/humanoid/runtime/humanoid_renderer.h"
#include "render/creature/humanoid/runtime/style_palette.h"
#include "render/equipment/attachment_builder.h"
#include "render/equipment/equipment_archetype_helpers.h"
#include "render/equipment/equipment_submit.h"
#include "render/equipment/material_palette.h"
#include "render/equipment/weapons/shield_anchor.h"
#include "render/equipment/weapons/shield_board.h"
#include "render/equipment/weapons/weapon_forge.h"
#include "render/frame/render_archetype.h"
#include "render/geom/mesh.h"

namespace Render::GL {

using Render::GL::Humanoid::saturate_color;

namespace {

enum ScutumPaletteSlot : std::uint8_t {
  k_face = 0U,
  k_wood_back = 1U,
  k_spine = 2U,
  k_emblem = 3U,
  k_iron = 4U,
  k_rawhide_rim = 5U,
  k_leather_grip = 6U,
};

constexpr QVector2D k_half_size{0.36F, 0.55F};
constexpr float k_squareness = 2.6F;
constexpr float k_curve_depth = 0.082F;
constexpr float k_board_thickness = 0.034F;
constexpr float k_grip_half_width = 0.105F;
constexpr QVector3D k_grip_centre{0.0F, 0.0F, -k_board_thickness - 0.065F};

// The long shield of the Republic: a tall oval of glued planks, bent round the
// body.
auto scutum_board() -> ShieldBoard {
  auto const front = [](float x, float) {
    float const across = x / k_half_size.x();
    return k_curve_depth * (1.0F - across * across);
  };
  return {k_half_size, k_squareness, front, [front](float x, float y) {
            return front(x, y) - k_board_thickness;
          }};
}

// An ear of corn along the rib, as on the coins of the time, inside a painted
// border. Few broad leaves, so a century still shows them from afar.
auto ear_of_corn(const ShieldBoard& board) -> std::unique_ptr<Mesh> {
  auto gold = board.paint();
  for (float const side : {-1.0F, 1.0F}) {
    for (float const end : {-1.0F, 1.0F}) {
      for (int leaf = 0; leaf < 3; ++leaf) {
        float const f = static_cast<float>(leaf);
        QVector2D const root(side * 0.040F, end * (0.150F + 0.105F * f));
        QVector2D const tip(side * (0.236F - 0.058F * f), end * (0.262F + 0.095F * f));
        QVector2D const along = tip - root;
        QVector2D const broad =
            QVector2D(-along.y(), along.x()).normalized() * (0.036F - 0.006F * f);
        gold.strip(8, [&](float t) {
          QVector2D const bend = broad * (side * end * -0.9F * t * (1.0F - t));
          QVector2D const middle = root + along * t + bend;
          QVector2D const half =
              broad * std::sin(std::numbers::pi_v<float> * std::pow(t, 0.8F));
          return ShieldInlay::Edge{middle - half, middle + half};
        });
      }
    }
    // The border, a hand's breadth inside the rim.
    gold.strip(44, [&](float t) {
      float const y = -std::cos(std::numbers::pi_v<float> * t) * k_half_size.y();
      QVector2D const edge(side * board.half_width_at(y), y);
      // Draw the border into a spear point facing each end of the iron boss.
      float const point = std::max(0.0F, 1.0F - std::abs(y) / 0.050F);
      return ShieldInlay::Edge{edge * 0.925F, edge * (0.880F - 0.25F * point)};
    });
  }
  return gold.mesh();
}

auto forge_scutum() -> ForgedWeapon {
  constexpr float k_pi = std::numbers::pi_v<float>;
  auto const board = scutum_board();
  WeaponForge forge{{0.0F, 0.0F, 1.0F}};
  board.forge_planks(forge, k_face, k_wood_back);
  board.forge_rim(forge, k_rawhide_rim, 0.012F, 0.0F, 2.0F * k_pi);
  // Iron along the top against downward blows and along the bottom where the
  // shield rests on the ground.
  board.forge_rim(forge, k_iron, 0.017F, 0.27F * k_pi, 0.73F * k_pi);
  board.forge_rim(forge, k_iron, 0.017F, 1.27F * k_pi, 1.73F * k_pi);
  board.forge_spine(forge, k_spine);
  board.forge_winged_boss(forge, k_iron, {0.150F, 0.092F});
  forge.weld(k_emblem, *ear_of_corn(board));
  float const inside =
      board.face_point(k_grip_half_width, 0.0F, -k_board_thickness).z();
  forge.weld(
      k_leather_grip,
      *create_shield_grip(k_grip_half_width, inside - k_grip_centre.z() + 0.004F),
      k_grip_centre);
  return std::move(forge).finish("roman_scutum");
}

} // namespace

auto roman_scutum_archetype() -> const RenderArchetype& {
  static const ForgedWeapon scutum = forge_scutum();
  return scutum.archetype;
}

namespace {

auto shield_basis_transform(const QMatrix4x4& parent,
                            const AttachmentFrame& shield_frame) -> QMatrix4x4 {
  return parent * attachment_frame_transform(shield_frame);
}

auto scutum_local_pose() -> QMatrix4x4 {
  return shield_pose_at_grip(k_grip_centre, Animation::ShieldFormationPose::RomanFront);
}

} // namespace

void RomanScutumRenderer::render(const DrawContext& ctx,
                                 const BodyFrames& frames,
                                 const HumanoidPalette& palette,
                                 const HumanoidAnimationContext& anim,
                                 EquipmentBatch& batch) {
  submit({}, ctx, frames, palette, anim, batch);
}

void RomanScutumRenderer::submit(const RomanScutumConfig&,
                                 const DrawContext& ctx,
                                 const BodyFrames& frames,
                                 const HumanoidPalette& palette,
                                 const HumanoidAnimationContext&,
                                 EquipmentBatch& batch) {
  if (frames.hand_l.radius <= 0.0F) {
    return;
  }
  AttachmentFrame const shield_frame = resolve_left_shield_frame(frames);
  QMatrix4x4 pose_adjustment;
  if (frames.shield_l.radius > 0.0F) {
    pose_adjustment = bind_left_shield_pose_calibration();
  }

  std::array<QVector3D, k_roman_scutum_role_count> palette_slots;
  (void)roman_scutum_fill_role_colors(
      palette, palette_slots.data(), palette_slots.size());
  append_equipment_archetype(batch,
                             roman_scutum_archetype(),
                             shield_basis_transform(ctx.model, shield_frame) *
                                 pose_adjustment * scutum_local_pose(),
                             palette_slots);
}

auto roman_scutum_fill_role_colors(const HumanoidPalette& palette,
                                   QVector3D* out,
                                   std::size_t max) -> std::uint32_t {
  if (max < k_roman_scutum_role_count) {
    return 0;
  }
  QVector3D const wood_back = Nation::k_roman_materials.timber;
  QVector3D const spine_wood = saturate_color(QVector3D(0.56F, 0.38F, 0.20F));
  QVector3D const brass_light = Nation::k_roman_materials.accent;
  QVector3D const iron_color = saturate_color(QVector3D(0.745F, 0.721F, 0.658F));
  QVector3D const rawhide_color = saturate_color(QVector3D(0.48F, 0.266F, 0.099F));
  QVector3D const grip_color =
      saturate_color(palette.leather * QVector3D(0.92F, 0.72F, 0.54F));
  out[k_face] = palette.team_cloth * 0.82F + Nation::k_roman_materials.cloth * 0.18F;
  out[k_wood_back] = wood_back;
  out[k_spine] = spine_wood;
  out[k_emblem] = brass_light;
  out[k_iron] = iron_color;
  out[k_rawhide_rim] = rawhide_color;
  out[k_leather_grip] = grip_color;
  return k_roman_scutum_role_count;
}

auto roman_scutum_make_static_attachment(std::uint8_t base_role_byte)
    -> Render::Creature::StaticAttachmentSpec {
  constexpr auto k_bone = Render::Humanoid::HumanoidBone::HandL;
  QMatrix4x4 const bind_bone =
      Render::Humanoid::humanoid_bind_palette()[static_cast<std::size_t>(k_bone)];
  auto const& bind_shield = Render::Humanoid::humanoid_bind_body_frames().shield_l;
  QMatrix4x4 const bind_socket = attachment_frame_transform(bind_shield);
  auto spec = Render::Equipment::build_socket_static_attachment({
      .archetype = &roman_scutum_archetype(),
      .socket_bone_index = static_cast<std::uint16_t>(k_bone),
      .bind_bone_transform = bind_bone,
      .bind_socket_transform = bind_socket,
      .mesh_from_socket = bind_left_shield_pose_calibration() * scutum_local_pose(),
  });
  spec.grip = Render::Creature::AttachmentGrip::Crossbar;
  for (std::uint8_t slot = 0; slot < k_roman_scutum_role_count; ++slot) {
    spec.palette_role_remap[slot] = static_cast<std::uint8_t>(base_role_byte + slot);
  }
  polish_metal_slots(spec, {k_emblem, k_iron});
  return spec;
}

} // namespace Render::GL
