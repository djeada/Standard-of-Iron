#include "building_spawn_setup.h"

#include <string>

#include "../core/component_structures.h"
#include "../core/entity.h"
#include "../core/world.h"
#include "../systems/troop_profile_service.h"
#include "../visuals/building_asset_key.h"
#include "building_body.h"

namespace Game::Units {

auto add_building_renderable(Engine::Core::Entity& entity,
                             Game::Systems::NationID nation_id,
                             std::string_view building_type,
                             std::string_view visual_style)
    -> Engine::Core::RenderableComponent* {
  auto* renderable = entity.add_component<Engine::Core::RenderableComponent>();
  if (renderable == nullptr) {
    return nullptr;
  }

  renderable->visible = true;
  renderable->renderer_id =
      Game::Visuals::styled_building_asset_key(nation_id, building_type, visual_style);

  auto* building =
      Engine::Core::get_or_add_component<Engine::Core::BuildingComponent>(entity);
  if (building != nullptr) {
    building->original_nation_id = nation_id;
    building->visual_style = std::string(visual_style);
  }

  return renderable;
}

auto building_transform_scale(std::string_view building_type) -> QVector3D {
  auto const scale = building_spawn_scale(building_type);
  return {scale.horizontal, scale.vertical, scale.horizontal};
}

auto construction_spawn_type(const std::string& product_type)
    -> std::optional<SpawnType> {
  const auto type = spawn_typeFromString(product_type);
  return type && (is_building_spawn(*type) || is_siege_engine_spawn(*type))
             ? type
             : std::nullopt;
}

auto set_construction_ghost_visuals(Engine::Core::World& world,
                                    Engine::Core::Entity& entity,
                                    Engine::Core::TransformComponent& transform,
                                    Game::Systems::NationID nation_id,
                                    const std::string& product_type) -> bool {
  const auto type = construction_spawn_type(product_type);
  if (!type) {
    return false;
  }
  if (is_building_spawn(*type)) {
    const auto building_type = spawn_type_name(*type);
    const auto scale = building_transform_scale(building_type);
    transform.scale = {scale.x(), scale.y(), scale.z()};
    auto* renderable = add_building_renderable(entity, nation_id, building_type);
    if (renderable == nullptr) {
      return false;
    }
    renderable->visible = false;
    return true;
  }

  auto* renderable = world.emplace<Engine::Core::RenderableComponent>(entity.get_id());
  if (renderable == nullptr) {
    return false;
  }
  const auto& visuals = Game::Systems::TroopProfileService::instance()
                            .get_profile_ref(nation_id, *spawn_typeToTroopType(*type))
                            .visuals;
  const float scale = visuals.render_scale;
  transform.scale = {scale, scale, scale};
  renderable->renderer_id = visuals.renderer_id;
  renderable->visible = false;
  return true;
}

} // namespace Game::Units
