#pragma once

#include <QVector3D>

#include <cstddef>
#include <cstdint>
#include <vector>

#include "render/cache/static_attachment_spec.h"
#include "render/creature/humanoid/runtime/humanoid_renderer.h"
#include "render/creature/humanoid/runtime/sword_pose_utils.h"
#include "render/equipment/weapons/weapon_forge.h"
#include "render/frame/palette.h"

namespace Render::GL {

inline constexpr std::uint32_t k_sword_role_count = 4U;
inline constexpr std::uint32_t k_scabbard_role_count = 2U;

// The blade points up from y = 0, its edges to x; the hand closes below it.
[[nodiscard]] auto forged_sword(const SwordRenderConfig& config) -> const ForgedWeapon&;

auto sword_fill_role_colors(const SwordRenderConfig& config,
                            QVector3D* out,
                            std::size_t max) -> std::uint32_t;

auto sword_make_static_attachment(
    const SwordRenderConfig& config,
    std::uint8_t base_role_byte,
    const QVector3D& blade_dir_local = k_sword_blade_axis_in_grip)
    -> Render::Creature::StaticAttachmentSpec;

auto scabbard_fill_role_colors(const HumanoidPalette& palette,
                               QVector3D* out,
                               std::size_t max) -> std::uint32_t;

auto scabbard_make_static_attachment(float sheath_r,
                                     std::uint16_t socket_bone_index,
                                     std::uint8_t base_role_byte)
    -> Render::Creature::StaticAttachmentSpec;

auto held_scroll_make_static_attachment(std::uint8_t base_role_byte)
    -> Render::Creature::StaticAttachmentSpec;
auto held_wax_tablet_make_static_attachment(std::uint8_t base_role_byte)
    -> Render::Creature::StaticAttachmentSpec;
auto manacles_make_static_attachments(std::uint8_t base_role_byte)
    -> std::vector<Render::Creature::StaticAttachmentSpec>;
auto held_prop_fill_role_colors(bool tablet,
                                QVector3D* out,
                                std::size_t max) -> std::uint32_t;
auto manacles_fill_role_colors(QVector3D* out, std::size_t max) -> std::uint32_t;

} // namespace Render::GL
