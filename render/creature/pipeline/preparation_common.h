#pragma once

#include <QMatrix4x4>
#include <QVector3D>

#include <cstdint>
#include <optional>

#include "render/creature/pipeline/creature_render_state.h"
#include "render/creature/pose_intent_enum.h"
#include "render/creature/render_request.h"

namespace Engine::Core {
class UnitComponent;
}

namespace Render::GL {
struct DrawContext;
} // namespace Render::GL

namespace Game::Map {
class TerrainService;
} // namespace Game::Map

namespace Render::Creature::Pipeline {

[[nodiscard]] auto
pass_intent_from_ctx(const Render::GL::DrawContext& ctx) noexcept -> RenderPassIntent;

[[nodiscard]] auto
derive_unit_seed(const Render::GL::DrawContext& ctx,
                 const Engine::Core::UnitComponent* unit) noexcept -> std::uint32_t;

[[nodiscard]] auto
bind_palette_for_kind(CreatureKind kind) noexcept -> std::span<const QMatrix4x4>;

[[nodiscard]] auto
palette_contact_y(CreatureKind kind,
                  std::span<const QMatrix4x4> skin_palette) noexcept -> float;

[[nodiscard]] auto
palette_foot_contact_y(CreatureKind kind,
                       std::span<const QMatrix4x4> skin_palette) noexcept -> float;

[[nodiscard]] auto
creature_kind_for_bpat_species(std::uint32_t species_id) noexcept -> CreatureKind;

[[nodiscard]] auto
sample_terrain_height_or_fallback(const Game::Map::TerrainService& terrain,
                                  float world_x,
                                  float world_z,
                                  float fallback_y) noexcept -> float;

[[nodiscard]] auto model_world_origin(const QMatrix4x4& model) noexcept -> QVector3D;

[[nodiscard]] auto make_runtime_prewarm_ctx(const Render::GL::DrawContext& ctx) noexcept
    -> Render::GL::DrawContext;

// Only the clip contact is in skeleton units. The entity offset and the
// elevation of the soldier's support are already in world metres.
auto ground_model_contact_to_surface(const Game::Map::TerrainService& terrain,
                                     QMatrix4x4& model,
                                     float local_contact_y,
                                     float y_scale = 1.0F,
                                     float entity_ground_offset = 0.0F,
                                     float elevation = 0.0F) noexcept -> float;

auto ground_model_to_terrain(const Game::Map::TerrainService& terrain,
                             QMatrix4x4& model,
                             float world_y_offset = 0.0F) noexcept -> float;

void set_model_world_y(QMatrix4x4& model, float world_y) noexcept;

} // namespace Render::Creature::Pipeline
