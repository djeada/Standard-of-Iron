#include "render/entity/pottery.h"

#include <array>
#include <cmath>
#include <memory>
#include <numbers>
#include <vector>

#include "render/entity/turned_profile.h"
#include "render/geom/shared_geometry_cache.h"

namespace Render::GL {
namespace {

// Transport shapes follow the Greco-Italic and Van der Werff 3 families.
// The former has a broken shoulder and a projecting triangular rim. The
// latter carries its width higher, with small ear handles set on the body.
constexpr std::array<ProfileRing, 14> k_italic{{
    {0, .14F},
    {.085F, .19F},
    {.29F, .63F},
    {.48F, .91F},
    {.60F, 1},
    {.67F, 1},
    {.72F, .87F},
    {.77F, .45F},
    {.81F, .365F},
    {.926F, .36F},
    {.97F, .53F},
    {1, .49F},
    {1, .30F},
    {.90F, .28F},
}};
constexpr std::array<ProfileRing, 14> k_punic{{
    {0, .14F},
    {.068F, .20F},
    {.235F, .89F},
    {.305F, .98F},
    {.46F, 1},
    {.69F, 1},
    {.81F, .96F},
    {.865F, .82F},
    {.908F, .47F},
    {.936F, .42F},
    {.95F, .57F},
    {1, .59F},
    {1, .35F},
    {.91F, .325F},
}};
constexpr std::array<ProfileRing, 14> k_water{{
    {0, .49F},
    {.05F, .52F},
    {.08F, .46F},
    {.205F, .76F},
    {.38F, .965F},
    {.47F, 1},
    {.56F, 1},
    {.66F, .91F},
    {.745F, .60F},
    {.79F, .37F},
    {.93F, .36F},
    {.985F, .55F},
    {1, .30F},
    {.89F, .29F},
}};
constexpr std::array<ProfileRing, 13> k_store{{
    {0, .55F},
    {.05F, .60F},
    {.16F, .78F},
    {.34F, .96F},
    {.48F, 1},
    {.59F, 1},
    {.74F, .91F},
    {.855F, .70F},
    {.885F, .56F},
    {.93F, .68F},
    {1, .65F},
    {1, .48F},
    {.84F, .47F},
}};
constexpr std::array<ProfileRing, 9> k_planter{{
    {0, .54F},
    {.09F, .61F},
    {.17F, .59F},
    {.61F, .83F},
    {.78F, .86F},
    {.808F, 1},
    {.97F, .98F},
    {1, .81F},
    {.74F, .75F},
}};

template <VesselForm Form>
auto shell() -> Mesh* {
  static auto* mesh = SharedGeometryCache::instance().get_or_build(
      geometry_key("pottery/shell", static_cast<unsigned>(Form)), [] {
        if constexpr (Form == VesselForm::Italic) {
          return turned_profile(k_italic);
        } else if constexpr (Form == VesselForm::Punic) {
          return turned_profile(k_punic);
        } else if constexpr (Form == VesselForm::WaterJar) {
          return turned_profile(k_water, 10);
        } else if constexpr (Form == VesselForm::StoreJar) {
          return turned_profile(k_store, 10);
        } else {
          return turned_profile(k_planter, 8);
        }
      });
  return mesh;
}

// Shelf ware repeats many times per shop. Keep the lip, shoulders and
// recessed mouth, but spend fewer triangles on the sides.
auto shelf_jar() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("pottery/shelf"), [] {
        constexpr std::array<ProfileRing, 9> rings{{
            {0, .54F},
            {.12F, .72F},
            {.35F, .97F},
            {.47F, 1},
            {.59F, 1},
            {.855F, .60F},
            {.97F, .71F},
            {1, .48F},
            {.84F, .47F},
        }};
        return turned_profile(rings, 8);
      });
  return mesh;
}

// Use exactly the same angular subdivision as the belly. Ordinary cylinder
// LODs can cut through a painted stripe and break it into separate dashes.
template <unsigned Sides>
auto slip_band() -> Mesh* {
  static auto* mesh = SharedGeometryCache::instance().get_or_build(
      geometry_key("pottery/slip", Sides), [] {
        constexpr std::array<ProfileRing, 2> rings{{{0, 1}, {1, 1}}};
        return turned_profile(rings, Sides, false);
      });
  return mesh;
}

