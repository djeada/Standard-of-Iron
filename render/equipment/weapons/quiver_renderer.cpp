#include "render/equipment/weapons/quiver_renderer.h"

#include <QMatrix4x4>
#include <QVector2D>
#include <QVector4D>

#include <array>
#include <string>
#include <utility>

#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/equipment/attachment_builder.h"
#include "render/equipment/weapons/arrow_archetype_utils.h"
#include "render/equipment/weapons/weapon_forge.h"

namespace Render::GL {
namespace {

enum QuiverPaletteSlot : std::uint8_t {
  k_leather_slot = 0U,
  k_wood_slot = 1U,
  k_fletching_slot = 2U,
};

// A stiff leather case, wider at the mouth, with a turned-out rim, a band round
// its middle and a foot of wood; the arrows stand in it feathers up.
auto forged_quiver(float radius) -> const ForgedWeapon& {
  return forged_once(radius, [](float r) {
    QVector3D const foot(0.0F, -0.25F, 0.05F);
    QVector3D const mouth(0.0F, 0.15F, -0.10F);
    auto const at = [&](float along) {
      return foot + (mouth - foot) * along;
    };
    auto const round = [&](float along, float reach) {
      return ForgeCut{at(along), r * reach, r * reach};
    };
    WeaponForge forge{{0.0F, 0.0F, 1.0F}};
    forge.draw_out(k_leather_slot,
                   ForgeStock::Round,
                   {round(0.02F, 0.76F),
                    round(0.50F, 0.88F),
                    round(0.93F, 1.0F),
                    round(1.0F, 0.9F)});
    forge.draw_out(k_wood_slot,
                   ForgeStock::Round,
                   {round(-0.03F, 0.60F), round(0.0F, 0.84F), round(0.08F, 0.86F)});
    forge.draw_out(k_wood_slot,
                   ForgeStock::Round,
                   {round(0.88F, 1.03F),
                    round(0.90F, 1.12F),
                    round(0.96F, 1.12F),
                    round(0.98F, 1.03F)});
    forge.draw_out(
        k_wood_slot, ForgeStock::Round, {round(0.46F, 0.95F), round(0.54F, 0.97F)});

    // Where each arrow leaves the mouth, in quiver radii, and how far it stands
    // out of it: a loose sheaf, no two alike.
    constexpr std::array<std::pair<QVector2D, float>, 6> k_sheaf{{
        {{-0.52F, 0.20F}, 0.150F},
        {{-0.10F, 0.58F}, 0.172F},
        {{0.48F, 0.32F}, 0.140F},
        {{0.42F, -0.42F}, 0.166F},
        {{-0.12F, -0.56F}, 0.146F},
        {{0.0F, 0.0F}, 0.184F},
    }};
    auto const up = (mouth - foot).normalized();
    auto const back = QVector3D::crossProduct({1.0F, 0.0F, 0.0F}, up);
    for (auto const& [place, height] : k_sheaf) {
      auto const side = QVector3D(place.x() * r, 0.0F, 0.0F) + back * (place.y() * r);
      auto const from = at(0.96F) + side;
      auto const nock = mouth + side * 1.35F + up * height;
      forge.draw_out(k_wood_slot,
                     ForgeStock::Round,
                     {{from, 0.0065F, 0.0065F}, {nock, 0.0065F, 0.0065F}});
      fletch(
          forge, k_fletching_slot, nock, (from - nock).normalized() * 0.085F, 0.024F);
    }
    return std::move(forge).finish("quiver_" + std::to_string(r));
  });
}

} // namespace

auto quiver_fill_role_colors(const HumanoidPalette& palette,
                             const QuiverRenderConfig& config,
                             QVector3D* out,
                             std::size_t max) -> std::uint32_t {
  if (max < k_quiver_role_count) {
    return 0;
  }
  out[k_leather_slot] = palette.leather;
  out[k_wood_slot] = palette.wood;
  out[k_fletching_slot] = config.fletching_color;
  return k_quiver_role_count;
}

auto quiver_make_static_attachment(const QuiverRenderConfig& config,
                                   std::uint16_t socket_bone_index,
                                   std::uint8_t base_role_byte)
    -> Render::Creature::StaticAttachmentSpec {
  auto const& waist = Render::Humanoid::humanoid_bind_body_frames().waist;
  QMatrix4x4 hip;
  hip.setColumn(0, QVector4D(waist.right, 0.0F));
  hip.setColumn(1, QVector4D(waist.up, 0.0F));
  hip.setColumn(2, QVector4D(waist.forward, 0.0F));
  hip.setColumn(3, QVector4D(waist.origin, 1.0F));
  hip.translate(waist.radius * 0.9F + 0.15F, -0.10F, 0.0F);
  auto spec = Render::Equipment::build_static_attachment({
      .archetype = &forged_quiver(config.quiver_radius).archetype,
      .socket_bone_index = socket_bone_index,
      .unit_local_pose_at_bind = hip,
  });
  for (std::uint8_t slot = 0; slot < k_quiver_role_count; ++slot) {
    spec.palette_role_remap[slot] = static_cast<std::uint8_t>(base_role_byte + slot);
  }
  return spec;
}

} // namespace Render::GL
