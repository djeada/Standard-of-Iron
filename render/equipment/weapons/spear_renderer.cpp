#include "render/equipment/weapons/spear_renderer.h"

#include <QMatrix4x4>

#include <algorithm>
#include <array>
#include <string>
#include <tuple>
#include <utility>

#include "animation/rig/issue_weapons.h"
#include "render/equipment/equipment_archetype_helpers.h"
#include "render/equipment/oriented_archetype_utils.h"
#include "render/equipment/weapons/right_hand_grip.h"

namespace Render::GL {
namespace {

enum SpearPaletteSlot : std::uint8_t {
  k_shaft_slot = 0U,
  k_butt_slot = 1U,
  k_head_slot = 2U,
  k_grip_slot = 3U,
};

// Ash, thickest where the hand holds it, between a leather wrap, an iron spike
// that stands in the ground and the socket of the head.
void forge_shaft(WeaponForge& forge, const SpearRenderConfig& spear) {
  float const r = spear.shaft_radius;
  float const butt = -Animation::Rig::IssueWeapon::spear_butt_behind_grip;
  forge.draw_out(k_shaft_slot,
                 ForgeStock::Round,
                 {{{0.0F, butt + 0.06F, 0.0F}, r * 0.92F, r * 0.92F},
                  {{0.0F, 0.0F, 0.0F}, r, r},
                  {{0.0F, spear.spear_length, 0.0F}, r * 0.80F, r * 0.80F}});
  forge.draw_out(k_grip_slot,
                 ForgeStock::Round,
                 {{{0.0F, -0.055F, 0.0F}, r + 0.004F, r + 0.004F},
                  {{0.0F, 0.105F, 0.0F}, r + 0.004F, r + 0.004F}});
  forge.draw_out(k_butt_slot,
                 ForgeStock::Round,
                 {{{0.0F, butt, 0.0F}, 0.0F, 0.0F},
                  {{0.0F, butt + 0.050F, 0.0F}, r * 0.80F, r * 0.80F},
                  {{0.0F, butt + 0.056F, 0.0F}, r * 1.32F, r * 1.32F},
                  {{0.0F, butt + 0.105F, 0.0F}, r * 1.16F, r * 1.16F}});
}

// A leaf of iron on a socket whose rib runs on towards the point.
void forge_head(WeaponForge& forge, const SpearRenderConfig& spear) {
  float const r = spear.shaft_radius;
  float const root = spear.spear_length;
  float const half = spear.spearhead_width * 0.5F;
  float const deep = std::max(0.0085F, half * 0.26F);
  auto const leaf = [&](float along, float breadth, float depth) {
    return ForgeCut{{0.0F, root + spear.spearhead_length * along, 0.0F},
                    half * breadth,
                    deep * depth};
  };
  forge.draw_out(k_head_slot,
                 ForgeStock::Blade,
                 {leaf(0.00F, 0.22F, 1.0F),
                  leaf(0.10F, 0.52F, 1.0F),
                  leaf(0.26F, 0.96F, 1.0F),
                  leaf(0.38F, 1.00F, 1.0F),
                  leaf(0.62F, 0.72F, 0.86F),
                  leaf(0.84F, 0.32F, 0.62F),
                  leaf(1.00F, 0.0F, 0.0F)});
  forge.draw_out(k_head_slot,
                 ForgeStock::Round,
                 {{{0.0F, root - 0.075F, 0.0F}, r * 1.18F, r * 1.18F},
                  {{0.0F, root - 0.062F, 0.0F}, r * 1.18F, r * 1.18F},
                  {{0.0F, root, 0.0F}, r * 0.92F, r * 0.92F},
                  {leaf(0.40F, 0.0F, 0.0F).at, r * 0.40F, deep * 1.30F},
                  {leaf(0.80F, 0.0F, 0.0F).at, r * 0.12F, deep * 0.80F}});
}

} // namespace

auto forged_spear(const SpearRenderConfig& config) -> const ForgedWeapon& {
  auto const pattern = std::tuple(config.spear_length,
                                  config.shaft_radius,
                                  config.spearhead_length,
                                  config.spearhead_width);
  return forged_once(pattern, [&](const auto&) {
    WeaponForge forge{{0.0F, 0.0F, 1.0F}};
    forge_shaft(forge, config);
    forge_head(forge, config);
    return std::move(forge).finish("spear_" + std::to_string(config.spear_length) +
                                   "_" + std::to_string(config.shaft_radius) + "_" +
                                   std::to_string(config.spearhead_length) + "_" +
                                   std::to_string(config.spearhead_width));
  });
}

auto spear_fill_role_colors(const HumanoidPalette& palette,
                            const SpearRenderConfig& config,
                            QVector3D* out,
                            std::size_t max) -> std::uint32_t {
  return fill_role_colors(
      std::array<QVector3D, k_spear_role_count>{config.shaft_color,
                                                config.spearhead_color * 0.72F,
                                                config.spearhead_color,
                                                palette.leather * 0.92F},
      out,
      max);
}

auto spear_make_static_attachment(const SpearRenderConfig& config,
                                  std::uint8_t base_role_byte)
    -> Render::Creature::StaticAttachmentSpec {
  QMatrix4x4 const grip = right_hand_grip();
  QMatrix4x4 const held = oriented_segment_transform(QMatrix4x4{},
                                                     grip.column(3).toVector3D(),
                                                     resolve_spear_direction({}),
                                                     grip.column(0).toVector3D());
  auto spec =
      held_in_right_hand(forged_spear(config).archetype, grip.inverted() * held);
  for (std::uint8_t slot = 0; slot < k_spear_role_count; ++slot) {
    spec.palette_role_remap[slot] = static_cast<std::uint8_t>(base_role_byte + slot);
  }
  spec.palette_role_remap[k_head_slot] |= Render::Creature::k_role_blade_glow_flag;
  spec.grip = Render::Creature::AttachmentGrip::Spear;
  return spec;
}

} // namespace Render::GL
