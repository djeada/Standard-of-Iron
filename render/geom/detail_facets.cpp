#include "render/geom/detail_facets.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <numeric>
#include <set>
#include <utility>

#include "render/geom/detail_corners.h"
#include "render/geom/triple.h"

namespace Render::GL {

namespace {

using namespace InSpace;

using Triangles = std::vector<std::uint32_t>;
using Edge = ModelCorners::Edge;

// Narrow facets are left out as long as they are no more than this share of a part.
constexpr float k_most_trim = 0.35F;
// Where one is left out, the faces beside it meet no more than so many errors away, in
// a point this exactly in all their planes. Closer together than the third, two such
// points are one.
constexpr float k_farthest_meeting = 1.5F;
constexpr float k_in_plane = 0.02F;
constexpr float k_same_corner = 0.25F;

// A flat piece of a surface, or a single triangle of a curved one.
struct Facet {
  std::vector<std::size_t> triangles;
  Triple facing{};
  float area{0.0F};
  bool flat{false};
  bool narrow{false};
};

class Trimmer {
public:
  explicit Trimmer(ModelCorners& corners)
      : m_corners(corners) {}

  auto trim(const Triangles& triangles, float error) -> std::optional<Trimmed> {
    std::vector<Facet> facets = facets_of(triangles);
    float total = 0.0F;
    float dropped = 0.0F;
    for (Facet& facet : facets) {
      total += facet.area;
      facet.narrow = facet.flat && facet.area < reach_of(triangles, facet) * error;
      dropped += facet.narrow ? facet.area : 0.0F;
    }
    if (dropped <= 0.0F || dropped > k_most_trim * total) {
      return std::nullopt;
    }
    const std::map<std::uint32_t, std::uint32_t> meets =
        meeting_corners(triangles, facets, error);
    std::map<std::uint32_t, std::uint32_t> moved;
    Triangles kept;
    for (const Facet& facet : facets) {
      if (facet.narrow) {
        continue;
      }
      for (const std::size_t i : facet.triangles) {
        std::array<std::uint32_t, 3> at{};
        for (std::size_t corner = 0; corner < 3U; ++corner) {
          const std::uint32_t was = triangles[(i * 3U) + corner];
          at[corner] = was;
          if (const auto to = meets.find(m_corners.place(was)); to != meets.end()) {
            const auto [found, is_new] = moved.try_emplace(was, 0U);
            if (is_new) {
              found->second = m_corners.add_like(was, m_corners.at(to->second));
              m_corners.put_at(found->second, to->second);
            }
            at[corner] = found->second;
          }
        }
        if (m_corners.place(at[0]) != m_corners.place(at[1]) &&
            m_corners.place(at[1]) != m_corners.place(at[2]) &&
            m_corners.place(at[2]) != m_corners.place(at[0])) {
          kept.insert(kept.end(), at.begin(), at.end());
        }
      }
    }
    if (kept.empty()) {
      return std::nullopt;
    }
    return Trimmed{.triangles = std::move(kept), .area = total - dropped};
  }

private:
  [[nodiscard]] auto facets_of(const Triangles& triangles) const -> std::vector<Facet> {
    const std::size_t count = triangles.size() / 3U;
    std::vector<Facet> single(count);
    for (std::size_t i = 0; i < count; ++i) {
      const Triple across = m_corners.across(&triangles[i * 3U]);
      single[i] = {.triangles = {i},
                   .facing = unit(across),
                   .area = 0.5F * length(across),
                   .flat = m_corners.is_flat(&triangles[i * 3U])};
    }
    std::vector<std::size_t> up(count);
    std::iota(up.begin(), up.end(), std::size_t{0});
    const auto root = [&up](std::size_t i) {
      while (up[i] != i) {
        i = up[i] = up[up[i]];
      }
      return i;
    };
    std::map<Edge, std::vector<std::size_t>> edges;
    for (std::size_t i = 0; i < count; ++i) {
      for (std::size_t corner = 0; corner < 3U; ++corner) {
        auto& sharing = edges[m_corners.edge(&triangles[i * 3U], corner)];
        for (const std::size_t other : sharing) {
          if (single[i].flat && single[other].flat &&
              dot(single[i].facing, single[other].facing) > 0.999F) {
            up[root(i)] = root(other);
          }
        }
        sharing.push_back(i);
      }
    }
    std::vector<Facet> facets;
    std::vector<std::size_t> facet_at(count, count);
    for (std::size_t i = 0; i < count; ++i) {
      std::size_t& at = facet_at[root(i)];
      if (at == count) {
        at = facets.size();
        facets.push_back(std::move(single[i]));
        continue;
      }
      facets[at].triangles.push_back(i);
      facets[at].area += single[i].area;
    }
    return facets;
  }

  [[nodiscard]] auto reach_of(const Triangles& triangles,
                              const Facet& facet) const -> float {
    float farthest = 0.0F;
    for (const std::size_t i : facet.triangles) {
      for (const std::size_t j : facet.triangles) {
        for (std::size_t corner = 0; corner < 9U; ++corner) {
          farthest = std::max(
              farthest,
              length(minus(m_corners.at(triangles[(i * 3U) + (corner / 3U)]),
                           m_corners.at(triangles[(j * 3U) + (corner % 3U)]))));
        }
      }
    }
    return farthest;
  }

