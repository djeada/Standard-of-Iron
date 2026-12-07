#include "render/geom/props/graveyard_mesh.h"

#include <QVector3D>

#include <array>
#include <cmath>
#include <cstddef>

namespace Render::GL::BackendPipelines {

namespace {

// As with the abandoned home, the length of a normal tags the material before
// the shader normalises it: half length reads as old timber and iron, dark.
void tag_as_dark(PropMeshVerts& verts, std::size_t first) {
  for (std::size_t i = first; i < verts.size(); ++i) {
    verts[i].second *= 0.5F;
  }
}

struct Stele {
  float x;
  float z;
  float height;
  float half_width;
  float lean_x;
  float lean_z;
};

void append_stele(GraveyardMeshData& mesh, const Stele& stele) {
  QVector3D const foot(stele.x, -0.04F, stele.z);
  QVector3D const head(stele.x + stele.lean_x, stele.height, stele.z + stele.lean_z);
  append_oriented_box(
      mesh.vertices, mesh.indices, foot, head, stele.half_width, 0.050F);
  // A rounded shoulder and a small finial make the silhouette read as a
  // headstone rather than a post.
  QVector3D const up = (head - foot).normalized();
  append_oriented_box(mesh.vertices,
                      mesh.indices,
                      head,
                      head + up * 0.060F,
                      stele.half_width * 0.72F,
                      0.046F);
  append_oriented_box(mesh.vertices,
                      mesh.indices,
                      head + up * 0.060F,
                      head + up * 0.105F,
                      stele.half_width * 0.36F,
                      0.040F);
}

void append_mound(GraveyardMeshData& mesh, float cx, float cz) {
  append_prop_frustum(mesh.vertices,
                      mesh.indices,
                      cx,
                      -0.03F,
                      cz,
                      0.20F,
                      0.40F,
                      0.11F,
                      0.30F,
                      0.11F,
                      10);
  for (int stone = 0; stone < 7; ++stone) {
    float const t = static_cast<float>(stone) / 6.0F;
    float const side = stone % 2 == 0 ? -1.0F : 1.0F;
    float const x = cx + side * 0.225F;
    float const z = cz - 0.34F + 0.68F * t;
    append_box(
        mesh.vertices,
        mesh.indices,
        {x - 0.040F, -0.02F, z - 0.050F},
        {x + 0.040F, 0.050F + 0.020F * std::fabs(std::sin(t * 9.0F)), z + 0.050F});
  }
}

} // namespace

auto build_graves_mesh() -> GraveyardMeshData {
  GraveyardMeshData mesh;

  constexpr std::array<Stele, 7> k_stelae{{
      {-0.72F, -0.62F, 0.62F, 0.150F, 0.050F, -0.015F},
      {-0.06F, -0.70F, 0.46F, 0.130F, -0.085F, 0.020F},
      {0.66F, -0.58F, 0.74F, 0.140F, 0.015F, 0.090F},
      {-0.62F, 0.34F, 0.38F, 0.120F, -0.040F, -0.060F},
      {0.12F, 0.26F, 0.56F, 0.145F, 0.110F, 0.010F},
      {0.76F, 0.42F, 0.34F, 0.110F, -0.020F, 0.070F},
      {-0.22F, 0.86F, 0.30F, 0.100F, 0.060F, -0.030F},
  }};
  for (const auto& stele : k_stelae) {
    append_stele(mesh, stele);
  }

  append_mound(mesh, -0.72F, -0.18F);
  append_mound(mesh, -0.02F, -0.28F);
  append_mound(mesh, 0.68F, -0.14F);

  // A fallen slab, cracked in two, lying where it dropped.
  append_oriented_box(mesh.vertices,
                      mesh.indices,
                      {0.28F, 0.020F, 0.66F},
                      {0.56F, 0.050F, 0.80F},
                      0.130F,
                      0.040F);
  append_oriented_box(mesh.vertices,
                      mesh.indices,
                      {0.60F, 0.030F, 0.84F},
                      {0.82F, 0.005F, 0.92F},
                      0.120F,
                      0.040F);

  // A broken column over an older, richer burial.
  append_box(
      mesh.vertices, mesh.indices, {-0.98F, -0.03F, 0.62F}, {-0.70F, 0.07F, 0.90F});
  append_vert_prism(
      mesh.vertices, mesh.indices, -0.84F, 0.07F, 0.76F, 0.085F, 0.44F, 8);
  append_oriented_box(mesh.vertices,
                      mesh.indices,
                      {-0.84F, 0.50F, 0.76F},
                      {-0.81F, 0.58F, 0.74F},
                      0.060F,
                      0.055F);
  return mesh;
}

auto build_mausoleum_mesh() -> GraveyardMeshData {
  GraveyardMeshData mesh;
  auto box = [&mesh](float x0, float y0, float z0, float x1, float y1, float z1) {
    append_box(mesh.vertices, mesh.indices, {x0, y0, z0}, {x1, y1, z1});
  };

  // Three steps up to the threshold.
  box(-1.00F, -0.04F, -1.05F, 1.00F, 0.08F, 1.00F);
  box(-0.92F, 0.08F, -0.98F, 0.92F, 0.16F, 0.88F);
  box(-0.84F, 0.16F, -0.92F, 0.84F, 0.24F, 0.76F);

  // Cella walls, with the doorway left open at the front.
  box(-0.74F, 0.24F, -0.86F, 0.74F, 1.16F, -0.72F);
  box(-0.74F, 0.24F, -0.72F, -0.60F, 1.16F, 0.60F);
  box(0.60F, 0.24F, -0.72F, 0.74F, 1.16F, 0.60F);
  box(-0.60F, 0.24F, 0.46F, -0.28F, 1.16F, 0.60F);
  box(0.28F, 0.24F, 0.46F, 0.60F, 1.16F, 0.60F);
  box(-0.28F, 0.94F, 0.46F, 0.28F, 1.16F, 0.60F);

  // Pilasters and the two columns of the porch.
  for (float const x : {-0.74F, 0.74F}) {
    box(x - 0.07F, 0.24F, -0.90F, x + 0.07F, 1.16F, -0.74F);
    box(x - 0.07F, 0.24F, 0.54F, x + 0.07F, 1.16F, 0.68F);
  }
  for (float const x : {-0.44F, 0.44F}) {
    append_vert_prism(mesh.vertices, mesh.indices, x, 0.24F, 0.70F, 0.075F, 0.84F, 10);
    box(x - 0.11F, 1.08F, 0.60F, x + 0.11F, 1.16F, 0.80F);
    box(x - 0.11F, 0.24F, 0.60F, x + 0.11F, 0.29F, 0.80F);
  }

  // Architrave, cornice and a gabled roof built of narrowing courses.
  box(-0.84F, 1.16F, -0.94F, 0.84F, 1.28F, 0.82F);
  box(-0.92F, 1.28F, -1.00F, 0.92F, 1.34F, 0.88F);
  constexpr int k_courses = 7;
  for (int course = 0; course < k_courses; ++course) {
    float const t = static_cast<float>(course) / static_cast<float>(k_courses);
    float const half = 0.84F * (1.0F - t);
    float const y = 1.34F + 0.065F * static_cast<float>(course);
    box(-half, y, -0.94F, half, y + 0.065F, 0.82F);
  }
  box(-0.06F, 1.79F, 0.70F, 0.06F, 1.98F, 0.82F);
  box(-0.05F, 1.79F, -0.94F, 0.05F, 1.88F, -0.84F);

  // The black inside and the iron grille across it.
  auto const dark_first = mesh.vertices.size();
  box(-0.28F, 0.24F, 0.10F, 0.28F, 0.94F, 0.18F);
  for (int bar = 0; bar < 5; ++bar) {
    float const x = -0.22F + 0.11F * static_cast<float>(bar);
    float const top = bar == 3 ? 0.62F : 0.92F;
    box(x - 0.012F, 0.24F, 0.54F, x + 0.012F, top, 0.565F);
  }
  box(-0.28F, 0.70F, 0.535F, 0.28F, 0.725F, 0.57F);

  // Bronze fire bowls on short pedestals beside the steps.
  for (float const x : {-k_mausoleum_bowl_x, k_mausoleum_bowl_x}) {
    append_vert_prism(
        mesh.vertices, mesh.indices, x, 0.0F, k_mausoleum_bowl_z, 0.055F, 0.46F, 8);
    append_prop_frustum(mesh.vertices,
                        mesh.indices,
                        x,
                        0.46F,
                        k_mausoleum_bowl_z,
                        0.07F,
                        0.07F,
                        0.17F,
                        0.17F,
                        k_mausoleum_bowl_height - 0.46F,
                        10);
  }
  tag_as_dark(mesh.vertices, dark_first);
  return mesh;
}

} // namespace Render::GL::BackendPipelines
