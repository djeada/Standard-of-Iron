#pragma once

#include <QVector3D>

#include <cstddef>
#include <cstdint>
#include <span>

#include "render/geom/props/prop_mesh_builder.h"
#include "render/geom/sculpt/field.h"

// Turns carved solids into the triangles a prop is drawn with.
namespace Render::GL::Sculpt {

// What a surface is made of. It travels to the shader in the length of the
// normal, together with how open the spot is to the sky: a length between
// material + 0.5 and material + 1 is that material from buried to exposed.
enum class Material : std::uint8_t {
  Stone = 0,
  // Gilded.
  Bronze = 1,
  Iron = 2,
  // Lit only while it is dark.
  Flame = 3,
  // Undressed stone; assets/shaders/include/carved_surface.glsl lays the courses.
  Masonry = 4,
  Plaster = 5,
  // Roof tiles and pots.
  Clay = 6,
  Timber = 7,
  Earth = 8,
  Leaf = 9,
  Bone = 10,
  // Dressed blocks; their joints come from the shader too.
  Ashlar = 11,
  Bark = 12,
  // Bare wood whose grain runs along x.
  Heartwood = 13,
  // A statue's bronze: brown where it is touched, green where the rain runs.
  Cast = 14,
  // The blue fire of the dead and of Carthage; see render/frame/fire.h.
  SoulFlame = 15
};

[[nodiscard]] auto
tagged_normal(const QVector3D& normal, Material material, float openness) -> QVector3D;

struct Carving {
  Field solid;
  QVector3D low;
  QVector3D high;
  // The size of the smallest detail that survives.
  float grain{0.012F};
  // The triangles it may cost once flat stretches are thinned out. None at all
  // makes it a stand-in, which shades its neighbours and is never drawn.
  int triangles{1000};
  Material material{Material::Stone};
  // No spot is shaded as less open than this. Faces are kept clean: dirt in the
  // corners of eyes and mouths turns a portrait into a mask.
  float least{0.0F};
};

struct Mesh {
  BackendPipelines::PropMeshVerts vertices;
  BackendPipelines::PropMeshIndices indices;
};

// Everything `carvings` add up to; they have to outlive the result. Each is only
// asked about near its own box, which is what makes shading a monument of many
// parts affordable.
[[nodiscard]] auto all_of(std::span<const Carving> carvings) -> Field;

// The same, standing on the ground.
[[nodiscard]] auto on_ground(Field solid) -> Field;

// How open to the sky a spot on the surface of `everything` is: near 0 at the
// bottom of a fold, about 0.8 on open stone and up to 1 along a worn edge.
[[nodiscard]] auto openness(const Field& everything,
                            const QVector3D& position,
                            const QVector3D& normal) -> float;

// Carves one solid into `mesh`. `everything` is the finished monument: it
// shades the crevices, and stone buried inside it is left out.
void carve(Mesh& mesh, const Carving& carving, const Field& everything);

void carve_all(Mesh& mesh, std::span<const Carving> carvings, const Field& everything);

// Shades vertices that were built by hand from `first` on, whose normals still
// have unit length. Light finds its way round something thin: none of it is less
// open than `least`.
void weather(Mesh& mesh,
             std::size_t first,
             Material material,
             const Field& everything,
             float least = 0.0F);

} // namespace Render::GL::Sculpt
