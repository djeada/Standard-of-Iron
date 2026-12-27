#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <utility>
#include <vector>

#include "render/cache/static_attachment_spec.h"
#include "render/creature/archetype_registry.h"
#include "render/creature/elephant/prepare.h"
#include "render/creature/runtime_bake_guard.h"
#include "render/frame/render_archetype.h"
#include "render/frame/role_color_palette.h"
#include "render/geom/props/ring_loft_builder.h"
#include "render/geom/sheet_mesh.h"

namespace Render::Elephant {

namespace {

enum Finish : std::uint8_t {
  Bronze,
  Gilt,
  Iron,
  FinishCount
};

static_assert(k_elephant_role_count + FinishCount <= RoleColorPalette::k_capacity);

// Like the eyes, the exported tusks and brow sit just right of the origin.
constexpr float k_centre_x = 0.0095F;

struct Section {
  float z;
  float offset;
  float y;
  float radius;
};

// Cross sections measured on the curved, subdivided ivory. Swap the loft's
// height and depth axes so each elliptical ring faces down the tusk.
auto tusk_pair(std::span<const Section> profile,
               int segments,
               float aspect) -> std::unique_ptr<GL::Mesh> {
  GL::BackendPipelines::RingLoftBuilder loft(segments);
  loft.reserve(2 * profile.size());
  for (const float side : {-1.0F, 1.0F}) {
    int previous = 0;
    for (std::size_t i = 0; i < profile.size(); ++i) {
      auto const& s = profile[i];
      auto const& a = profile[i == 0 ? 0 : i - 1];
      auto const& b = profile[std::min(i + 1, profile.size() - 1)];
      const QVector2D centre(k_centre_x + side * s.offset, s.y / aspect);
      if (s.radius == 0.0F) {
        loft.cap(previous, s.z, centre, 0.13F);
        break;
      }
      // UV.y is the trunk-root influence, matching the ivory's skin weights.
      const int ring = loft.add_ring({.radius = s.radius,
                                      .y = s.z,
                                      .normal_up = (a.radius - b.radius) / (b.z - a.z),
                                      .v = std::clamp(s.z * 0.12F, 0.11F, 0.13F),
                                      .center = centre});
      if (i > 0) {
        loft.connect(previous, ring);
      }
      previous = ring;
    }
  }
  std::vector<GL::Vertex> vertices;
  vertices.reserve(loft.vertices().size());
  for (auto const& v : loft.vertices()) {
    const auto& p = v.position;
    const auto& n = v.normal;
    const auto normal = QVector3D(n.x(), n.z() / aspect, n.y()).normalized();
    vertices.push_back({{p.x(), p.z() * aspect, p.y()},
                        {normal.x(), normal.y(), normal.z()},
                        {v.u, v.v}});
  }
  const auto& indices = loft.indices();
  return std::make_unique<GL::Mesh>(
      vertices, std::vector<unsigned>(indices.begin(), indices.end()));
}

enum class Brow {
  Rim,
  Plate,
  Lozenge
};

// The tapered lower edge follows the trunk base while the upper corners stay
// with the skull. The raised lozenge repeats the motif on the caparison.
auto brow_plate(Brow piece, int columns) -> std::unique_ptr<GL::Mesh> {
  struct Row {
    float half_width;
    float y;
    float z;
    float corner_lift;
    float curvature;
    float trunk_weight;
  };
  constexpr std::array<Row, 5> rows{{
      {0.063F, 1.211F, 0.793F, 0.007F, 0.005F, 0.49F},
      {0.154F, 1.289F, 0.771F, 0.026F, 0.033F, 0.39F},
      {0.193F, 1.370F, 0.756F, 0.004F, 0.042F, 0.29F},
      {0.180F, 1.466F, 0.721F, -0.020F, 0.056F, 0.18F},
      {0.132F, 1.546F, 0.678F, -0.026F, 0.040F, 0.10F},
  }};
  const bool boss = piece == Brow::Lozenge;
  const float inset = boss ? 0.38F : (piece == Brow::Plate ? 0.14F : 0.0F);
  GL::SheetGrid grid;
  grid.rows = static_cast<int>(rows.size());
  grid.columns = columns;
  for (const auto& row : rows) {
    for (int c = 0; c < columns; ++c) {
      const float u = static_cast<float>(c) / static_cast<float>(columns - 1);
      const float across = 2.0F * u - 1.0F;
      const float t = across * (1.0F - inset);
      const float y = boss ? row.y : row.y + row.corner_lift * t * t;
      const float z = row.z - (boss ? 0.008F : row.curvature) * t * t;
      const float width =
          boss ? 0.124F - 0.58F * std::abs(row.y - 1.37F) : row.half_width;
      const float lift = boss ? 0.027F - 0.008F * std::abs(across) : 0.065F * inset;
      grid.positions.emplace_back(k_centre_x + width * t,
                                  std::lerp(y, 1.37F, inset),
                                  std::lerp(z, 0.756F, inset) + lift);
      grid.uvs.emplace_back(u, std::lerp(row.trunk_weight, 0.29F, inset));
    }
  }
  return GL::make_thick_sheet_mesh(grid, false, piece == Brow::Rim ? 0.031F : 0.014F);
}

auto make_gear(int segments) {
  constexpr std::array<Section, 4> cuff{{
      {0.733F, 0.332F, 0.973F, 0.050F},
      {0.750F, 0.334F, 0.961F, 0.102F},
      {0.798F, 0.336F, 0.940F, 0.097F},
      {0.815F, 0.337F, 0.934F, 0.046F},
  }};
  constexpr std::array<Section, 6> sleeve{{
      {0.947F, 0.324F, 0.888F, 0.030F},
      {0.959F, 0.322F, 0.889F, 0.073F},
      {0.983F, 0.319F, 0.885F, 0.071F},
      {1.073F, 0.303F, 0.868F, 0.056F},
      {1.085F, 0.301F, 0.867F, 0.058F},
      {1.107F, 0.299F, 0.866F, 0.049F},
  }};
  constexpr std::array<Section, 5> point{{
      {1.107F, 0.299F, 0.866F, 0.049F},
      {1.168F, 0.295F, 0.867F, 0.039F},
      {1.217F, 0.291F, 0.873F, 0.030F},
      {1.270F, 0.289F, 0.908F, 0.020F},
      {1.320F, 0.286F, 0.965F, 0.000F},
  }};
  return std::array{tusk_pair(cuff, segments, 1.50F),
                    tusk_pair(sleeve, segments, 1.62F),
                    tusk_pair(point, segments, 1.62F),
                    brow_plate(Brow::Rim, segments / 2 + 1),
                    brow_plate(Brow::Plate, segments / 2 + 1),
                    brow_plate(Brow::Lozenge, 3)};
}

auto war_gear() -> const GL::RenderArchetype& {
  static const auto gear = [] {
    static const auto full = make_gear(12);
    static const auto minimal = make_gear(8);
    GL::RenderArchetypeBuilder builder("elephant_war_gear");
    constexpr std::array<Finish, 6> finish{Gilt, Bronze, Iron, Gilt, Bronze, Gilt};
    for (auto lod : {GL::RenderArchetypeLod::Full, GL::RenderArchetypeLod::Minimal}) {
      builder.use_lod(lod);
      const auto& parts = lod == GL::RenderArchetypeLod::Full ? full : minimal;
      for (std::size_t i = 0; i < parts.size(); ++i) {
        builder.add_palette_mesh(parts[i].get(), {}, finish[i]);
      }
    }
    return std::move(builder).build();
  }();
  return gear;
}

auto gear_colors(const void* variant,
                 QVector3D* out,
                 std::uint32_t count,
                 std::size_t capacity) -> std::uint32_t {
  if (!variant || count + FinishCount > capacity) {
    return count;
  }
  const auto& metal =
      static_cast<const GL::ElephantVariant*>(variant)->howdah_metal_color;
  out[count + Bronze] = 0.30F * metal + QVector3D(0.44F, 0.23F, 0.074F);
  out[count + Gilt] = 0.20F * metal + QVector3D(0.75F, 0.56F, 0.25F);
  out[count + Iron] = 0.20F * metal + QVector3D(0.32F, 0.39F, 0.46F);
  return count + FinishCount;
}

} // namespace

auto veteran_elephant_archetype() -> Creature::ArchetypeId {
  static const auto id = [] {
    Creature::StaticAttachmentSpec spec;
    spec.archetype = &war_gear();
    spec.socket_bone_index = static_cast<std::uint16_t>(ElephantBone::Head);
    spec.span_end_bone = static_cast<std::uint16_t>(ElephantBone::SourceBone012);
    for (std::size_t i = 0; i < FinishCount; ++i) {
      spec.palette_role_remap[i] = static_cast<std::uint8_t>(
          (k_elephant_role_count + 1U + i) | Creature::k_role_polished_metal_flag);
    }
    auto const result = Creature::ArchetypeRegistry::instance().register_unit_archetype(
        "elephant_veteran",
        Creature::Pipeline::CreatureKind::Elephant,
        {&spec, 1},
        gear_colors);
    if (result == Creature::k_invalid_archetype) {
      return Creature::ArchetypeRegistry::k_elephant_base;
    }
    Creature::allow_bake_on_first_use(result);
    return result;
  }();
  return id;
}

} // namespace Render::Elephant
