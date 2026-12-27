#pragma once

#include <QVector3D>

#include <array>
#include <cstdint>
#include <source_location>
#include <string>
#include <utility>
#include <vector>

#include "render/entity/building_blocks.h"
#include "render/entity/building_cloth.h"
#include "render/entity/building_extrusion.h"
#include "render/entity/building_state.h"
#include "render/frame/recorded_mesh_cmd.h"
#include "render/frame/render_archetype.h"

namespace Render::GL {

enum class BuildingPartKind : std::uint8_t {
  Box,
  Cylinder,
  Cone,
  PaletteBox,
  PaletteCylinder,
  RotatedBox,
  PaletteRotatedBox,
  AxialMesh,
  TaperedBox,
  Extrusion,
  Cloth,
  Water
};

// How far the bottom and top faces of a tapered box reach towards its corners,
// as a fraction of the half extents. A top of zero width closes into a ridge,
// zero in both into a point.
struct BuildingTaper {
  float bottom_x{1.0F};
  float bottom_z{1.0F};
  float top_x{1.0F};
  float top_z{1.0F};
};

// Like a unit cylinder, the mesh spans -0.5 to 0.5 on Y. Resolve it only when
// baking or previewing parts. Loading the baked building needs no source mesh.
using BuildingMeshSource = Mesh*();

enum class BuildingStateMask : std::uint8_t {
  None = 0U,
  Normal = 1U << 0U,
  Damaged = 1U << 1U,
  Destroyed = 1U << 2U,
  All = (1U << 0U) | (1U << 1U) | (1U << 2U)
};

auto operator|(BuildingStateMask lhs, BuildingStateMask rhs) -> BuildingStateMask;
auto operator&(BuildingStateMask lhs, BuildingStateMask rhs) -> BuildingStateMask;

inline constexpr auto k_building_state_mask_intact =
    static_cast<BuildingStateMask>((1U << 0U) | (1U << 1U));

// A section drawn out along x (0), y (1) or z (2) between two places on that axis. Its
// points are (z, y) if it runs along x, (x, z) along y and (x, y) along z.
struct ExtrusionRun {
  int axis{0};
  float from{0.0F};
  float to{0.0F};
  // See building_extrusion_mesh.
  float mitre{0.0F};
};

struct BuildingPartDesc {
  BuildingPartKind kind{BuildingPartKind::Box};

  std::string name;
  std::source_location origin{};
  QVector3D point_a{0.0F, 0.0F, 0.0F};
  QVector3D point_b{1.0F, 1.0F, 1.0F};
  QVector3D color{1.0F, 1.0F, 1.0F};
  QVector3D euler_deg{0.0F, 0.0F, 0.0F};
  float radius{0.0F};
  std::uint8_t palette_slot{k_render_archetype_fixed_color_slot};
  Texture* texture{nullptr};
  float alpha{1.0F};
  int material_id{0};
  Material* material{nullptr};
  BuildingMeshSource* mesh_source{nullptr};
  BuildingTaper taper{};
  // Of an extrusion: its section, filling the box from -1 to 1, and the axis it runs.
  BuildingOutline outline;
  int axis{0};
  float mitre{0.0F};
  // Of a cloth, its edges taken from the middle of the box round it.
  BuildingSheet sheet;
  BuildingStateMask states{BuildingStateMask::All};
};

class BuildingArchetypeDesc {
public:
  explicit BuildingArchetypeDesc(std::string name);

  void set_label(std::string label);
  [[nodiscard]] auto label() const -> const std::string& { return m_label; }
  void set_material(int material_id) { m_material = material_id; }
  [[nodiscard]] auto material() const -> int { return m_material; }

  void add_box(const QVector3D& center,
               const QVector3D& scale,
               const QVector3D& color,
               BuildingStateMask states = BuildingStateMask::All,
               std::source_location origin = std::source_location::current());
  void add_palette_box(const QVector3D& center,
                       const QVector3D& scale,
                       std::uint8_t palette_slot,
                       BuildingStateMask states = BuildingStateMask::All,
                       std::source_location origin = std::source_location::current());

