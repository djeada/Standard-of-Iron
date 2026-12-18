#include "render/entity/farm_meshes.h"

#include <cmath>
#include <memory>
#include <vector>

#include "render/entity/building_archetype_desc.h"
#include "render/frame/render_archetype.h"
#include "render/geom/shared_geometry_cache.h"

namespace Render::GL::FarmMesh {
namespace {

// The cylinder transform maps local Y onto the stem and local +Z up the
// incline of a leaf. It also reverses winding, as for the unit cylinder.
auto wheat(float x, float y, float z, float nx, float ny, float nz) -> Vertex {
  return {{x, y, z}, {nx, ny, nz}, {k_flexible_u, y + 0.5F}};
}

auto bundle() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("farm/sheaf"), [] {
        // Flare the cut stalks and leave the ears uneven above the binding.
        // Alternating ridges continue from one end to the other.
        constexpr unsigned int sides = 16;
        std::vector<Vertex> vertices;
        std::vector<unsigned int> indices;
        for (unsigned int i = 0; i < sides; ++i) {
          const float angle = 6.2831853F * static_cast<float>(i) / sides;
          const float x = std::cos(angle);
          const float z = std::sin(angle);
          const bool ridge = i % 2 == 0;
          const float r = ridge ? 1.0F : 0.81F;
          const float tip = ridge ? 0.47F + 0.03F * std::sin(3 * angle) : 0.34F;
          const float light = ridge ? 0.95F : 0.12F;
          auto strand = [&](float width, float y, float ny, float value) {
            vertices.push_back(
                {{x * r * width, y, z * r * width}, {x, ny, z}, {k_bundled_u, value}});
          };
          strand(0.88F, -0.5F, 0.55F, light);
          strand(0.52F, 0, 0, light * 0.72F);
          strand(1.0F, 0.29F, -1.15F, light);
          strand(0.78F, tip, 2.4F, ridge ? 1.0F : 0.43F);
          const unsigned int a = i * 4;
          const unsigned int b = (i + 1) % sides * 4;
          for (unsigned int j = 0; j < 3; ++j) {
            indices.insert(indices.end(),
                           {a + j, b + j, a + j + 1, a + j + 1, b + j, b + j + 1});
          }
          constexpr unsigned int base = sides * 4;
          indices.insert(indices.end(), {base, b, a, base + 1, a + 3, b + 3});
        }
        vertices.push_back({{0, -0.5F, 0}, {0, -1, 0}, {k_bundled_u, 0.4F}});
        vertices.push_back({{0, 0.46F, 0}, {0, 1, 0}, {k_bundled_u, 0.95F}});
        return std::make_unique<Mesh>(vertices, indices);
      });
  return mesh;
}

struct Binding {
  explicit Binding(const Sheaf& sheaf)
      : start(sheaf.foot * 0.54F + sheaf.head * 0.46F)
      , end(sheaf.foot * 0.46F + sheaf.head * 0.54F)
      , radius(sheaf.radius * 0.60F) {}
  QVector3D start, end;
  float radius;
};

} // namespace

void Sheaf::add_to(BuildingArchetypeDesc& desc,
                   const QVector3D& straw,
                   const QVector3D& twine) const {
  BuildingPartMaterial const plant(desc, k_building_material_plant);
  desc.add_axial_mesh(bundle, foot, head, radius, straw, k_building_state_mask_intact);
  const Binding band(*this);
  desc.add_cylinder(
      band.start, band.end, band.radius, twine, k_building_state_mask_intact);
}

void Sheaf::add_to(RenderArchetypeBuilder& builder,
                   std::uint8_t straw_slot,
                   std::uint8_t twine_slot) const {
  builder.add_palette_mesh(bundle(),
                           cylinder_local_model(foot, head, radius),
                           straw_slot,
                           nullptr,
                           1.0F,
                           k_building_material_plant);
  const Binding band(*this);
  builder.add_palette_cylinder(band.start, band.end, band.radius, twine_slot);
}

auto stem() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("farm/stem"), [] {
        // The foot is buried in the ridge and the top enters the ear.
        std::vector<Vertex> vertices;
        for (const float y : {-0.5F, 0.5F}) {
          const float r = y < 0.0F ? 1.0F : 0.64F;
          vertices.push_back(wheat(0, y, r, 0, 0, 1));
          vertices.push_back(wheat(-0.866F * r, y, -0.5F * r, -0.866F, 0, -0.5F));
          vertices.push_back(wheat(0.866F * r, y, -0.5F * r, 0.866F, 0, -0.5F));
        }
        const std::vector<unsigned int> indices{
            0, 1, 4, 4, 3, 0, 1, 2, 5, 5, 4, 1, 2, 0, 3, 3, 5, 2};
        return std::make_unique<Mesh>(vertices, indices);
      });
  return mesh;
}

