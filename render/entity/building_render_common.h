#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include "game/systems/building_collision_registry.h"
#include "game/systems/nation_id.h"
#include "render/entity/building_state.h"
#include "render/entity/registry.h"
#include "render/frame/render_archetype.h"

namespace Engine::Core {
class TransformComponent;
class UnitComponent;
} // namespace Engine::Core

namespace Render::GL {

// The visible wall footprint and roof profile in the same world frame.
struct BuildingSurface {
  Game::Systems::BuildingFootprint lot;
  Game::Systems::TurnedBox body;

  [[nodiscard]] auto roof_height(float x, float z) const -> float;
};

auto lot_surface(const Engine::Core::UnitComponent& unit,
                 const Engine::Core::TransformComponent& transform,
                 const Engine::Core::BuildingComponent* building) -> BuildingSurface;

// The ground a building takes, turned with it: what its walls stand on or, where that
// is more, all that is paved for it.
[[nodiscard]] auto building_plot(Game::Units::SpawnType type,
                                 const Engine::Core::TransformComponent& transform,
                                 const Engine::Core::BuildingComponent* building)
    -> Game::Systems::TurnedBox;

auto resolve_building_health_ratio(const DrawContext& ctx) -> float;

auto resolve_building_state(const DrawContext& ctx) -> BuildingState;
[[nodiscard]] auto building_greenery_is_cold(const DrawContext& ctx) -> bool;

auto building_state_transition_age(std::uint32_t entity_id, float now) -> float;
auto building_renderer_key(std::string_view nation_slug,
                           std::string_view building_type) -> std::string;
auto building_renderer_key(Game::Systems::NationID nation_id,
                           std::string_view building_type) -> std::string;
auto canonicalize_building_renderer_key(std::string_view renderer_key)
    -> std::string_view;
auto resolve_building_renderer_key(std::string_view renderer_key,
                                   std::string_view building_type,
                                   Game::Systems::NationID nation_id) -> std::string;

void submit_building_instance(ISubmitter& out,
                              const DrawContext& ctx,
                              const RenderArchetype& archetype,
                              std::span<const QVector3D> palette = {},
                              float tone_seed = 0.0F);
void submit_building_cylinder(ISubmitter& out,
                              const QMatrix4x4& model,
                              const QVector3D& start,
                              const QVector3D& end,
                              float radius,
                              const QVector3D& color,
                              Texture* texture,
                              float alpha = 1.0F);

auto select_nation_variant_renderer_key(std::string_view roman_key,
                                        std::string_view carthage_key,
                                        Game::Systems::NationID nation_id,
                                        std::string_view sepulcher_key = {})
    -> std::string_view;
void register_nation_variant_renderer(EntityRendererRegistry& registry,
                                      const std::string& public_key,
                                      std::string roman_key,
                                      std::string carthage_key,
                                      std::string sepulcher_key = {});

void register_building_renderer(EntityRendererRegistry& registry,
                                std::string_view nation_slug,
                                std::string_view building_type,
                                PresentedRenderFunc submit,
                                PresentationSystems extra = {});

void register_building_renderer(EntityRendererRegistry& registry,
                                std::string_view nation_slug,
                                std::string_view building_type,
                                RenderFunc func);

} // namespace Render::GL
