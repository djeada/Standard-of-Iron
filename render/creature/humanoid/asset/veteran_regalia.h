#pragma once

#include <QVector3D>

#include <cstdint>

#include "render/creature/render_request.h"

namespace Game::Systems {
enum class NationID : std::uint8_t;
}

namespace Render::Humanoid {

[[nodiscard]] auto veteran_dye(Game::Systems::NationID nation) -> QVector3D;

[[nodiscard]] auto veteran_archetype(Creature::ArchetypeId base,
                                     Game::Systems::NationID nation,
                                     bool overhead_shield) -> Creature::ArchetypeId;

} // namespace Render::Humanoid
