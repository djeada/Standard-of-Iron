#pragma once

#include <array>
#include <cstdint>
#include <deque>
#include <string>
#include <string_view>
#include <utility>

#include "render/equipment/equipment_cache_key.h"
#include "render/equipment/generated_equipment.h"
#include "render/equipment/weapons/weapon_forge.h"

namespace Render::GL {

enum ArrowPaletteSlot : std::uint8_t {
  k_arrow_shaft_slot = 0U,
  k_arrow_head_slot = 1U,
  k_arrow_fletching_slot = 2U,
};

inline auto quantize_arrow_value(float value) -> int {
  return equipment_key(value);
}

inline auto arrow_shaft_archetype(float radius,
                                  int material_id,
                                  std::string_view debug_prefix = "arrow_shaft")
    -> const RenderArchetype& {
  struct CachedArchetype {
    int radius_key{0};
    int material_id{0};
    RenderArchetype archetype;
  };

  static std::deque<CachedArchetype> cache;
  int const radius_key = quantize_arrow_value(radius);
  for (const auto& entry : cache) {
    if (entry.radius_key == radius_key && entry.material_id == material_id) {
      return entry.archetype;
    }
  }

  std::array<GeneratedEquipmentPrimitive, 1> const primitives{{
      generated_cylinder(QVector3D(0.0F, 0.0F, 0.0F),
                         QVector3D(0.0F, 1.0F, 0.0F),
                         radius,
                         k_arrow_shaft_slot,
                         1.0F,
                         material_id),
  }};
  cache.push_back({radius_key,
                   material_id,
                   build_generated_equipment_archetype(
                       std::string(debug_prefix) + "_" + std::to_string(radius_key) +
                           "_" + std::to_string(material_id),
                       primitives)});
  return cache.back().archetype;
}

// A unit arrowhead: a ridged leaf from its socket at y = 0 to the point at
// y = 1, one unit to either side.
inline auto arrow_point_mesh() -> Mesh* {
  static const ForgedWeapon point = [] {
    WeaponForge forge{{0.0F, 0.0F, 1.0F}};
    forge.draw_out(0U,
                   ForgeStock::Blade,
                   {{{0.0F, 0.00F, 0.0F}, 0.44F, 0.44F},
                    {{0.0F, 0.16F, 0.0F}, 0.50F, 0.46F},
                    {{0.0F, 0.36F, 0.0F}, 1.00F, 0.46F},
                    {{0.0F, 0.64F, 0.0F}, 0.70F, 0.38F},
                    {{0.0F, 1.00F, 0.0F}, 0.00F, 0.00F}});
    return std::move(forge).finish("arrow_point");
  }();
  return point.meshes.front().get();
}

inline auto arrow_head_archetype(float base_radius,
                                 int material_id,
                                 std::string_view debug_prefix = "arrow_head")
    -> const RenderArchetype& {
  struct CachedArchetype {
    int radius_key{0};
    int material_id{0};
    RenderArchetype archetype;
  };

  static std::deque<CachedArchetype> cache;
  int const radius_key = quantize_arrow_value(base_radius);
  for (const auto& entry : cache) {
    if (entry.radius_key == radius_key && entry.material_id == material_id) {
      return entry.archetype;
    }
  }

  RenderArchetypeBuilder builder{std::string(debug_prefix) + "_" +
                                 std::to_string(radius_key) + "_" +
                                 std::to_string(material_id)};
  QMatrix4x4 scale;
  scale.scale(base_radius, 1.0F, base_radius);
  builder.add_palette_mesh(
      arrow_point_mesh(), scale, k_arrow_head_slot, nullptr, 1.0F, material_id);
  cache.push_back({radius_key, material_id, std::move(builder).build()});
  return cache.back().archetype;
}

// Feathers on a shaft, two crossed vanes from the nock along `along`.
inline void fletch(WeaponForge& forge,
                   std::uint8_t slot,
                   const QVector3D& nock,
                   const QVector3D& along,
                   float radius) {
  for (auto const& [reach, depth] : {std::pair{1.0F, 0.10F}, std::pair{0.10F, 1.0F}}) {
    auto const vane = [&](float t, float height) {
      return ForgeCut{
          nock + along * t, radius * reach * height, radius * depth * height};
    };
    forge.draw_out(
        slot,
        ForgeStock::Blade,
        {vane(0.0F, 0.30F), vane(0.12F, 1.0F), vane(0.62F, 0.70F), vane(1.0F, 0.0F)});
  }
}

// Feathers one unit long, one unit to either side, the nock at y = 0.
inline auto arrow_feathers_mesh() -> Mesh* {
  static const ForgedWeapon feathers = [] {
    WeaponForge forge{{0.0F, 0.0F, 1.0F}};
    fletch(forge, 0U, {}, {0.0F, 1.0F, 0.0F}, 1.0F);
    return std::move(forge).finish("arrow_feathers");
  }();
  return feathers.meshes.front().get();
}

inline auto arrow_fletching_archetype(float base_radius,
                                      int material_id,
                                      std::string_view debug_prefix = "arrow_fletching")
    -> const RenderArchetype& {
  struct CachedArchetype {
    int radius_key{0};
    int material_id{0};
    RenderArchetype archetype;
  };

  static std::deque<CachedArchetype> cache;
  int const radius_key = quantize_arrow_value(base_radius);
  for (const auto& entry : cache) {
    if (entry.radius_key == radius_key && entry.material_id == material_id) {
      return entry.archetype;
    }
  }

  RenderArchetypeBuilder builder{std::string(debug_prefix) + "_" +
                                 std::to_string(radius_key) + "_" +
                                 std::to_string(material_id)};
  QMatrix4x4 scale;
  scale.scale(base_radius, 1.0F, base_radius);
  builder.add_palette_mesh(
      arrow_feathers_mesh(), scale, k_arrow_fletching_slot, nullptr, 1.0F, material_id);
  cache.push_back({radius_key, material_id, std::move(builder).build()});
  return cache.back().archetype;
}

} // namespace Render::GL
