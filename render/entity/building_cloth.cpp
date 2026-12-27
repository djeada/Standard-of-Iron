#include "render/entity/building_cloth.h"

#include <QVector2D>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <numbers>

#include "render/entity/building_decay.h"
#include "render/entity/turned_profile.h"
#include "render/geom/mesh.h"
#include "render/geom/shared_geometry_cache.h"

namespace Render::GL {
namespace {

constexpr float k_tau = 2.0F * std::numbers::pi_v<float>;
constexpr float k_thickness = 0.006F;

// The shaders read the weave from here: how far a thread lies from the middle of the
// sheet and, counted from the free hem, how far along it. See soi_cloth_frame.
constexpr float k_frame_undyed = 64.0F;
constexpr float k_frame_dyed = 192.0F;
constexpr float k_frame_stride = 16.0F;
constexpr float k_frame_steps = 15.0F;

struct Place {
  QVector3D at;
  // How freely the wind moves it, from 0 where it is tied to 1.
  float loose{0.0F};
};

class Drape {
public:
  explicit Drape(const BuildingSheet& sheet)
      : m_sheet(sheet)
      , m_out(
            ((sheet.front_from + sheet.front_to) - (sheet.back_from + sheet.back_to)) *
            0.5F)
      , m_length(m_out.length())
      , m_width((sheet.back_to - sheet.back_from).length()) {
    const QVector3D across = sheet.back_to - sheet.back_from;
    m_normal = QVector3D::crossProduct(m_out, across).normalized();
    if (m_normal.y() < -1.0e-4F) {
      m_normal = -m_normal;
    }
    m_level = QVector3D(m_out.x(), 0.0F, m_out.z());
    m_level = m_level.lengthSquared() > 1.0e-8F
                  ? m_level.normalized()
                  : QVector3D(m_normal.x(), 0.0F, m_normal.z()).normalized();
    m_phase = decay_hash(sheet.seed + 3) * k_tau;
    m_turn = decay_hash(sheet.seed + 7) * k_tau;
  }

  [[nodiscard]] auto width() const -> float { return m_width; }
  [[nodiscard]] auto length() const -> float { return m_length; }

  // `u` runs along the edges; `v` from the back edge (0) to the front (1), and on down
  // to the hem (2).
  [[nodiscard]] auto place(float u, float v) const -> Place {
    const float over = std::max(0.0F, v - 1.0F);
    v = std::min(v, 1.0F);
    const float hang = 4.0F * v * (1.0F - v);
    // The free sides are drawn in where nothing holds them.
    const float in = 1.0F - (0.055F * hang * std::min(1.0F, m_sheet.sag / 0.05F));
    const float s = 0.5F + ((u - 0.5F) * in);
    const QVector3D back =
        m_sheet.back_from + ((m_sheet.back_to - m_sheet.back_from) * s);
    const QVector3D front =
        m_sheet.front_from + ((m_sheet.front_to - m_sheet.front_from) * s);
    const float bay = between_ties(u);
    const float free_edge = v * v * bay;
    QVector3D at = back + ((front - back) * (v - (0.05F * free_edge)));

    const float belly = m_sheet.sag * hang * (0.60F + (0.40F * 4.0F * u * (1.0F - u)));
    at.setY(at.y() - belly - (m_sheet.droop * free_edge));
    const float waves = fold(u);
    // The folds run out where it is tied.
    const float held = 1.0F - (v * v * (1.0F - bay));
    at += m_normal * (m_sheet.ripple * waves * held * (0.20F + (0.80F * v)));

    if (over > 0.0F) {
      // No two hands' breadths of a hem hang equally low.
      const float uneven = 1.0F + (0.20F * std::sin((u * k_tau * 1.3F) + m_turn)) +
                           (0.09F * std::sin((u * k_tau * 3.7F) + m_phase));
      at.setY(at.y() - (m_sheet.fall * uneven * over));
      at += m_level * (m_sheet.fall * over *
                       (0.10F + (0.20F * std::sin((u * k_tau * folds()) + m_turn))));
    }
    return {.at = at,
            .loose = std::clamp(
                (0.75F * hang) + (0.55F * free_edge) + (0.45F * over), 0.0F, 1.0F)};
  }

private:
  [[nodiscard]] auto folds() const -> float {
    return static_cast<float>(std::max(1, m_sheet.folds));
  }

