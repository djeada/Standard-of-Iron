#pragma once

#include <QVector3D>

#include <optional>
#include <string>
#include <string_view>

#include "../systems/nation_id.h"
#include "spawn_type.h"

namespace Engine::Core {
class Entity;
class RenderableComponent;
class TransformComponent;
class World;
} // namespace Engine::Core

namespace Game::Units {

auto add_building_renderable(Engine::Core::Entity& entity,
                             Game::Systems::NationID nation_id,
                             std::string_view building_type,
                             std::string_view visual_style = {})
    -> Engine::Core::RenderableComponent*;

auto building_transform_scale(std::string_view building_type) -> QVector3D;

[[nodiscard]] auto
construction_spawn_type(const std::string& product_type) -> std::optional<SpawnType>;

[[nodiscard]] auto
set_construction_ghost_visuals(Engine::Core::World& world,
                               Engine::Core::Entity& entity,
                               Engine::Core::TransformComponent& transform,
                               Game::Systems::NationID nation_id,
                               const std::string& product_type) -> bool;

} // namespace Game::Units
