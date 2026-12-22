#pragma once

#include <QVector3D>

#include <cstddef>
#include <cstdint>

#include "render/cache/static_attachment_spec.h"
#include "render/creature/humanoid/runtime/humanoid_renderer.h"
#include "render/frame/render_archetype.h"

namespace Render::GL {

// The breastplates a commander is known by, sculpted over the tunic he wears.
enum class CommanderCuirassStyle : std::uint8_t {
  // A consul's muscled bronze, an eagle under the breast.
  RomanMuscle,
  // The Punic triple-disc plate: three ribbed bosses and a palm.
  PunicTripleDisc,
};

inline constexpr std::uint32_t k_commander_cuirass_role_count = 4U;

auto commander_cuirass_archetype(CommanderCuirassStyle style) -> const RenderArchetype&;

auto commander_cuirass_fill_role_colors(CommanderCuirassStyle style,
                                        const HumanoidPalette& palette,
                                        QVector3D* out,
                                        std::size_t max) -> std::uint32_t;

auto commander_cuirass_make_static_attachment(CommanderCuirassStyle style,
                                              std::uint16_t torso_socket_bone_index,
                                              std::uint8_t base_role_byte)
    -> Render::Creature::StaticAttachmentSpec;

} // namespace Render::GL
