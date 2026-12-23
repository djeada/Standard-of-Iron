#pragma once

#include <QVector3D>

#include <cstddef>
#include <cstdint>

#include "render/cache/static_attachment_spec.h"
#include "render/creature/humanoid/runtime/humanoid_renderer.h"
#include "render/creature/humanoid/runtime/spear_pose_utils.h"
#include "render/equipment/weapons/weapon_forge.h"
#include "render/frame/palette.h"

namespace Render::GL {

inline constexpr std::size_t k_spear_role_count = 4;

// The hand closes at the origin and the point is up along y, the edges of the
// head to x.
[[nodiscard]] auto forged_spear(const SpearRenderConfig& config) -> const ForgedWeapon&;

auto spear_fill_role_colors(const HumanoidPalette& palette,
                            const SpearRenderConfig& config,
                            QVector3D* out,
                            std::size_t max) -> std::uint32_t;

auto spear_make_static_attachment(const SpearRenderConfig& config,
                                  std::uint8_t base_role_byte)
    -> Render::Creature::StaticAttachmentSpec;

} // namespace Render::GL