// Sweep two clay straps as one cached mesh. The path starts and ends inside
// the pot. Work in belly radii so the section stays round after stretching.
template <VesselForm Form, bool Fallen = false>
auto handles() -> Mesh* {
  static auto* mesh = SharedGeometryCache::instance().get_or_build(
      geometry_key("pottery/handles", static_cast<unsigned>(Form) * 2U + Fallen), [] {
        constexpr bool punic = Form == VesselForm::Punic;
        constexpr bool water = Form == VesselForm::WaterJar;
        constexpr float aspect = 4.0F;
        constexpr float tube = punic ? .088F : .10F;
        constexpr unsigned sides = 6;
        constexpr std::array<ProfileRing, 7> path =
            punic ? std::array<ProfileRing, 7>{{{.837F, .82F},
                                                {.839F, 1.06F},
                                                {.813F, 1.15F},
                                                {.77F, 1.195F},
                                                {.736F, 1.158F},
                                                {.713F, 1.09F},
                                                {.704F, .92F}}}
                  : std::array<ProfileRing, 7>{{{.89F, .295F},
                                                {.905F, .61F},
                                                {.895F, .82F},
                                                {.865F, .94F},
                                                {.813F, .986F},
                                                {.759F, .95F},
                                                {water ? .665F : .704F, .80F}}};
        std::vector<Vertex> vertices;
        std::vector<unsigned> indices;
        for (float side : {-1.0F, 1.0F}) {
          auto const point = [&](unsigned j) {
            return QVector3D(0, (path[j].height - .5F) * aspect, path[j].radius * side);
          };
          for (unsigned j = 0; j < path.size(); ++j) {
            auto const tangent =
                point(j + 1 == path.size() ? j : j + 1) - point(j == 0 ? 0 : j - 1);
            auto const across = QVector3D(0, tangent.z(), -tangent.y()).normalized();
            auto const start = static_cast<unsigned>(vertices.size());
            for (unsigned i = 0; i < sides; ++i) {
              float const a = 2.0F * std::numbers::pi_v<float> * i / sides;
              auto const n = QVector3D(std::cos(a), 0, 0) + across * std::sin(a);
              auto const p = point(j) + n * tube;
              auto const normal = QVector3D(n.x(), n.y() * aspect, n.z()).normalized();
              auto const orient = [](QVector3D v) -> std::array<float, 3> {
                if constexpr (Fallen) {
                  return {v.z(), v.y(), -v.x()};
                }
                return {v.x(), v.y(), v.z()};
              };
              vertices.push_back({orient({p.x(), p.y() / aspect, p.z()}),
                                  orient(normal),
                                  {static_cast<float>(i) / sides, path[j].height}});
              if (j > 0) {
                unsigned const u = start + i;
                unsigned const v = start + (i + 1) % sides;
                indices.insert(indices.end(),
                               {u - sides, u, v, v, v - sides, u - sides});
              }
            }
          }
        }
        return std::make_unique<Mesh>(vertices, indices);
      });
  return mesh;
}

auto foot_ring() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("pottery/stand"), [] {
        constexpr std::array<ProfileRing, 6> rings{{
            {0, 1},
            {.18F, 1},
            {.27F, .9F},
            {.72F, .88F},
            {1, .97F},
            {1, .56F},
        }};
        return turned_profile(rings, 10);
      });
  return mesh;
}

} // namespace

void add_pottery(BuildingArchetypeDesc& desc,
                 VesselForm form,
                 const QVector3D& foot,
                 const QVector3D& lip,
                 float radius,
                 const QVector3D& clay,
                 const QVector3D& slip,
                 BuildingStateMask states) {
  BuildingPartMaterial const ceramic(desc, k_building_material_ceramic);
  auto const at = [&](float t) {
    return foot + (lip - foot) * t;
  };
  auto const part = [&](BuildingMeshSource& source) {
    desc.add_axial_mesh(source, foot, lip, radius, clay, states);
  };
  auto* stripe = &slip_band<12>;
  float bore = .30F;
  float band = .50F;
  switch (form) {
  case VesselForm::Italic:
    part(shell<VesselForm::Italic>);
    part(handles<VesselForm::Italic>);
    band = .607F;
    break;
  case VesselForm::Punic:
    part(shell<VesselForm::Punic>);
    if (lip.y() == foot.y()) {
      part(handles<VesselForm::Punic, true>);
    } else {
      part(handles<VesselForm::Punic>);
    }
    bore = .35F;
    band = .596F;
    break;
  case VesselForm::WaterJar:
    part(shell<VesselForm::WaterJar>);
    part(handles<VesselForm::WaterJar>);
    stripe = &slip_band<10>;
    break;
  case VesselForm::StoreJar:
    if (radius < .05F) {
      part(shelf_jar);
      stripe = &slip_band<8>;
    } else {
      part(shell<VesselForm::StoreJar>);
      stripe = &slip_band<10>;
    }
    bore = .49F;
    break;
  case VesselForm::Planter:
    part(shell<VesselForm::Planter>);
    desc.add_cylinder(at(.77F), at(.844F), .795F * radius, slip, states);
    return;
  }
  desc.add_cylinder(at(.913F), at(.922F), bore * radius, clay * .12F, states);
  desc.add_axial_mesh(
      *stripe, at(band), at(band + .032F), 1.006F * radius, slip, states);
  if (form != VesselForm::StoreJar) {
    desc.add_axial_mesh(*stripe,
                        at(band + .046F),
                        at(band + .055F),
                        1.006F * radius,
                        clay * 1.22F,
                        states);
  }
  if ((form == VesselForm::Italic || form == VesselForm::Punic) && lip.y() > foot.y()) {
    // A pointed transport jar needs a stand on a flat quay or counter.
    desc.add_axial_mesh(
        foot_ring, foot, at(.135F), .685F * radius, clay * .61F, states);
  }
}

} // namespace Render::GL
