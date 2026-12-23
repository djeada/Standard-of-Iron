#include "render/equipment/armor/commander_cuirass.h"

#include <QMatrix4x4>
#include <QVector2D>

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <memory>
#include <numbers>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/runtime/style_palette.h"
#include "render/equipment/armor/torso_local_archetype_utils.h"
#include "render/equipment/attachment_builder.h"
#include "render/equipment/equipment_archetype_helpers.h"
#include "render/geom/mesh.h"
#include "render/geom/shared_geometry_cache.h"

namespace Render::GL {
namespace {

enum CuirassSlot : std::uint8_t {
  k_plate_slot = 0U,
  k_trim_slot = 1U,
  k_sash_slot = 2U,
  k_shadow_slot = 3U,
};

// Everything below is in metres over the bind pose: `x` to his left, `h` up
// from the waist, `z` to the front.
struct Section {
  float h;
  float width;
  float depth;
  float center_z;
};

// Clears the tunic everywhere it is worn over, and draws the chest wide over a
// narrow waist.
constexpr std::array<Section, 11> k_sections{{
    {0.018F, 0.210F, 0.148F, 0.004F},
    {0.040F, 0.196F, 0.137F, 0.002F},
    {0.085F, 0.180F, 0.122F, 0.001F},
    {0.130F, 0.176F, 0.118F, 0.001F},
    {0.190F, 0.183F, 0.121F, 0.003F},
    {0.280F, 0.207F, 0.133F, 0.006F},
    {0.350F, 0.225F, 0.143F, 0.007F},
    {0.410F, 0.232F, 0.138F, 0.005F},
    {0.460F, 0.218F, 0.123F, 0.003F},
    {0.502F, 0.176F, 0.104F, 0.001F},
    {0.536F, 0.112F, 0.084F, 0.000F},
}};

constexpr float k_bottom = k_sections.front().h;
constexpr float k_top = k_sections.back().h;
constexpr float k_roundness = 2.25F;
constexpr float k_pi = std::numbers::pi_v<float>;

auto smooth(float edge0, float edge1, float value) -> float {
  float const t = std::clamp((value - edge0) / (edge1 - edge0), 0.0F, 1.0F);
  return t * t * (3.0F - 2.0F * t);
}

auto bump(float distance, float width) -> float {
  float const t = distance / width;
  return std::exp(-t * t);
}

// A pillow with a firm edge: 1 in the middle, 0 on the outline.
auto pillow(float dx, float dy, float exponent, float firmness) -> float {
  float const d = std::pow(std::abs(dx), exponent) + std::pow(std::abs(dy), exponent);
  return std::pow(std::max(0.0F, 1.0F - d), firmness);
}

auto section_at(float h) -> Section {
  h = std::clamp(h, k_bottom, k_top);
  std::size_t i = 0;
  while (i + 2U < k_sections.size() && h > k_sections[i + 1U].h) {
    ++i;
  }
  auto const& p0 = k_sections[i > 0U ? i - 1U : i];
  auto const& p1 = k_sections[i];
  auto const& p2 = k_sections[i + 1U];
  auto const& p3 = k_sections[std::min(i + 2U, k_sections.size() - 1U)];
  float const span = p2.h - p1.h;
  float const t = (h - p1.h) / span;
  auto blend = [&](float Section::*field) {
    float const m1 =
        p2.h > p0.h ? (p2.*field - p0.*field) / (p2.h - p0.h) * span : 0.0F;
    float const m2 =
        p3.h > p1.h ? (p3.*field - p1.*field) / (p3.h - p1.h) * span : 0.0F;
    float const t2 = t * t;
    float const t3 = t2 * t;
    return (2.0F * t3 - 3.0F * t2 + 1.0F) * p1.*field + (t3 - 2.0F * t2 + t) * m1 +
           (-2.0F * t3 + 3.0F * t2) * p2.*field + (t3 - t2) * m2;
  };
  return {h, blend(&Section::width), blend(&Section::depth), blend(&Section::center_z)};
}

auto muscle_front(float x, float h) -> float {
  float const side = std::abs(x);
  float relief = 0.0F;

  float const pec_y = h - 0.378F - 0.10F * side;
  float const pec = pillow(
      (side - 0.082F) / 0.086F, pec_y / (pec_y > 0.0F ? 0.092F : 0.056F), 2.5F, 0.52F);
  relief += 0.021F * pec;
  relief -= 0.005F * bump(x, 0.012F) * smooth(0.31F, 0.35F, h) *
            (1.0F - smooth(0.42F, 0.46F, h));

  // The rib arch: the belly falls away beneath it.
  float const arch = 0.312F - 0.98F * side;
  float const arch_reach = 1.0F - smooth(0.105F, 0.150F, side);
  relief += 0.0055F * bump(h - arch - 0.006F, 0.011F) * arch_reach;
  float const belly =
      smooth(arch + 0.004F, arch - 0.016F, h) * arch_reach * smooth(0.060F, 0.095F, h);
  relief -= 0.0055F * belly;

  constexpr std::array<std::array<float, 3>, 3> k_rows{{
      {0.266F, 0.0205F, 0.028F},
      {0.221F, 0.0225F, 0.033F},
      {0.172F, 0.0245F, 0.034F},
  }};
  for (auto const& [row, half_height, half_width] : k_rows) {
    relief += 0.0115F * pillow((side - half_width - 0.003F) / half_width,
                               (h - row) / half_height,
                               3.0F,
                               0.50F);
  }
  relief +=
      0.0075F * pillow((side - 0.026F) / 0.032F, (h - 0.112F) / 0.030F, 2.6F, 0.6F);
  relief -= 0.0045F * bump(x, 0.0055F) * smooth(0.085F, 0.11F, h) *
            (1.0F - smooth(0.30F, 0.33F, h));
  relief -= 0.008F * bump(std::hypot(x, h - 0.146F), 0.0065F);

  // The girdle of the hips runs down and in to the edge of the plate.
  float const girdle = 0.062F + 0.62F * std::max(0.0F, side - 0.055F);
  relief += 0.0105F * bump(h - girdle - 0.014F, 0.017F) * smooth(0.045F, 0.095F, side);
  relief -= 0.0035F * bump(h - girdle + 0.008F, 0.008F) * smooth(0.045F, 0.095F, side);

  constexpr std::array<std::array<float, 2>, 4> k_ribs{{
      {0.138F, 0.302F},
      {0.133F, 0.268F},
      {0.127F, 0.235F},
      {0.120F, 0.203F},
  }};
  for (auto const& [rib_x, rib_h] : k_ribs) {
    float const along = (side - rib_x) * 0.85F + (h - rib_h) * 0.52F;
    float const across = (h - rib_h) * 0.85F - (side - rib_x) * 0.52F;
    relief += 0.0065F * pillow(along / 0.026F, across / 0.0145F, 2.0F, 0.7F);
  }
  return relief;
}

auto muscle_back(float x, float h) -> float {
  float const side = std::abs(x);
  float relief = -0.013F * bump(x, 0.014F) * smooth(0.06F, 0.10F, h) *
                 (1.0F - smooth(0.45F, 0.49F, h));
  float const blade_y = (h - 0.375F) + 0.45F * (side - 0.085F);
  relief += 0.014F * pillow((side - 0.088F) / 0.066F, blade_y / 0.082F, 2.4F, 0.6F);
  relief += 0.009F * pillow((side - 0.036F) / 0.030F, (h - 0.165F) / 0.10F, 2.4F, 0.6F);
  float const wing = 0.250F + 0.55F * (side - 0.12F);
  relief += 0.007F * bump(h - wing, 0.022F) * smooth(0.06F, 0.12F, side);
  return relief;
}

struct Boss {
  float x;
  float h;
  float radius;
};
constexpr std::array<Boss, 3> k_bosses{{
    {-0.079F, 0.372F, 0.066F},
    {0.079F, 0.372F, 0.066F},
    {0.0F, 0.222F, 0.074F},
}};

auto disc_front(float x, float h) -> float {
  float relief = 0.0F;
  for (Boss const& boss : k_bosses) {
    float const d = std::hypot(x - boss.x, h - boss.h) / boss.radius;
    if (d >= 1.12F) {
      continue;
    }
    float const plate = 1.0F - smooth(0.96F, 1.10F, d);
    float const ribs = 0.5F + 0.5F * std::cos(d * 3.0F * 2.0F * k_pi);
    float const core = std::sqrt(std::max(0.0F, 1.0F - (d / 0.30F) * (d / 0.30F)));
    relief = std::max(relief,
                      plate * (0.0075F + 0.0062F * ribs * smooth(0.28F, 0.36F, d)) +
                          0.017F * core);
  }
  float const side = std::abs(x);
  relief += 0.005F * bump(h - 0.312F - 0.25F * side, 0.0065F) *
            (1.0F - smooth(0.15F, 0.18F, side)) * smooth(0.055F, 0.075F, side);
  relief += 0.0045F * bump(h - 0.118F, 0.0075F);
  return relief;
}

auto relief_at(CommanderCuirassStyle style, float x, float h, bool front) -> float {
  float const edge = smooth(k_bottom, k_bottom + 0.035F, h) *
                     (1.0F - smooth(k_top - 0.045F, k_top - 0.010F, h));
  if (!front) {
    return edge * muscle_back(x, h) *
           (style == CommanderCuirassStyle::RomanMuscle ? 1.0F : 0.6F);
  }
  return edge * (style == CommanderCuirassStyle::RomanMuscle ? muscle_front(x, h)
                                                             : disc_front(x, h));
}

auto plain_point(float angle, float h, float lift) -> QVector3D {
  Section const s = section_at(h);
  float const sine = std::sin(angle);
  float const cosine = std::cos(angle);
  float const power = 2.0F / k_roundness;
  QVector3D const outward = QVector3D(sine / std::max(s.width, 0.01F),
                                      0.0F,
                                      cosine / std::max(s.depth, 0.01F))
                                .normalized();
  return QVector3D(s.width * std::copysign(std::pow(std::abs(sine), power), sine),
                   h,
                   s.center_z +
                       s.depth *
                           std::copysign(std::pow(std::abs(cosine), power), cosine)) +
         outward * lift;
}

auto shell_point(CommanderCuirassStyle style,
                 float angle,
                 float h,
                 float lift) -> QVector3D {
  float const x = plain_point(angle, h, 0.0F).x();
  float const facing = std::cos(angle);
  float const relief =
      relief_at(style, x, h, facing >= 0.0F) * smooth(0.0F, 0.30F, std::abs(facing));
  return plain_point(angle, h, lift + relief);
}

// A point of the breast addressed by where it lies in front elevation.
auto front_point(CommanderCuirassStyle style,
                 const QVector2D& at,
                 float lift) -> QVector3D {
  float const ratio =
      std::clamp(at.x() / std::max(section_at(at.y()).width, 0.01F), -0.999F, 0.999F);
  float const angle =
      std::copysign(std::asin(std::pow(std::abs(ratio), k_roundness / 2.0F)), ratio);
  return shell_point(style, angle, at.y(), lift);
}

struct SculptMesh {
  std::vector<QVector3D> positions;
  std::vector<QVector2D> uvs;
  std::vector<unsigned int> indices;