  // For every place beside a facet left out, a corner that lies where the planes of
  // the faces around that facet cross.
  [[nodiscard]] auto
  meeting_corners(const Triangles& triangles,
                  const std::vector<Facet>& facets,
                  float error) -> std::map<std::uint32_t, std::uint32_t> {
    std::map<Edge, std::set<std::size_t>> beside;
    std::map<std::uint32_t, std::set<std::size_t>> around;
    for (std::size_t facet = 0; facet < facets.size(); ++facet) {
      for (const std::size_t i : facets[facet].triangles) {
        for (std::size_t corner = 0; corner < 3U; ++corner) {
          beside[m_corners.edge(&triangles[i * 3U], corner)].insert(facet);
          around[m_corners.place(triangles[(i * 3U) + corner])].insert(facet);
        }
      }
    }
    std::vector<std::set<std::size_t>> joined(facets.size());
    for (const auto& [edge, both] : beside) {
      for (const std::size_t facet : both) {
        for (const std::size_t other : both) {
          if (facets[facet].narrow && !facets[other].narrow) {
            joined[facet].insert(other);
          }
        }
      }
    }
    std::map<std::set<std::size_t>, std::vector<std::uint32_t>> made;
    std::map<std::uint32_t, std::uint32_t> meets;
    for (const auto& [from, touching] : around) {
      std::set<std::size_t> faces;
      bool at_gap = false;
      for (const std::size_t facet : touching) {
        if (facets[facet].narrow) {
          at_gap = true;
          faces.insert(joined[facet].begin(), joined[facet].end());
        } else {
          faces.insert(facet);
        }
      }
      if (!at_gap) {
        continue;
      }
      const auto crossing = crossing_near(triangles, facets, faces, from, error);
      if (!crossing.has_value()) {
        continue;
      }
      std::vector<std::uint32_t>& already = made[faces];
      const auto same =
          std::find_if(already.begin(), already.end(), [&](std::uint32_t corner) {
            return length(minus(m_corners.at(corner), *crossing)) <
                   k_same_corner * error;
          });
      if (same == already.end()) {
        already.push_back(m_corners.add_like(from, *crossing));
        meets[from] = already.back();
      } else {
        meets[from] = *same;
      }
    }
    return meets;
  }

  // The point nearest to a corner that lies in the planes of all the `faces`.
  [[nodiscard]] auto crossing_near(const Triangles& triangles,
                                   const std::vector<Facet>& facets,
                                   const std::set<std::size_t>& faces,
                                   std::uint32_t corner,
                                   float error) const -> std::optional<Triple> {
    // The least squares, held near the corner where the planes leave a way open.
    constexpr double k_hold = 1.0e-4;
    const Triple& from = m_corners.at(corner);
    std::array<std::array<double, 3>, 3> m{
        {{k_hold, 0, 0}, {0, k_hold, 0}, {0, 0, k_hold}}};
    std::array<double, 3> v{};
    const auto off = [&](std::size_t face, const Triple& at) {
      const std::uint32_t on = triangles[facets[face].triangles.front() * 3U];
      return dot(facets[face].facing, minus(m_corners.at(on), at));
    };
    for (const std::size_t face : faces) {
      const Triple& n = facets[face].facing;
      for (std::size_t a = 0; a < 3U; ++a) {
        v[a] += static_cast<double>(n[a]) * off(face, from);
        for (std::size_t b = 0; b < 3U; ++b) {
          m[a][b] += static_cast<double>(n[a]) * n[b];
        }
      }
    }
    const auto determinant = [](const std::array<std::array<double, 3>, 3>& of) {
      return (of[0][0] * ((of[1][1] * of[2][2]) - (of[1][2] * of[2][1]))) -
             (of[0][1] * ((of[1][0] * of[2][2]) - (of[1][2] * of[2][0]))) +
             (of[0][2] * ((of[1][0] * of[2][1]) - (of[1][1] * of[2][0])));
    };
    const double whole = determinant(m);
    Triple to = from;
    for (std::size_t axis = 0; axis < 3U; ++axis) {
      auto with = m;
      for (std::size_t row = 0; row < 3U; ++row) {
        with[row][axis] = v[row];
      }
      to[axis] += static_cast<float>(determinant(with) / whole);
    }
    const bool in_all_planes =
        std::all_of(faces.begin(), faces.end(), [&](std::size_t face) {
          return std::abs(off(face, to)) < k_in_plane * error;
        });
    if (!in_all_planes || length(minus(to, from)) > k_farthest_meeting * error) {
      return std::nullopt;
    }
    return to;
  }

  ModelCorners& m_corners;
};

} // namespace

auto without_narrow_facets(ModelCorners& corners,
                           const Triangles& triangles,
                           float error) -> std::optional<Trimmed> {
  return Trimmer(corners).trim(triangles, error);
}

} // namespace Render::GL
