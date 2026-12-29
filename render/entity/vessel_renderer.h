#pragma once

#include <QVector3D>

#include <string_view>

#include "game/visuals/vessels.h"

namespace Render::GL {

struct DrawContext;
class EntityRendererRegistry;

inline constexpr std::string_view k_vessel_renderer =
    Game::Visuals::Vessels::k_renderer;

// Where whoever steers a boat has his feet at one frame's moment: the boards at the
// helm, which rock with it.
[[nodiscard]] auto vessel_helm(const DrawContext& ctx) -> QVector3D;

void register_vessel_renderer(EntityRendererRegistry& registry);

} // namespace Render::GL
