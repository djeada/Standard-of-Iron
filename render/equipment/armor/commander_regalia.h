#pragma once

#include <array>
#include <cstdint>

#include "render/cache/static_attachment_spec.h"
#include "render/frame/render_archetype.h"

namespace Render::GL {

enum class CommanderRegaliaStyle : std::uint8_t {
  Fabius,
  Scipio,
  Marcellus,
  Hanno,
  Hasdrubal,
  Hannibal,
};

struct CommanderRegaliaRoles {
  std::uint8_t belt;
  std::uint8_t strap;
  std::uint8_t metal;
};

auto commander_belt_archetype() -> const RenderArchetype&;

// The leather straps that hang from under his breastplate, over the tunic.
auto commander_regalia_archetype(CommanderRegaliaStyle style) -> const RenderArchetype&;

auto commander_regalia_make_static_attachments(CommanderRegaliaStyle style,
                                               std::uint16_t torso_socket_bone_index,
                                               const CommanderRegaliaRoles& roles)
    -> std::array<Render::Creature::StaticAttachmentSpec, 2>;

} // namespace Render::GL