  void add_palette_rotated_box(
      const QVector3D& center,
      const QVector3D& scale,
      const QVector3D& euler_deg,
      std::uint8_t palette_slot,
      BuildingStateMask states = BuildingStateMask::All,
      std::source_location origin = std::source_location::current());

  void add_rotated_box(const QVector3D& center,
                       const QVector3D& scale,
                       const QVector3D& euler_deg,
                       const QVector3D& color,
                       BuildingStateMask states = BuildingStateMask::All,
                       std::source_location origin = std::source_location::current());
  // Battered walls, hip and pyramid roofs, pediments and flared cornices.
  void add_tapered_box(const QVector3D& center,
                       const QVector3D& scale,
                       const BuildingTaper& taper,
                       const QVector3D& color,
                       BuildingStateMask states = BuildingStateMask::All,
                       const QVector3D& euler_deg = QVector3D(0.0F, 0.0F, 0.0F),
                       std::source_location origin = std::source_location::current());
  void add_palette_tapered_box(
      const QVector3D& center,
      const QVector3D& scale,
      const BuildingTaper& taper,
      std::uint8_t palette_slot,
      BuildingStateMask states = BuildingStateMask::All,
      std::source_location origin = std::source_location::current());
  void add_cylinder(const QVector3D& start,
                    const QVector3D& end,
                    float radius,
                    const QVector3D& color,
                    BuildingStateMask states = BuildingStateMask::All,
                    std::source_location origin = std::source_location::current());
  void add_cone(const QVector3D& base,
                const QVector3D& tip,
                float radius,
                const QVector3D& color,
                BuildingStateMask states = BuildingStateMask::All,
                std::source_location origin = std::source_location::current());
  void add_axial_mesh(BuildingMeshSource& source,
                      const QVector3D& start,
                      const QVector3D& end,
                      float radius,
                      const QVector3D& color,
                      BuildingStateMask states = BuildingStateMask::All,
                      std::source_location origin = std::source_location::current());
  void
  add_palette_axial_mesh(BuildingMeshSource& source,
                         const QVector3D& start,
                         const QVector3D& end,
                         float radius,
                         std::uint8_t palette_slot,
                         BuildingStateMask states = BuildingStateMask::All,
                         std::source_location origin = std::source_location::current());
  // A flat sheet of water that fills a round or a square basin. `floor` is the color of
  // what lies under it. See basin.h.
  void add_water(BuildingMeshSource& source,
                 const QVector3D& middle,
                 float half_x,
                 float half_z,
                 const QVector3D& floor,
                 BuildingStateMask states = BuildingStateMask::All,
                 std::source_location origin = std::source_location::current());
  void
  add_palette_cylinder(const QVector3D& start,
                       const QVector3D& end,
                       float radius,
                       std::uint8_t palette_slot,
                       BuildingStateMask states = BuildingStateMask::All,
                       std::source_location origin = std::source_location::current());

  void add_extrusion(const BuildingOutline& outline,
                     const ExtrusionRun& run,
                     const QVector3D& color,
                     BuildingStateMask states = BuildingStateMask::All,
                     std::source_location origin = std::source_location::current());
  void
  add_palette_extrusion(const BuildingOutline& outline,
                        const ExtrusionRun& run,
                        std::uint8_t palette_slot,
                        BuildingStateMask states = BuildingStateMask::All,
                        std::source_location origin = std::source_location::current());

  void add_cloth(const BuildingSheet& sheet,
                 const QVector3D& dye,
                 BuildingStateMask states = BuildingStateMask::All,
                 std::source_location origin = std::source_location::current());
  void add_palette_cloth(const BuildingSheet& sheet,
                         std::uint8_t palette_slot,
                         BuildingStateMask states = BuildingStateMask::All,
                         std::source_location origin = std::source_location::current());

  void add_fire(const RenderArchetypeFire& fire) { m_fires.push_back(fire); }
  [[nodiscard]] auto fires() const -> const std::vector<RenderArchetypeFire>& {
    return m_fires;
  }

  void scale_uniformly(float factor);
  // Turns what looked along +z so that it looks along -x, as a market square does.
  void turn_to_minus_x();

