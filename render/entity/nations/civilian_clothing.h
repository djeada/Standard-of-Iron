#pragma once

#include <cstdint>

#include "render/cache/static_attachment_spec.h"

namespace Render::GL {
struct RenderArchetype;

namespace CivilianClothing {

auto waist_wrap(bool carthage, bool feminine) -> const RenderArchetype&;
auto mantle(bool carthage, bool feminine = false) -> const RenderArchetype&;

auto fit(const RenderArchetype& garment,
         std::uint16_t chest,
         std::uint8_t base_role) -> Render::Creature::StaticAttachmentSpec;

} // namespace CivilianClothing
} // namespace Render::GL
