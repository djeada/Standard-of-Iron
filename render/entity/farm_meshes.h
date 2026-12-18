#pragma once

#include <QVector3D>

#include <cstdint>

namespace Render::GL {
class BuildingArchetypeDesc;
class Mesh;
class RenderArchetypeBuilder;

// Shared unit shapes, stretched between the endpoints of a building part.
namespace FarmMesh {
// Negative U selects the straw gradient. Only -1 bends in building_merged.vert.
inline constexpr float k_flexible_u = -1.0F;
inline constexpr float k_bundled_u = -2.0F;

auto stem() -> Mesh*;
auto leaf() -> Mesh*;
auto ear() -> Mesh*;
auto awns() -> Mesh*;
auto ridge() -> Mesh*;

// The same tied bundle is baked into the farm and carried by its workers.
struct Sheaf {
  QVector3D foot;
  QVector3D head;
  float radius;

  void add_to(BuildingArchetypeDesc& desc,
              const QVector3D& straw,
              const QVector3D& twine) const;
  void add_to(RenderArchetypeBuilder& builder,
              std::uint8_t straw_slot,
              std::uint8_t twine_slot) const;
};
} // namespace FarmMesh
} // namespace Render::GL