  // The next piece of this wall or arcade begins this far from the middle along x (0)
  // or z (2). What runs up to there goes on beneath it, so that no seam shows.
  void goes_on_at(int axis, float at) { m_continuations.push_back({axis, at}); }
  [[nodiscard]] auto continuations() const -> const std::vector<BuildingContinuation>& {
    return m_continuations;
  }

  [[nodiscard]] auto name() const -> const std::string& { return m_name; }

  void set_name(std::string name) { m_name = std::move(name); }
  [[nodiscard]] auto parts() const -> const std::vector<BuildingPartDesc>& {
    return m_parts;
  }

private:
  [[nodiscard]] auto make_part(BuildingPartKind kind,
                               const QVector3D& a,
                               const QVector3D& b,
                               BuildingStateMask states,
                               std::source_location origin) const -> BuildingPartDesc;
  [[nodiscard]] auto
  make_extrusion(const BuildingOutline& outline,
                 const ExtrusionRun& run,
                 BuildingStateMask states,
                 std::source_location origin) const -> BuildingPartDesc;
  [[nodiscard]] auto make_cloth(const BuildingSheet& sheet,
                                BuildingStateMask states,
                                std::source_location origin) const -> BuildingPartDesc;

  std::string m_name;
  std::string m_label;
  int m_material{0};
  std::vector<BuildingPartDesc> m_parts;
  std::vector<RenderArchetypeFire> m_fires;
  std::vector<BuildingContinuation> m_continuations;
};

inline constexpr int k_building_material_stone = 5;
inline constexpr int k_building_material_plant = 6;
inline constexpr int k_building_material_metal = 1;
// Mineral that flakes and scuffs where people pass: plastered walls, never marble.
inline constexpr int k_building_material_limewash = 7;
inline constexpr int k_building_material_wood = 2;
inline constexpr int k_building_material_cloth = 3;
inline constexpr int k_building_material_leather = 4;
inline constexpr int k_building_material_ceramic = 9;
inline constexpr int k_building_material_water = 8;

class BuildingPartMaterial {
public:
  BuildingPartMaterial(BuildingArchetypeDesc& desc, int material_id)
      : m_desc(&desc)
      , m_previous(desc.material()) {
    desc.set_material(material_id);
  }
  BuildingPartMaterial(const BuildingPartMaterial&) = delete;
  BuildingPartMaterial(BuildingPartMaterial&&) = delete;
  auto operator=(const BuildingPartMaterial&) -> BuildingPartMaterial& = delete;
  auto operator=(BuildingPartMaterial&&) -> BuildingPartMaterial& = delete;
  ~BuildingPartMaterial() { m_desc->set_material(m_previous); }

private:
  BuildingArchetypeDesc* m_desc;
  int m_previous;
};

class BuildingPartLabel {
public:
  BuildingPartLabel(BuildingArchetypeDesc& desc, std::string label)
      : m_desc(&desc)
      , m_previous(desc.label()) {
    desc.set_label(std::move(label));
  }
  BuildingPartLabel(const BuildingPartLabel&) = delete;
  auto operator=(const BuildingPartLabel&) -> BuildingPartLabel& = delete;
  BuildingPartLabel(BuildingPartLabel&&) = delete;
  auto operator=(BuildingPartLabel&&) -> BuildingPartLabel& = delete;
  ~BuildingPartLabel() { m_desc->set_label(std::move(m_previous)); }

private:
  BuildingArchetypeDesc* m_desc;
  std::string m_previous;
};

auto build_building_archetype(const BuildingArchetypeDesc& desc,
                              BuildingState state,
                              RenderArchetypeLod lod = RenderArchetypeLod::Full)
    -> RenderArchetype;

// The distant mesh and its solid occluders must agree about which walls exist.
[[nodiscard]] auto keep_distant_building_part(const BuildingPartDesc& part) -> bool;

struct BuildingArchetypeSet {
  std::array<RenderArchetype, 3> states;

  [[nodiscard]] auto for_state(BuildingState state) const -> const RenderArchetype&;
};

} // namespace Render::GL
