#pragma once

#include <QMatrix4x4>

#include <cstdint>

#include "render/entity/registry.h"

namespace Engine::Core {
class Entity;
}

namespace Render::GL::Carthage {

auto elephant_anatomy_seed(const Engine::Core::Entity& entity) -> std::uint32_t;

// Where the boards of the howdah are when the elephant is drawn like this.
[[nodiscard]] auto howdah_floor(const DrawContext& ctx) -> QMatrix4x4;

void register_elephant_renderer(EntityRendererRegistry& registry);

} // namespace Render::GL::Carthage
