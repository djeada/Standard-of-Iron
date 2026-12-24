#include "render/equipment/weapons/sword_renderer.h"

#include <QMatrix4x4>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <span>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "animation/rig/humanoid_proportions.h"
#include "render/equipment/attachment_builder.h"
#include "render/equipment/weapons/right_hand_grip.h"

namespace Render::GL {
namespace {

enum SwordPaletteSlot : std::uint8_t {
  k_blade_slot = 0U,
  k_fitting_slot = 1U,
  k_groove_slot = 2U,
  k_grip_slot = 3U,
};

enum ScabbardPaletteSlot : std::uint8_t {
  k_scabbard_leather_slot = 0U,
  k_scabbard_metal_slot = 1U,
};

// One station of a blade: how far along it lies, how broad the blade is there
// and how far its middle swings towards the cutting edge, both in blade widths.
struct BladeStation {
  float along;
  float breadth;
  float swing{0.0F};
};

struct BladePattern {
  std::span<const BladeStation> stations;
  // How broad the fuller down the middle is. None on a plain ridge.
  float groove{0.0F};
};

constexpr std::array k_gladius_blade{BladeStation{0.00F, 0.94F},
                                     BladeStation{0.12F, 0.95F},
                                     BladeStation{0.40F, 0.80F},
                                     BladeStation{0.62F, 1.00F},
                                     BladeStation{0.72F, 0.98F},
                                     BladeStation{0.87F, 0.60F},
                                     BladeStation{1.00F, 0.00F}};
constexpr std::array k_antennae_blade{BladeStation{0.00F, 1.00F},
                                      BladeStation{0.10F, 0.92F},
                                      BladeStation{0.60F, 0.80F},
                                      BladeStation{0.82F, 0.66F},
                                      BladeStation{1.00F, 0.00F}};
constexpr std::array k_la_tene_blade{BladeStation{0.000F, 0.80F},
                                     BladeStation{0.030F, 1.00F},
                                     BladeStation{0.700F, 0.93F},
                                     BladeStation{0.800F, 0.92F},
                                     BladeStation{0.920F, 0.76F},
                                     BladeStation{0.970F, 0.46F},
                                     BladeStation{1.000F, 0.00F}};
constexpr std::array k_falcata_blade{BladeStation{0.00F, 0.62F, 0.00F},
                                     BladeStation{0.10F, 0.58F, -0.06F},
                                     BladeStation{0.24F, 0.56F, -0.14F},
                                     BladeStation{0.38F, 0.66F, -0.13F},
                                     BladeStation{0.52F, 0.90F, -0.01F},
                                     BladeStation{0.65F, 1.06F, 0.10F},
                                     BladeStation{0.77F, 1.00F, 0.13F},
                                     BladeStation{0.88F, 0.68F, 0.07F},
                                     BladeStation{0.96F, 0.30F, -0.04F},
                                     BladeStation{1.00F, 0.00F, -0.14F}};
constexpr std::array k_leaf_blade{BladeStation{0.00F, 0.80F},
                                  BladeStation{0.14F, 0.66F},
                                  BladeStation{0.30F, 0.64F},
                                  BladeStation{0.52F, 0.98F},
                                  BladeStation{0.66F, 1.12F},
                                  BladeStation{0.78F, 0.98F},
                                  BladeStation{0.90F, 0.52F},
                                  BladeStation{1.00F, 0.00F}};
constexpr std::array k_barrow_blade{BladeStation{0.00F, 1.00F},
                                    BladeStation{0.17F, 0.94F},
                                    BladeStation{0.20F, 0.62F, 0.15F},
                                    BladeStation{0.24F, 0.90F},
                                    BladeStation{0.46F, 0.84F},
                                    BladeStation{0.49F, 0.50F, -0.16F},
                                    BladeStation{0.54F, 0.80F},
                                    BladeStation{0.82F, 0.62F},
                                    BladeStation{1.00F, 0.00F, 0.12F}};

auto blade_pattern(SwordForm form) -> BladePattern {
  switch (form) {
  case SwordForm::Gladius:
    break;
  case SwordForm::Antennae:
    return {k_antennae_blade, 0.34F};
  case SwordForm::LaTene:
    return {k_la_tene_blade, 0.30F};
  case SwordForm::Falcata:
    return {k_falcata_blade, 0.24F};
  case SwordForm::Leaf:
    return {k_leaf_blade};
  case SwordForm::Barrow:
    return {k_barrow_blade, 0.30F};
  }
  return {k_gladius_blade};
}

void forge_blade(WeaponForge& forge, const SwordRenderConfig& sword) {
  auto const pattern = blade_pattern(sword.form);
  float const ridge = std::max(0.0085F, sword.sword_width * 0.13F);
  auto const cut_at = [&](const BladeStation& station, float broad, float proud) {
    float const thin = station.breadth > 0.0F ? 1.0F - 0.45F * station.along : 0.0F;
    return ForgeCut{
        {station.swing * sword.sword_width, station.along * sword.sword_length, 0.0F},
        station.breadth * sword.sword_width * 0.5F * broad,
        ridge * thin * proud};
  };
  std::vector<ForgeCut> blade;
  std::vector<ForgeCut> fuller;
  for (auto const& station : pattern.stations) {
    blade.push_back(cut_at(station, 1.0F, 1.0F));
    if (station.along < 0.85F) {
      fuller.push_back(cut_at(station, pattern.groove, 1.04F));
    }
  }
  forge.draw_out(k_blade_slot, ForgeStock::Blade, blade);
  if (pattern.groove > 0.0F) {
    fuller.back().reach = 0.0F;
    forge.draw_out(k_groove_slot, ForgeStock::Band, fuller);
  }
}

// Turned bone or wood with a swell for each finger.
void forge_ribbed_grip(WeaponForge& forge) {
  std::vector<ForgeCut> cuts;
  constexpr int k_ribs = 4;
  for (int i = 0; i <= k_ribs * 2; ++i) {
    float const swell = i % 2 == 1 ? 0.0205F : 0.0160F;
    cuts.push_back({{0.0F, -0.012F - 0.0125F * static_cast<float>(i), 0.0F},
                    swell,
                    swell * 0.86F});
  }
  forge.draw_out(k_grip_slot, ForgeStock::Round, cuts);
}

// A half-round wooden guard under a bronze plate, and a globe for a pommel.
void forge_gladius_hilt(WeaponForge& forge, float width) {
  float const half = width * 0.80F;
  forge_ribbed_grip(forge);
  forge.draw_out(k_grip_slot,
                 ForgeStock::Round,
                 {{{0.0F, -0.018F, 0.0F}, half * 0.52F, 0.022F},
                  {{0.0F, -0.013F, 0.0F}, half * 0.86F, 0.029F},
                  {{0.0F, -0.004F, 0.0F}, half, 0.032F}});
  forge.draw_out(k_fitting_slot,
                 ForgeStock::Round,
                 {{{0.0F, -0.005F, 0.0F}, half * 1.04F, 0.034F},
                  {{0.0F, 0.009F, 0.0F}, half * 1.04F, 0.034F}});
  forge.bead(k_fitting_slot, {0.0F, -0.134F, 0.0F}, {0.037F, 0.029F, 0.033F});
  forge.bead(k_blade_slot, {0.0F, -0.166F, 0.0F}, {0.010F, 0.011F, 0.010F});
}

// A straight bar of a guard, and two horns with balls on their ends.
void forge_antennae_hilt(WeaponForge& forge, float width) {
  float const half = width * 0.84F;
  forge.draw_out(k_fitting_slot,
                 ForgeStock::Round,
                 {{{-half, -0.013F, 0.0F}, 0.009F, 0.012F},
                  {{-half * 0.55F, -0.002F, 0.0F}, 0.013F, 0.020F},
                  {{0.0F, 0.002F, 0.0F}, 0.016F, 0.024F},
                  {{half * 0.55F, -0.002F, 0.0F}, 0.013F, 0.020F},
                  {{half, -0.013F, 0.0F}, 0.009F, 0.012F}});
  forge.draw_out(k_grip_slot,
                 ForgeStock::Round,
                 {{{0.0F, -0.116F, 0.0F}, 0.021F, 0.018F},
                  {{0.0F, -0.094F, 0.0F}, 0.014F, 0.013F},
                  {{0.0F, -0.066F, 0.0F}, 0.018F, 0.016F},
                  {{0.0F, -0.058F, 0.0F}, 0.022F, 0.019F},
                  {{0.0F, -0.050F, 0.0F}, 0.018F, 0.016F},
                  {{0.0F, -0.028F, 0.0F}, 0.014F, 0.013F},
                  {{0.0F, -0.006F, 0.0F}, 0.022F, 0.019F}});
  forge.draw_out(k_fitting_slot,
                 ForgeStock::Round,
                 {{{-0.047F, -0.158F, 0.0F}, 0.008F, 0.009F},
                  {{-0.036F, -0.136F, 0.0F}, 0.010F, 0.012F},
                  {{0.0F, -0.121F, 0.0F}, 0.013F, 0.016F},
                  {{0.036F, -0.136F, 0.0F}, 0.010F, 0.012F},
                  {{0.047F, -0.158F, 0.0F}, 0.008F, 0.009F}});
  for (float const side : {-1.0F, 1.0F}) {
    forge.bead(
        k_fitting_slot, {side * 0.048F, -0.164F, 0.0F}, {0.018F, 0.018F, 0.018F});
  }
}

// A bell-shaped guard over the shoulders of the blade and three knobs.
void forge_la_tene_hilt(WeaponForge& forge, float width) {
  float const half = width * 0.66F;
  forge.draw_out(k_fitting_slot,
                 ForgeStock::Round,
                 {{{-half, -0.018F, 0.0F}, 0.007F, 0.016F},
                  {{-half * 0.56F, 0.003F, 0.0F}, 0.010F, 0.020F},
                  {{0.0F, 0.012F, 0.0F}, 0.012F, 0.022F},
                  {{half * 0.56F, 0.003F, 0.0F}, 0.010F, 0.020F},
                  {{half, -0.018F, 0.0F}, 0.007F, 0.016F}});
  forge.draw_out(k_grip_slot,
                 ForgeStock::Round,
                 {{{0.0F, -0.128F, 0.0F}, 0.030F, 0.021F},
                  {{0.0F, -0.108F, 0.0F}, 0.017F, 0.015F},
                  {{0.0F, -0.082F, 0.0F}, 0.014F, 0.013F},
                  {{0.0F, -0.058F, 0.0F}, 0.020F, 0.017F},
                  {{0.0F, -0.034F, 0.0F}, 0.014F, 0.013F},
                  {{0.0F, -0.010F, 0.0F}, 0.026F, 0.019F},
                  {{0.0F, 0.004F, 0.0F}, 0.030F, 0.020F}});
  for (float const side : {-1.0F, 1.0F}) {
    forge.bead(k_grip_slot, {side * 0.033F, -0.132F, 0.0F}, {0.022F, 0.019F, 0.019F});
  }
  forge.bead(k_grip_slot, {0.0F, -0.147F, 0.0F}, {0.024F, 0.021F, 0.021F});
}

// The grip bends round the fingers like the neck of a bird, its beak towards
// the cutting edge.
void forge_falcata_hilt(WeaponForge& forge, float width) {
  forge.draw_out(k_grip_slot,
                 ForgeStock::Round,
                 {{{0.0F, 0.004F, 0.0F}, width * 0.34F, 0.018F},
                  {{-0.002F, -0.022F, 0.0F}, 0.017F, 0.015F},
                  {{-0.005F, -0.056F, 0.0F}, 0.018F, 0.016F},
                  {{-0.003F, -0.092F, 0.0F}, 0.018F, 0.016F},
                  {{0.007F, -0.122F, 0.0F}, 0.021F, 0.017F},
                  {{0.032F, -0.140F, 0.0F}, 0.022F, 0.017F},
                  {{0.059F, -0.133F, 0.0F}, 0.017F, 0.014F},
                  {{0.074F, -0.112F, 0.0F}, 0.008F, 0.009F}});
  forge.draw_out(k_fitting_slot,
                 ForgeStock::Round,
                 {{{0.0F, -0.006F, 0.0F}, width * 0.44F, 0.023F},
                  {{0.0F, 0.010F, 0.0F}, width * 0.40F, 0.021F}});
  forge.bead(k_fitting_slot, {0.034F, -0.139F, 0.0F}, {0.010F, 0.010F, 0.021F});
}

// A cross guard that widens towards the blade, and a flat round cap.
void forge_leaf_hilt(WeaponForge& forge, float width) {
  float const half = width * 0.90F;
  forge.draw_out(k_fitting_slot,
                 ForgeStock::Round,
                 {{{0.0F, -0.022F, 0.0F}, half * 0.34F, 0.018F},
                  {{0.0F, -0.006F, 0.0F}, half * 0.92F, 0.022F},
                  {{0.0F, 0.008F, 0.0F}, half, 0.022F}});
  forge.draw_out(k_grip_slot,
                 ForgeStock::Round,
                 {{{0.0F, -0.120F, 0.0F}, 0.024F, 0.017F},
                  {{0.0F, -0.094F, 0.0F}, 0.016F, 0.014F},
                  {{0.0F, -0.060F, 0.0F}, 0.021F, 0.017F},
                  {{0.0F, -0.018F, 0.0F}, 0.017F, 0.014F}});
  forge.bead(k_fitting_slot, {0.0F, -0.130F, 0.0F}, {0.036F, 0.017F, 0.024F});
}

// Horns that reach up past the blade's root, and a ring to hang it by.
void forge_barrow_hilt(WeaponForge& forge, float width) {
  float const half = width * 1.55F;
  forge.draw_out(k_fitting_slot,
                 ForgeStock::Round,
                 {{{-half, 0.062F, 0.0F}, 0.003F, 0.004F},
                  {{-half * 0.86F, 0.024F, 0.0F}, 0.010F, 0.012F},
                  {{-half * 0.48F, -0.002F, 0.0F}, 0.014F, 0.018F},
                  {{0.0F, -0.004F, 0.0F}, 0.017F, 0.022F},
                  {{half * 0.48F, -0.002F, 0.0F}, 0.014F, 0.018F},
                  {{half * 0.86F, 0.024F, 0.0F}, 0.010F, 0.012F},
                  {{half, 0.062F, 0.0F}, 0.003F, 0.004F}});
  forge.draw_out(k_grip_slot,
                 ForgeStock::Round,
                 {{{0.0F, -0.122F, 0.0F}, 0.016F, 0.015F},
                  {{0.0F, -0.066F, 0.0F}, 0.019F, 0.017F},
                  {{0.0F, -0.010F, 0.0F}, 0.016F, 0.015F}});
  std::vector<ForgeCut> ring;
  constexpr int k_ring_steps = 12;
  for (int i = 0; i <= k_ring_steps; ++i) {
    float const angle =
        2.0F * std::numbers::pi_v<float> * static_cast<float>(i) / k_ring_steps;
    ring.push_back(
        {{0.027F * std::sin(angle), -0.150F + 0.027F * std::cos(angle), 0.0F},
         0.009F,
         0.009F});
  }
  forge.draw_out(k_fitting_slot, ForgeStock::Round, ring);
}

void forge_hilt(WeaponForge& forge, const SwordRenderConfig& sword) {
  switch (sword.form) {
  case SwordForm::Gladius:
    return forge_gladius_hilt(forge, sword.sword_width);
  case SwordForm::Antennae:
    return forge_antennae_hilt(forge, sword.sword_width);
  case SwordForm::LaTene:
    return forge_la_tene_hilt(forge, sword.sword_width);
  case SwordForm::Falcata:
    return forge_falcata_hilt(forge, sword.sword_width);
  case SwordForm::Leaf:
    return forge_leaf_hilt(forge, sword.sword_width);
  case SwordForm::Barrow:
    return forge_barrow_hilt(forge, sword.sword_width);
  }
}

// Leather over wood, held by a mouth plate, two ring bands and a chape. It
// lies flat against the thigh, its rings on the strap from the belt.
auto forged_scabbard(float sheath_r) -> const ForgedWeapon& {
  return forged_once(sheath_r, [](float r) {
    QVector3D const mouth(0.0F, 0.0F, 0.0F);
    QVector3D const tip(0.035F, -0.52F, -0.17F);
    float const broad = r * 0.84F;
    float const deep = r * 0.36F;
    auto const at = [&](float t, float grow) {
      float const taper = 1.0F - 0.26F * t;
      return ForgeCut{
          mouth + (tip - mouth) * t, broad * taper + grow, deep * taper + grow};
    };
    auto const band = [&](float from, float to, float grow) {
      return std::array{at(from, grow), at(to, grow)};
    };
    WeaponForge forge{{1.0F, 0.0F, 0.0F}};
    forge.draw_out(k_scabbard_leather_slot,
                   ForgeStock::Round,
                   {at(0.0F, 0.0F), at(0.45F, 0.0F), at(0.95F, 0.0F)});
    forge.draw_out(
        k_scabbard_metal_slot, ForgeStock::Round, band(-0.02F, 0.06F, 0.004F));
    forge.draw_out(
        k_scabbard_metal_slot, ForgeStock::Round, band(0.16F, 0.20F, 0.006F));
    forge.draw_out(
        k_scabbard_metal_slot, ForgeStock::Round, band(0.38F, 0.42F, 0.006F));
    forge.draw_out(
        k_scabbard_metal_slot,
        ForgeStock::Round,
        {at(0.86F, 0.004F), at(0.95F, 0.004F), {at(1.0F, 0.0F).at, 0.012F, 0.010F}});
    forge.bead(k_scabbard_metal_slot,
               tip + QVector3D(0.0F, -0.012F, -0.004F),
               {0.016F, 0.017F, 0.016F});
    for (float const z : {-0.026F, 0.026F}) {
      forge.draw_out(k_scabbard_leather_slot,
                     ForgeStock::Round,
                     {{{-0.060F, 0.068F, z}, 0.011F, 0.007F},
                      {{0.0F, -0.010F, z}, 0.011F, 0.007F}});
    }
    return std::move(forge).finish("scabbard_" + std::to_string(r));
  });
}

} // namespace

auto forged_sword(const SwordRenderConfig& config) -> const ForgedWeapon& {
  auto const pattern = std::tuple(config.form, config.sword_length, config.sword_width);
  return forged_once(pattern, [&](const auto&) {
    WeaponForge forge{{0.0F, 0.0F, 1.0F}};
    forge_hilt(forge, config);
    forge_blade(forge, config);
    return std::move(forge).finish(
        "sword_" + std::to_string(static_cast<int>(config.form)) + "_" +
        std::to_string(config.sword_length) + "_" + std::to_string(config.sword_width));
  });
}

auto sword_fill_role_colors(const SwordRenderConfig& config,
                            QVector3D* out,
                            std::size_t max) -> std::uint32_t {
  if (max < k_sword_role_count) {
    return 0U;
  }
  out[k_blade_slot] = config.metal_color;
  out[k_fitting_slot] = config.fitting_color;
  out[k_groove_slot] = config.metal_color * 0.72F;
  out[k_grip_slot] = config.grip_color;
  return k_sword_role_count;
}

auto sword_make_static_attachment(const SwordRenderConfig& config,
                                  std::uint8_t base_role_byte,
                                  const QVector3D& blade_dir_local)
    -> Render::Creature::StaticAttachmentSpec {
  auto spec = held_in_right_hand(forged_sword(config).archetype,
                                 sword_local_pose(blade_dir_local));
  for (std::uint8_t slot = 0; slot < k_sword_role_count; ++slot) {
    spec.palette_role_remap[slot] = static_cast<std::uint8_t>(base_role_byte + slot);
  }
  spec.palette_role_remap[k_blade_slot] |= Render::Creature::k_role_blade_glow_flag;
  return spec;
}

auto scabbard_fill_role_colors(const HumanoidPalette& palette,
                               QVector3D* out,
                               std::size_t max) -> std::uint32_t {
  if (max < k_scabbard_role_count) {
    return 0U;
  }
  out[k_scabbard_leather_slot] = palette.leather * 0.9F;
  out[k_scabbard_metal_slot] = palette.metal;
  return k_scabbard_role_count;
}

auto scabbard_make_static_attachment(float sheath_r,
                                     std::uint16_t socket_bone_index,
                                     std::uint8_t base_role_byte)
    -> Render::Creature::StaticAttachmentSpec {
  QMatrix4x4 pose;
  pose.translate(QVector3D(0.205F, HumanProportions::WAIST_Y - 0.035F, -0.015F));
  auto spec = Render::Equipment::build_static_attachment({
      .archetype = &forged_scabbard(sheath_r).archetype,
      .socket_bone_index = socket_bone_index,
      .unit_local_pose_at_bind = pose,
  });
  spec.palette_role_remap[k_scabbard_leather_slot] = base_role_byte;
  spec.palette_role_remap[k_scabbard_metal_slot] =
      static_cast<std::uint8_t>(base_role_byte + 1U);
  return spec;
}

} // namespace Render::GL
