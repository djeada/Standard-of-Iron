#pragma once

#include <QVector3D>

#include <cstdint>
#include <span>
#include <string_view>

#include "render/entity/building_render_common.h"
#include "render/entity/building_torches.h"
#include "render/entity/home_yard.h"
#include "render/entity/registry.h"
#include "render/entity/town_palette.h"

namespace Engine::Core {
class Entity;
}

namespace Render::GL {

[[nodiscard]] auto home_placement_seed(float world_x,
                                       float world_z,
                                       std::uint32_t fallback) -> std::uint32_t;

[[nodiscard]] auto home_tint_pick(std::uint32_t seed, std::size_t count) -> std::size_t;
[[nodiscard]] auto home_tint_jitter(std::uint32_t seed) -> float;

struct HomeRendererConfig {
  std::string_view nation_slug;
  TownPaletteResolver palette{nullptr};
  BuildingSelectionStyle selection;
  std::span<const TorchMount> torches{};
};

void register_home_renderer_variant(EntityRendererRegistry& registry,
                                    const HomeRendererConfig& config);

} // namespace Render::GL
