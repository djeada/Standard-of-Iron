#pragma once

#include <QVector3D>

#include <cstddef>
#include <cstdint>

#include "render/cache/static_attachment_spec.h"
#include "render/frame/palette.h"

namespace Render::GL {

struct QuiverRenderConfig {
  QVector3D fletching_color{0.60F, 0.20F, 0.20F};
  float quiver_radius = 0.08F;
};

inline constexpr std::uint32_t k_quiver_role_count = 3;

auto quiver_fill_role_colors(const HumanoidPalette& palette,
                             const QuiverRenderConfig& config,
                             QVector3D* out,
                             std::size_t max) -> std::uint32_t;

// A quiver on the right hip with its sheaf of arrows.
auto quiver_make_static_attachment(const QuiverRenderConfig& config,
                                   std::uint16_t socket_bone_index,
                                   std::uint8_t base_role_byte)
    -> Render::Creature::StaticAttachmentSpec;

} // namespace Render::GL