  void grid(unsigned int columns,
            unsigned int rows,
            const std::function<QVector3D(float, float)>& at) {
    auto const base = static_cast<unsigned int>(positions.size());
    for (unsigned int row = 0; row < rows; ++row) {
      float const v = static_cast<float>(row) / static_cast<float>(rows - 1U);
      for (unsigned int col = 0; col < columns; ++col) {
        float const u = static_cast<float>(col) / static_cast<float>(columns - 1U);
        positions.push_back(at(u, v));
        uvs.emplace_back(u, v);
      }
    }
    for (unsigned int row = 0; row + 1U < rows; ++row) {
      for (unsigned int col = 0; col + 1U < columns; ++col) {
        unsigned int const a = base + row * columns + col;
        unsigned int const b = a + 1U;
        unsigned int const c = a + columns;
        unsigned int const d = c + 1U;
        indices.insert(indices.end(), {a, b, c, b, d, c});
      }
    }
  }

  // `seam_columns` joins the normals of a sheet that closes on itself.
  [[nodiscard]] auto
  build(unsigned int seam_columns = 0U) const -> std::unique_ptr<Mesh> {
    std::vector<QVector3D> normals(positions.size());
    for (std::size_t i = 0; i < indices.size(); i += 3U) {
      auto const& a = positions[indices[i]];
      QVector3D const n = QVector3D::crossProduct(positions[indices[i + 1U]] - a,
                                                  positions[indices[i + 2U]] - a);
      for (std::size_t k = 0; k < 3U; ++k) {
        normals[indices[i + k]] += n;
      }
    }
    if (seam_columns > 1U) {
      for (std::size_t first = 0; first + seam_columns <= normals.size();
           first += seam_columns) {
        QVector3D const joined = normals[first] + normals[first + seam_columns - 1U];
        normals[first] = joined;
        normals[first + seam_columns - 1U] = joined;
      }
    }
    std::vector<Vertex> vertices;
    vertices.reserve(positions.size());
    for (std::size_t i = 0; i < positions.size(); ++i) {
      QVector3D const n = normals[i].lengthSquared() > 1e-18F ? normals[i].normalized()
                                                              : QVector3D(0, 0, 1);
      vertices.push_back({{positions[i].x(), positions[i].y(), positions[i].z()},
                          {n.x(), n.y(), n.z()},
                          {uvs[i].x(), uvs[i].y()}});
    }
    return std::make_unique<Mesh>(vertices, indices);
  }
};

auto build_plate(CommanderCuirassStyle style, bool coarse) -> std::unique_ptr<Mesh> {
  unsigned int const columns = coarse ? 17U : 113U;
  unsigned int const rows = coarse ? 9U : 65U;
  SculptMesh mesh;
  mesh.grid(columns, rows, [&](float u, float v) {
    // Columns crowd together over the breast, where the sculpting is.
    float const turn = (u - 0.5F) * 2.0F;
    float const angle = k_pi * (0.62F * turn + 0.38F * turn * turn * turn);
    float const h = k_bottom + (k_top - k_bottom) * v;
    return coarse ? plain_point(angle, h, 0.006F) : shell_point(style, angle, h, 0.0F);
  });
  return mesh.build(columns);
}

// A round bead that follows the plate at one height, the whole way round.
void add_rim(SculptMesh& mesh, float h, float radius, float lift, float drop) {
  mesh.grid(65U, 9U, [&](float u, float v) {
    float const angle = (u - 0.5F) * 2.0F * k_pi;
    float const roll = v * 2.0F * k_pi;
    float const dip = drop * smooth(0.35F, 1.0F, std::cos(angle));
    return plain_point(
        angle, h - dip - radius * std::sin(roll), lift - radius * std::cos(roll));
  });
}

struct Stroke {
  std::vector<QVector2D> path;
  float width;
  float height;
  float taper{0.0F};
};

// Chased ornament: a domed strip laid along the breast.
void add_stroke(SculptMesh& mesh, CommanderCuirassStyle style, const Stroke& stroke) {
  auto const count = static_cast<unsigned int>(stroke.path.size());
  if (count < 2U) {
    return;
  }
  mesh.grid(5U, count, [&](float u, float v) {
    auto const i =
        static_cast<std::size_t>(std::lround(v * static_cast<float>(count - 1U)));
    QVector2D const along = (stroke.path[std::min<std::size_t>(i + 1U, count - 1U)] -
                             stroke.path[i > 0U ? i - 1U : 0U])
                                .normalized();
    QVector2D const across(along.y(), -along.x());
    float const s = u * 2.0F - 1.0F;
    float const width = stroke.width * (1.0F - stroke.taper * v) *
                        std::sqrt(std::max(0.05F, 1.0F - v * v * v * stroke.taper));
    float const dome = std::sqrt(std::max(0.0F, 1.0F - s * s));
    return front_point(
        style, stroke.path[i] + across * (s * width), -0.0015F + stroke.height * dome);
  });
}

auto arc(const QVector2D& center, float rx, float ry, float from, float to, int count)
    -> std::vector<QVector2D> {
  std::vector<QVector2D> path;
  for (int i = 0; i < count; ++i) {
    float const a =
        from + (to - from) * static_cast<float>(i) / static_cast<float>(count - 1);
    path.emplace_back(center.x() + rx * std::cos(a), center.y() + ry * std::sin(a));
  }
  return path;
}

void add_boss(SculptMesh& mesh,
              CommanderCuirassStyle style,
              const QVector2D& center,
              float rx,
              float ry,
              float height) {
  mesh.grid(17U, 6U, [&](float u, float v) {
    float const a = u * 2.0F * k_pi;
    float const r = 1.0F - v;
    return front_point(style,
                       center + QVector2D(rx * r * std::cos(a), ry * r * std::sin(a)),
                       -0.0015F + height * std::sqrt(std::max(0.0F, 1.0F - r * r)));
  });
}

void add_eagle(SculptMesh& mesh) {
  constexpr auto style = CommanderCuirassStyle::RomanMuscle;
  QVector2D const heart(0.0F, 0.318F);
  add_boss(mesh, style, heart, 0.0125F, 0.0205F, 0.0090F);
  add_boss(mesh, style, heart + QVector2D(0.0F, 0.0265F), 0.0075F, 0.0085F, 0.0085F);
  for (float const side : {-1.0F, 1.0F}) {
    // Each wing lifts along the under-edge of the breast, its feathers hanging.
    Stroke shoulder{{}, 0.0058F, 0.0062F, 0.55F};
    for (int i = 0; i < 12; ++i) {
      float const t = static_cast<float>(i) / 11.0F;
      shoulder.path.emplace_back(side * (0.008F + 0.128F * t),
                                 0.324F - 0.030F * std::sin(t * k_pi * 0.62F) +
                                     0.030F * t * t);
    }
    add_stroke(mesh, style, shoulder);
    for (int feather = 0; feather < 7; ++feather) {
      float const t = (static_cast<float>(feather) + 1.0F) / 7.6F;
      QVector2D const root(side * (0.010F + 0.122F * t),
                           0.321F - 0.030F * std::sin(t * k_pi * 0.62F) +
                               0.030F * t * t);
      float const length = 0.019F + 0.020F * t;
      QVector2D const lean =
          QVector2D(side * (0.10F + 0.72F * t), -1.0F + 0.42F * t).normalized();
      Stroke stroke{{}, 0.0050F, 0.0044F, 0.45F};
      for (int i = 0; i < 6; ++i) {
        stroke.path.push_back(root + lean * (length * static_cast<float>(i) / 5.0F));
      }
      add_stroke(mesh, style, stroke);
    }
    for (int plume = 0; plume < 2; ++plume) {
      float const spread = 0.20F + 0.42F * static_cast<float>(plume);
      Stroke tail{{}, 0.0042F, 0.0045F, 0.1F};
      for (int i = 0; i < 5; ++i) {
        float const t = static_cast<float>(i) / 4.0F;
        tail.path.push_back(
            heart + QVector2D(side * spread * 0.026F * t, -0.016F - 0.022F * t));
      }
      add_stroke(mesh, style, tail);
    }
    // A running scroll above the lower edge.
    for (int curl = 0; curl < 3; ++curl) {
      float const x = side * (0.024F + 0.036F * static_cast<float>(curl));
      float const flip = curl % 2 == 0 ? 1.0F : -1.0F;
      add_stroke(mesh,
                 style,
                 {arc({x, 0.047F + 0.12F * std::abs(x)},
                      0.0165F,
                      0.0105F,
                      flip * 0.2F * k_pi,
                      flip * 1.55F * k_pi,
                      11),
                  0.0030F,
                  0.0036F,
                  0.6F});
    }
  }
}

void add_disc_ornament(SculptMesh& mesh) {
  constexpr auto style = CommanderCuirassStyle::PunicTripleDisc;
  for (Boss const& boss : k_bosses) {
    QVector2D const center(boss.x, boss.h);
    add_stroke(mesh,
               style,
               {arc(center, boss.radius, boss.radius, 0.0F, 2.0F * k_pi, 41),
                0.0052F,
                0.0062F});
    add_boss(mesh, style, center, boss.radius * 0.24F, boss.radius * 0.24F, 0.0050F);
  }
  // The palm of Carthage rises between the upper bosses.
  QVector2D const crown(0.0F, 0.345F);
  add_stroke(
      mesh,
      style,
      {{{0.0F, 0.304F}, {0.0F, 0.318F}, {0.0F, 0.332F}, crown}, 0.0036F, 0.0052F});
  for (float const side : {-1.0F, 1.0F}) {
    for (int frond = 0; frond < 3; ++frond) {
      float const lift = 0.95F - 0.62F * static_cast<float>(frond);
      Stroke stroke{{}, 0.0034F, 0.0048F, 0.7F};
      for (int i = 0; i < 7; ++i) {
        float const t = static_cast<float>(i) / 6.0F;
        stroke.path.push_back(
            crown + QVector2D(side * 0.0170F * t, 0.034F * lift * t - 0.020F * t * t));
      }
      add_stroke(mesh, style, stroke);
    }
  }
  // The sign of Tanit's crescent under the collar.
  add_stroke(
      mesh,
      style,
      {arc({0.0F, 0.462F}, 0.026F, 0.022F, -1.0F * k_pi, 0.0F, 15), 0.0050F, 0.0050F});
  add_boss(mesh, style, {0.0F, 0.466F}, 0.0095F, 0.0095F, 0.0060F);
}

auto build_trim(CommanderCuirassStyle style) -> std::unique_ptr<Mesh> {
  SculptMesh mesh;
  add_rim(mesh, k_bottom + 0.003F, 0.0068F, 0.002F, 0.0F);
  add_rim(mesh, k_bottom + 0.020F, 0.0030F, 0.0025F, 0.0F);
  add_rim(mesh, k_top - 0.002F, 0.0070F, 0.002F, 0.0F);
  if (style == CommanderCuirassStyle::RomanMuscle) {
    add_eagle(mesh);
  } else {
    add_disc_ornament(mesh);
  }
  return mesh.build();
}

// The officer's sash, knotted in front over the plate.
auto build_sash(CommanderCuirassStyle style) -> std::unique_ptr<Mesh> {
  constexpr float k_middle = 0.108F;
  SculptMesh mesh;
  for (int fold = 0; fold < 2; ++fold) {
    float const h = k_middle + (fold == 0 ? -0.0085F : 0.0085F);
    mesh.grid(65U, 7U, [&](float u, float v) {
      float const angle = (u - 0.5F) * 2.0F * k_pi;
      float const roll = (v - 0.5F) * k_pi;
      float const wave =
          0.0012F * std::sin(angle * 9.0F + static_cast<float>(fold) * 1.7F);
      return shell_point(style,
                         angle,
                         h + (0.0105F + wave) * std::sin(roll),
                         0.0010F + 0.0072F * std::cos(roll));
    });
  }
  for (float const side : {-1.0F, 1.0F}) {
    add_stroke(mesh,
               style,
               {arc({side * 0.024F, k_middle}, 0.022F, 0.0145F, 0.0F, 2.0F * k_pi, 17),
                0.0068F,
                0.0155F});
    Stroke tail{{}, 0.0105F, 0.0120F, -0.35F};
    for (int i = 0; i < 9; ++i) {
      float const t = static_cast<float>(i) / 8.0F;
      tail.path.emplace_back(side * (0.008F + 0.026F * t + 0.004F * std::sin(t * 5.0F)),
                             k_middle - 0.010F - 0.078F * t);
    }
    add_stroke(mesh, style, tail);
  }
  add_boss(mesh, style, {0.0F, k_middle}, 0.0125F, 0.0140F, 0.0200F);
  return mesh.build();
}

auto waist_below_torso() -> float {
  auto const& frames = Render::Humanoid::humanoid_bind_body_frames();
  return frames.waist.origin.y() - frames.torso.origin.y();
}

auto build_archetype(CommanderCuirassStyle style, const char* name) -> RenderArchetype {
  auto& cache = SharedGeometryCache::instance();
  auto const id = static_cast<std::uint64_t>(style);
  auto* plate =
      cache.get_or_build(geometry_key("equipment/commander_cuirass/plate", id),
                         [style] { return build_plate(style, false); });
  auto* coarse =
      cache.get_or_build(geometry_key("equipment/commander_cuirass/coarse", id),
                         [style] { return build_plate(style, true); });
  auto* trim = cache.get_or_build(geometry_key("equipment/commander_cuirass/trim", id),
                                  [style] { return build_trim(style); });
  auto* sash = cache.get_or_build(geometry_key("equipment/commander_cuirass/sash", id),
                                  [style] { return build_sash(style); });
  QMatrix4x4 from_waist;
  from_waist.translate(0.0F, waist_below_torso(), 0.0F);

  RenderArchetypeBuilder builder{name};
  builder.add_palette_mesh(plate, from_waist, k_plate_slot, nullptr, 1.0F, 2);
  builder.add_palette_mesh(trim, from_waist, k_trim_slot, nullptr, 1.0F, 2);
  builder.add_palette_mesh(sash, from_waist, k_sash_slot, nullptr, 1.0F, 1);
  builder.use_lod(RenderArchetypeLod::Minimal);
  builder.add_palette_mesh(coarse, from_waist, k_plate_slot, nullptr, 1.0F, 2);
  return std::move(builder).build();
}

} // namespace

auto commander_cuirass_archetype(CommanderCuirassStyle style)
    -> const RenderArchetype& {
  static const RenderArchetype muscle =
      build_archetype(CommanderCuirassStyle::RomanMuscle, "commander_cuirass_muscle");
  static const RenderArchetype discs = build_archetype(
      CommanderCuirassStyle::PunicTripleDisc, "commander_cuirass_triple_disc");
  return style == CommanderCuirassStyle::RomanMuscle ? muscle : discs;
}

auto commander_cuirass_fill_role_colors(CommanderCuirassStyle style,
                                        const HumanoidPalette& palette,
                                        QVector3D* out,
                                        std::size_t max) -> std::uint32_t {
  if (out == nullptr || max < k_commander_cuirass_role_count) {
    return 0U;
  }
  using Render::GL::Humanoid::saturate_color;
  bool const roman = style == CommanderCuirassStyle::RomanMuscle;
  out[k_plate_slot] = saturate_color(palette.metal * (roman ? 1.12F : 1.0F));
  out[k_trim_slot] = saturate_color(palette.metal * QVector3D(1.34F, 1.26F, 0.92F) +
                                    QVector3D(0.10F, 0.07F, 0.0F));
  out[k_sash_slot] =
      saturate_color(roman ? palette.cloth * 0.86F : palette.leather_dark * 1.15F);
  out[k_shadow_slot] = saturate_color(palette.metal * 0.45F);
  return k_commander_cuirass_role_count;
}

auto commander_cuirass_make_static_attachment(CommanderCuirassStyle style,
                                              std::uint16_t torso_socket_bone_index,
                                              std::uint8_t base_role_byte)
    -> Render::Creature::StaticAttachmentSpec {
  auto const& frames = Render::Humanoid::humanoid_bind_body_frames();
  TorsoLocalFrame const torso_local =
      make_torso_local_frame(QMatrix4x4{}, frames.torso);
  auto spec = Render::Equipment::build_static_attachment({
      .archetype = &commander_cuirass_archetype(style),
      .socket_bone_index = torso_socket_bone_index,
      .unit_local_pose_at_bind = torso_local.world,
  });
  fit_armor_over_tunic(spec);
  fill_sequential_role_remap(spec, base_role_byte, k_commander_cuirass_role_count);
  polish_metal_slots(spec, {k_plate_slot, k_trim_slot, k_shadow_slot});
  return spec;
}

} // namespace Render::GL
