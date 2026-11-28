#pragma once

#include <array>
#include <cmath>
#include <deque>
#include <numbers>
#include <string>
#include <vector>

#include "render/equipment/equipment_cache_key.h"
#include "render/equipment/generated_equipment.h"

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

  std::array<GeneratedEquipmentPrimitive, 1> const primitives{{
      generated_cone(QVector3D(0.0F, 0.0F, 0.0F),
                     QVector3D(0.0F, 1.0F, 0.0F),
                     base_radius,
                     k_arrow_head_slot,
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

// Unit feather profile runs from the nock at y = 0 toward the point at y = 1.
inline auto arrow_feathers_mesh() -> Mesh* {
  static const auto mesh = [] {
    std::vector<Vertex> vertices;
    std::vector<unsigned int> indices;
    for (int vane = 0; vane < 3; ++vane) {
      float const angle =
          static_cast<float>(vane) * 2.0F * std::numbers::pi_v<float> / 3.0F;
      QVector3D const radial(std::cos(angle), 0.0F, std::sin(angle));
      QVector3D const normal(-radial.z(), 0.0F, radial.x());
      std::array const corners{QVector3D{},
                               radial + QVector3D(0, 0.12F, 0),
                               radial * 0.70F + QVector3D(0, 0.62F, 0),
                               QVector3D(0, 1, 0)};
      for (float side : {1.0F, -1.0F}) {
        auto const base = static_cast<unsigned int>(vertices.size());
        for (const auto& p : corners) {
          vertices.push_back({{p.x(), p.y(), p.z()},
                              {normal.x() * side, 0.0F, normal.z() * side},
                              {}});
        }
        if (side > 0.0F) {
          indices.insert(indices.end(),
                         {base, base + 1, base + 2, base, base + 2, base + 3});
        } else {
          indices.insert(indices.end(),
                         {base, base + 2, base + 1, base, base + 3, base + 2});
        }
      }
    }
    return std::make_unique<Mesh>(vertices, indices);
  }();
  return mesh.get();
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