  [[nodiscard]] auto between_ties(float u) const -> float {
    const float at = u * static_cast<float>(std::max(1, m_sheet.ties - 1));
    const float t = at - std::floor(at);
    return 4.0F * t * (1.0F - t);
  }

  [[nodiscard]] auto fold(float u) const -> float {
    const float turns = u * k_tau * folds();
    return (0.70F * std::sin(turns + m_phase)) +
           (0.40F * std::sin((turns * 1.63F) + m_turn));
  }

  const BuildingSheet& m_sheet;
  QVector3D m_out;
  QVector3D m_normal;
  QVector3D m_level;
  float m_length;
  float m_width;
  float m_phase{0.0F};
  float m_turn{0.0F};
};

struct Grid {
  int across;
  int along;
  int over;

  [[nodiscard]] auto rows() const -> int { return along + over + 1; }
  [[nodiscard]] auto columns() const -> int { return across + 1; }
  [[nodiscard]] auto u(int column) const -> float {
    return static_cast<float>(column) / static_cast<float>(across);
  }
  [[nodiscard]] auto v(int row) const -> float {
    return row <= along
               ? static_cast<float>(row) / static_cast<float>(along)
               : 1.0F + (static_cast<float>(row - along) / static_cast<float>(over));
  }
};

auto grid_of(const BuildingSheet& sheet, bool distant) -> Grid {
  const int hem = sheet.fall > 0.0F ? 1 : 0;
  if (distant) {
    return {.across = std::max(4, sheet.ties - 1), .along = 2, .over = hem};
  }
  // A column of the grid runs to every tie, so that the cloth reaches its pole.
  const int bays = std::max(1, sheet.ties - 1);
  const int waves = std::clamp(std::max(sheet.folds * 5, bays * 6), 12, 36);
  return {.across = ((waves + bays - 1) / bays) * bays, .along = 7, .over = hem * 2};
}

auto drawn(const BuildingSheet& sheet,
           const QVector3D& middle,
           const Grid& grid) -> std::unique_ptr<Mesh> {
  const Drape drape(sheet);
  const int rows = grid.rows();
  const int columns = grid.columns();
  std::vector<Place> places;
  places.reserve(static_cast<std::size_t>(rows * columns));
  for (int row = 0; row < rows; ++row) {
    for (int column = 0; column < columns; ++column) {
      Place place = drape.place(grid.u(column), grid.v(row));
      place.at -= middle;
      places.push_back(place);
    }
  }
  const auto at = [&](int row, int column) -> const Place& {
    row = std::clamp(row, 0, rows - 1);
    column = std::clamp(column, 0, columns - 1);
    return places[static_cast<std::size_t>((row * columns) + column)];
  };

  std::vector<Vertex> vertices;
  std::vector<unsigned int> indices;
  const auto vertex =
      [&](const QVector3D& point, const QVector3D& normal, int row, int column) {
        const float v = grid.v(row);
        const float from_hem = (std::max(0.0F, 2.0F - std::max(v, 1.0F)) * sheet.fall) +
                               ((1.0F - std::min(v, 1.0F)) * drape.length());
        const float step = std::round(at(row, column).loose * k_frame_steps);
        vertices.push_back(
            {{point.x(), point.y(), point.z()},
             {normal.x(), normal.y(), normal.z()},
             {((grid.u(column) - 0.5F) * drape.width()) + (step * k_frame_stride),
              from_hem + (sheet.dyed ? k_frame_dyed : k_frame_undyed)}});
      };
  const auto normal_at = [&](int row, int column) {
    const QVector3D along = at(row + 1, column).at - at(row - 1, column).at;
    const QVector3D across = at(row, column + 1).at - at(row, column - 1).at;
    return QVector3D::crossProduct(along, across).normalized();
  };
  const auto quad = [&](unsigned a, unsigned b, unsigned c, unsigned d) {
    indices.insert(indices.end(), {a, b, c, a, c, d});
  };
  for (const float side : {1.0F, -1.0F}) {
    const auto base = static_cast<unsigned>(vertices.size());
    for (int row = 0; row < rows; ++row) {
      for (int column = 0; column < columns; ++column) {
        const QVector3D out = normal_at(row, column) * side;
        vertex(at(row, column).at + (out * (k_thickness * 0.5F)), out, row, column);
      }
    }
    for (int row = 0; row + 1 < rows; ++row) {
      for (int column = 0; column + 1 < columns; ++column) {
        const unsigned a = base + static_cast<unsigned>((row * columns) + column);
        const unsigned b = a + static_cast<unsigned>(columns);
        if (side > 0.0F) {
          quad(a, b, b + 1, a + 1);
        } else {
          quad(a, a + 1, b + 1, b);
        }
      }
    }
  }

  // The cut edges, so that no light falls between the two faces.
  const auto edge = [&](int row0, int column0, int row1, int column1) {
    const QVector3D run = at(row1, column1).at - at(row0, column0).at;
    const auto base = static_cast<unsigned>(vertices.size());
    const QVector3D up = normal_at(row0, column0);
    const QVector3D out = QVector3D::crossProduct(run, up).normalized();
    for (const auto& [row, column] :
         {std::pair{row0, column0}, std::pair{row1, column1}}) {
      const QVector3D lift = normal_at(row, column) * (k_thickness * 0.5F);
      vertex(at(row, column).at - lift, out, row, column);
      vertex(at(row, column).at + lift, out, row, column);
    }
    quad(base, base + 2, base + 3, base + 1);
  };
  for (int column = 0; column + 1 < columns; ++column) {
    edge(rows - 1, column, rows - 1, column + 1);
    edge(0, column + 1, 0, column);
  }
  for (int row = 0; row + 1 < rows; ++row) {
    edge(row, 0, row + 1, 0);
    edge(row + 1, columns - 1, row, columns - 1);
  }
  return std::make_unique<Mesh>(vertices, indices);
}

} // namespace

auto building_sheet_mesh(const BuildingSheet& sheet,
                         const QVector3D& middle,
                         bool distant) -> Mesh* {
  std::uint64_t variant = 1469598103934665603ULL;
  const auto mix = [&variant](std::initializer_list<float> values) {
    constexpr float k_quantum = 4096.0F;
    for (const float value : values) {
      variant ^= static_cast<std::uint64_t>(
          static_cast<std::uint32_t>(std::lround(value * k_quantum)));
      variant *= 1099511628211ULL;
    }
  };
  for (const QVector3D& corner :
       {sheet.back_from, sheet.back_to, sheet.front_from, sheet.front_to}) {
    const QVector3D at = corner - middle;
    mix({at.x(), at.y(), at.z()});
  }
  mix({sheet.sag, sheet.droop, sheet.fall, sheet.ripple});
  mix({static_cast<float>(sheet.folds),
       static_cast<float>(sheet.ties),
       static_cast<float>(sheet.seed),
       sheet.dyed ? 1.0F : 0.0F,
       distant ? 1.0F : 0.0F});
  return SharedGeometryCache::instance().get_or_build(
      geometry_key("building/sheet", variant),
      [&] { return drawn(sheet, middle, grid_of(sheet, distant)); });
}

auto building_sheet_bounds(const BuildingSheet& sheet) -> SheetBounds {
  const Drape drape(sheet);
  const Grid grid = grid_of(sheet, false);
  constexpr float k_far = std::numeric_limits<float>::max();
  QVector3D low(k_far, k_far, k_far);
  QVector3D high = -low;
  for (int row = 0; row < grid.rows(); ++row) {
    for (int column = 0; column < grid.columns(); ++column) {
      const QVector3D at = drape.place(grid.u(column), grid.v(row)).at;
      for (int axis = 0; axis < 3; ++axis) {
        low[axis] = std::min(low[axis], at[axis] - k_thickness);
        high[axis] = std::max(high[axis], at[axis] + k_thickness);
      }
    }
  }
  return {.middle = (low + high) * 0.5F, .half = (high - low) * 0.5F};
}

auto building_sheet_ties(const BuildingSheet& sheet) -> std::vector<QVector3D> {
  const Drape drape(sheet);
  std::vector<QVector3D> ties;
  const int count = std::max(2, sheet.ties);
  for (int i = 0; i < count; ++i) {
    ties.push_back(
        drape.place(static_cast<float>(i) / static_cast<float>(count - 1), 1.0F).at);
  }
  return ties;
}

auto rough_pole_mesh() -> Mesh* {
  static auto* mesh = SharedGeometryCache::instance().get_or_build(
      geometry_key("building/rough_pole"), [] {
        struct Ring {
          float y;
          float radius;
          QVector2D aside;
        };
        constexpr int k_sides = 7;
        const std::array<Ring, 8> rings{{{-0.50F, 1.12F, {0.0F, 0.0F}},
                                         {-0.36F, 1.02F, {0.22F, 0.10F}},
                                         {-0.17F, 1.00F, {0.42F, -0.12F}},
                                         {0.03F, 0.90F, {0.20F, -0.36F}},
                                         {0.22F, 0.88F, {-0.16F, -0.20F}},
                                         {0.38F, 0.78F, {-0.20F, 0.10F}},
                                         {0.485F, 0.74F, {0.0F, 0.0F}},
                                         {0.50F, 0.46F, {0.0F, 0.0F}}}};
        std::vector<Vertex> vertices;
        std::vector<unsigned> indices;
        for (std::size_t r = 0; r < rings.size(); ++r) {
          const Ring& ring = rings[r];
          for (int i = 0; i < k_sides; ++i) {
            const float share = static_cast<float>(i) / k_sides;
            // Knots and flats: no two sides are equally thick.
            const float bark =
                ring.radius *
                (0.92F + (0.16F * decay_hash(static_cast<int>(r / 2) * 11 + i)));
            const QVector2D out(std::cos(share * k_tau), std::sin(share * k_tau));
            const QVector2D at = ring.aside + (out * bark);
            vertices.push_back({{at.x(), ring.y, at.y()},
                                {out.x(), r + 1 == rings.size() ? 1.0F : 0.0F, out.y()},
                                {share, ring.y + 0.5F}});
            if (r == 0) {
              continue;
            }
            // cylinder_local_model reverses the winding, see turned_profile.
            const auto lower = static_cast<unsigned>((r - 1) * k_sides);
            const unsigned p = lower + static_cast<unsigned>(i);
            const unsigned q = lower + static_cast<unsigned>((i + 1) % k_sides);
            indices.insert(indices.end(),
                           {p, q, p + k_sides, p + k_sides, q, q + k_sides});
          }
        }
        const auto top = static_cast<unsigned>(vertices.size());
        vertices.push_back({{0.0F, 0.503F, 0.0F}, {0.0F, 1.0F, 0.0F}, {0.5F, 1.0F}});
        for (unsigned i = 0; i < k_sides; ++i) {
          indices.insert(indices.end(),
                         {top - k_sides + i, top - k_sides + ((i + 1) % k_sides), top});
        }
        return std::make_unique<Mesh>(vertices, indices);
      });
  return mesh;
}

auto lashing_mesh() -> Mesh* {
  static auto* mesh = SharedGeometryCache::instance().get_or_build(
      geometry_key("building/lashing"), [] {
        constexpr std::array<ProfileRing, 9> rings{{{0.0F, 0.70F},
                                                    {0.12F, 0.98F},
                                                    {0.28F, 0.96F},
                                                    {0.34F, 0.80F},
                                                    {0.42F, 1.0F},
                                                    {0.60F, 0.98F},
                                                    {0.66F, 0.80F},
                                                    {0.86F, 0.97F},
                                                    {1.0F, 0.66F}}};
        return turned_profile(rings, 8);
      });
  return mesh;
}

} // namespace Render::GL