auto leaf() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("farm/leaf"), [] {
        // A two-sided blade arches out of its sheath and twists at the tip.
        const std::vector<Vertex> vertices{wheat(0, -0.5F, 0, 0, -6, 1),
                                           wheat(-1, -0.22F, 1.63F, -0.48F, -3, 1),
                                           wheat(1, -0.22F, 1.66F, 0.48F, -3, 1),
                                           wheat(-0.48F, 0.13F, 1.94F, -0.21F, 2, 1),
                                           wheat(0.86F, 0.13F, 1.65F, 0.61F, 2, 1),
                                           wheat(0.34F, 0.5F, 0, 0.54F, 5, 1)};
        const std::vector<unsigned int> indices{0, 1, 2, 2, 1, 3, 2, 3, 4, 4, 3, 5,
                                                0, 2, 1, 2, 3, 1, 2, 4, 3, 4, 5, 3};
        return std::make_unique<Mesh>(vertices, indices);
      });
  return mesh;
}

auto ear() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("farm/ear"), [] {
        // A pair of spikelets rises from each joint. Offset their tips
        // and overlap the next pair, narrowing the ear towards its crown.
        std::vector<Vertex> vertices;
        std::vector<unsigned int> indices;
        auto pair = [&](float base, float width, float height, float turn) {
          const auto start = static_cast<unsigned int>(vertices.size());
          const float belly = base + 0.16F;
          vertices.push_back(wheat(0, base, 0, 0, -1, 0));
          vertices.push_back(wheat(width, base + 0.36F, turn, 1, 2.1F, turn));
          vertices.push_back(wheat(-turn, belly, width * 0.77F, -turn, -0.9F, 1));
          vertices.push_back(wheat(-width, base + 0.315F, -turn, -1, 1.7F, -turn));
          vertices.push_back(wheat(turn, belly, -width * 0.77F, turn, -0.9F, -1));
          vertices.push_back(wheat(0, base + height, 0, 0, 1, 0));
          for (unsigned int i = 0; i < 4; ++i) {
            const unsigned int a = start + 1 + i;
            const unsigned int b = start + 1 + (i + 1) % 4;
            indices.insert(indices.end(), {start, b, a, start + 5, a, b});
          }
        };
        pair(-0.50F, 0.90F, 0.42F, -0.18F);
        pair(-0.26F, 1.00F, 0.44F, 0.21F);
        pair(-0.02F, 0.71F, 0.52F, 0.06F);
        return std::make_unique<Mesh>(vertices, indices);
      });
  return mesh;
}

auto awns() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("farm/awns"), [] {
        const std::vector<Vertex> vertices{wheat(-0.69F, -0.5F, 0, -1, 1, 0),
                                           wheat(-0.26F, -0.5F, 0, 0, 1, 1),
                                           wheat(-1.28F, 0.25F, 0, -1, 1, 0),
                                           wheat(-0.20F, -0.5F, 0, -1, 1, 0),
                                           wheat(0.20F, -0.5F, 0, 1, 1, 0),
                                           wheat(0, 0.5F, 0.27F, 0, 1, 1),
                                           wheat(0.26F, -0.5F, 0, 0, 1, 1),
                                           wheat(0.69F, -0.5F, 0, 1, 1, 0),
                                           wheat(1.25F, 0.17F, 0, 1, 1, 0)};
        const std::vector<unsigned int> indices{
            0, 1, 2, 2, 1, 0, 3, 4, 5, 5, 4, 3, 6, 7, 8, 8, 7, 6};
        return std::make_unique<Mesh>(vertices, indices);
      });
  return mesh;
}

auto ridge() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("farm/ridge"), [] {
        // A low bank with uneven shoulders. Its skirts sink into the bed.
        std::vector<Vertex> vertices;
        std::vector<unsigned int> indices;
        auto section = [&](float y, float width, float center, float height) {
          const auto base = static_cast<unsigned int>(vertices.size());
          vertices.push_back({{center - width, y, -0.06F}, {-0.65F, 0, 1}});
          vertices.push_back({{center - width * 0.22F, y, height}, {-0.18F, 0, 1}});
          vertices.push_back(
              {{center + width * 0.38F, y, height * 0.88F}, {0.24F, 0, 1}});
          vertices.push_back({{center + width, y, -0.06F}, {0.72F, 0, 1}});
          if (base > 0) {
            for (unsigned int i = base; i < base + 3; ++i) {
              indices.insert(indices.end(), {i - 4, i, i + 1, i + 1, i - 3, i - 4});
            }
          }
        };
        section(-0.50F, 0.54F, 0.00F, -0.02F);
        section(-0.40F, 0.92F, 0.04F, 0.32F);
        section(-0.10F, 1.00F, -0.07F, 0.40F);
        section(0.26F, 0.91F, 0.09F, 0.33F);
        section(0.44F, 0.98F, -0.02F, 0.37F);
        section(0.50F, 0.62F, 0.00F, -0.02F);
        return std::make_unique<Mesh>(vertices, indices);
      });
  return mesh;
}

} // namespace Render::GL::FarmMesh
