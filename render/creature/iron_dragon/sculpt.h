#pragma once

#include <QVector3D>

#include <initializer_list>
#include <memory>
#include <vector>

#include "render/creature/sepulcher_palette.h"
#include "render/frame/material_classification.h"
#include "render/geom/mesh.h"

namespace Render::GL::IronDragon {
using V = QVector3D;
using namespace Sepulcher;

inline constexpr V k_ivory{.827F, .772F, .630F};
inline constexpr V k_patina{.157F, .196F, .218F};
inline constexpr V k_bronze{.555F, .337F, .159F};
inline constexpr V k_cinder{1.F, .27F, .032F};
inline constexpr V k_ember{1.F, .68F, .135F};
inline constexpr V k_marrow{.383F, .142F, .105F};
inline constexpr V k_membrane{.258F, .128F, .123F};

struct Surface {
  std::unique_ptr<Mesh> mesh;
  V colour;
  int material;
};

using Joint = std::vector<Surface>;

struct Section {
  float z;
  float y;
  float width;
  float height;
};

// Bake one immutable mesh per joint and material. Curved bones share vertices
// along the length of the shaft, plates retain sharp facets at the edges.
class Sculpt {
public:
  void triangle(V a, V b, V c);
  void sheet(V a, V b, V c);
  void loft(std::initializer_list<Section> sections);
  void bead(V centre, V radii, int sides = 10, int rings = 6);
  void taper(V a, V b, float root, float tip = .003F, int sides = 8);
  void curve(
      V a, V control, V b, float root, float tip = .003F, int steps = 5, int sides = 8);
  void attach(Joint& joint, V colour, int material = k_material_metal) const;

private:
  auto vertex(V p, V n) -> unsigned;
  void join(unsigned start, int sides);
  std::vector<Vertex> m_vertices;
  std::vector<unsigned> m_indices;
};

auto skull(bool full) -> Joint;
auto jaw(bool full) -> Joint;

} // namespace Render::GL::IronDragon
