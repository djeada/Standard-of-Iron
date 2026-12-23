#include "render/geom/detail_build.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <map>
#include <meshoptimizer.h>
#include <numeric>
#include <optional>
#include <set>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <utility>

#include "render/geom/detail_corners.h"
#include "render/geom/detail_facets.h"
#include "render/geom/detail_moving.h"
#include "render/geom/triple.h"

namespace Render::GL {

namespace {

using namespace InSpace;

constexpr auto k_none = std::numeric_limits<std::uint32_t>::max();
// A coarser version that saves less than this share of the triangles is left out.
constexpr double k_least_saving = 0.15;
// The coarsest version is a sixteenth of the model's size off, and each one before at
// least so many times less. The finest is this share of it off, and no more than this
// many metres.
constexpr float k_finest_error = 1.0F / 1024.0F;
constexpr float k_finest_error_metres = 0.01F;
constexpr float k_next_error = 1.6F;
constexpr float k_coarsest_error = 1.0F / 16.0F;
// Specks to be thinned out together lie within this many errors of each other.
constexpr float k_neighbourhood = 2.0F;
// What measures less than this many errors from end to end is a speck, and what is no
// thicker than that is a stick. Neither fills a pixel by the time it is drawn that way.
constexpr float k_unresolved = 2.0F;
// Leaves and other open sheets lie about in heaps where nobody follows a single one.
// They may grow to this many errors in size where they are thinned out.
constexpr float k_grown_leaf = 3.0F;
// The share of its area a part has to go on covering: a crown must not grow thin
// because every leaf of it lost its tip. What is only a few errors wide may lose more,
// but never more than this many errors of its width, and at least this share stays.
constexpr float k_most_cover = 0.95F;
constexpr float k_least_cover = 0.75F;
constexpr float k_lost_width = 0.5F;
using Triangles = std::vector<std::uint32_t>;

// A piece of the model that hangs together: a wall, a column, a leaf.
struct Part {
  Frame frame;
  Triple middle{};
  // How far it reaches along the axes of its frame, from end to end.
  std::array<float, 3> size{};
  float area{0.0F};
  // What it has to go on covering: all but the facets it was relieved of.
  float cover{0.0F};
  std::uint32_t first_corner{0};
  std::uint64_t kind{0};
  // The whole skin of something solid.
  bool closed{false};
  // Its triangles are wound the wrong way round for the way its normals point.
  bool turned{false};
  // It shares a seam with another part, which must not open.
  bool joined{false};
  Triangles triangles;
};

class Reducer {
public:
  Reducer(const CornerFormat& format,
          std::vector<std::uint32_t>& corners,
          std::span<const std::uint32_t> indices)
      : m_format(format)
      , m_corners(format, corners, indices) {
    find_parts(indices);
    m_whole = m_parts;
  }

  [[nodiscard]] auto size() const -> float { return m_corners.model_size(); }

  // Makes the version in which no surface is moved by more than `error`. Flat faces
  // stay in their planes, so that a slab still lies on top of what it covers. Each
  // version is made from the whole model, or they would drift away from it.
  void reduce(float error) {
    m_parts = m_whole;
    std::map<std::tuple<std::uint64_t, int, int, int>, std::vector<std::size_t>> specks;
    std::vector<std::size_t> rest;
    for (std::size_t i = 0; i < m_parts.size(); ++i) {
      Part& part = m_parts[i];
      if (part.triangles.empty()) {
        continue;
      }
      if (part.size[0] < k_unresolved * error) {
        const auto cell = [&](std::size_t axis) {
          return static_cast<int>(
              std::floor(part.middle[axis] / (k_neighbourhood * error)));
        };
        specks[{part.kind, cell(0), cell(1), cell(2)}].push_back(i);
        continue;
      }
      if (part.size[1] < k_unresolved * error) {
        make_stick(part);
        continue;
      }
      if (m_format.moving == nullptr) {
        drop_narrow_facets(part, error);
      }
      rest.push_back(i);
    }
    simplify(std::move(rest), error);
    for (auto& [where, together] : specks) {
      thin_out(together, error);
    }
  }

  struct Drawn {
    Triangles triangles;
    std::uint32_t closed{0};
  };

  // The closed parts come first.
  [[nodiscard]] auto drawn() const -> Drawn {
    Drawn out;
    for (const bool closed : {true, false}) {
      for (const Part& part : m_parts) {
        if ((part.closed && m_format.may_turn) == closed) {
          out.triangles.insert(
              out.triangles.end(), part.triangles.begin(), part.triangles.end());
        }
      }
      if (closed) {
        out.closed = static_cast<std::uint32_t>(out.triangles.size());
      }
    }
    return out;
  }

private:
  void find_parts(std::span<const std::uint32_t> indices) {
    std::vector<std::uint32_t> up(m_corners.count());
    std::iota(up.begin(), up.end(), 0U);
    const auto root = [&up](std::uint32_t corner) {
      while (up[corner] != corner) {
        corner = up[corner] = up[up[corner]];
      }
      return corner;
    };
    for (std::size_t i = 0; i + 2U < indices.size(); i += 3U) {
      const std::uint32_t a = root(m_corners.place(indices[i]));
      for (const std::uint32_t other : {indices[i + 1U], indices[i + 2U]}) {
        const std::uint32_t b = root(m_corners.place(other));
        up[std::max(a, b)] = std::min(a, b);
      }
    }
    std::unordered_map<std::uint32_t, std::size_t> part_at;
    for (std::size_t i = 0; i + 2U < indices.size(); i += 3U) {
      const std::array<std::uint32_t, 3> at{m_corners.place(indices[i]),
                                            m_corners.place(indices[i + 1U]),
                                            m_corners.place(indices[i + 2U])};
      if (at[0] == at[1] || at[1] == at[2] || at[2] == at[0]) {
        // Without any area, as at the poles of a ball.
        continue;
      }
      const std::uint32_t id = root(at[0]);
      const auto [found, is_new] = part_at.try_emplace(id, m_parts.size());
      if (is_new) {
        m_parts.push_back({.first_corner = id, .kind = m_corners.kind(id)});
      }
      Triangles& triangles = m_parts[found->second].triangles;
      triangles.insert(triangles.end(), {indices[i], indices[i + 1U], indices[i + 2U]});
    }
    for (std::size_t part = 0; part < m_parts.size(); ++part) {
      for (const std::uint32_t corner : m_parts[part].triangles) {
        m_corners.set_part(corner, static_cast<std::uint32_t>(part));
      }
      face_outward(m_parts[part]);
      measure(m_parts[part]);
    }
    if (m_format.moving != nullptr) {
      find_seams();
    }
  }

  void find_seams() {
    std::map<Triple, std::size_t> part_at;
    for (std::size_t i = 0; i < m_parts.size(); ++i) {
      for (const std::uint32_t corner : m_parts[i].triangles) {
        const std::size_t other =
            part_at.try_emplace(m_corners.at(corner), i).first->second;
        if (other != i) {
          m_parts[i].joined = true;
          m_parts[other].joined = true;
        }
      }
    }
  }

  // How much the winding of a triangle agrees with the normals at its corners.
  [[nodiscard]] auto agreement(const Triangles& triangles,
                               std::size_t first) const -> float {
    const Triple across = m_corners.across(&triangles[first]);
    float sum = 0.0F;
    for (std::size_t corner = 0; corner < 3U; ++corner) {
      sum += dot(across, m_corners.facing(triangles[first + corner]));
    }
    return sum;
  }

  void face_outward(Part& part) const {
    if (m_format.may_turn) {
      wind_alike(part);
    }
    float sum = 0.0F;
    for (std::size_t i = 0; i + 2U < part.triangles.size(); i += 3U) {
      sum += agreement(part.triangles, i);
    }
    part.turned = sum < 0.0F;
    part.closed = is_closed(part);
  }

  // Winds triangles that share an edge the same way round, and all of them the way most
  // of their normals point. Models are put together from pieces made in many ways, and
  // the simplifier takes an edge between two that disagree for the rim of a hole.
  void wind_alike(Part& part) const {
    const std::size_t count = part.triangles.size() / 3U;
    std::map<ModelCorners::Edge, std::vector<std::size_t>> beside;
    for (std::size_t i = 0; i < count * 3U; ++i) {
      beside[m_corners.edge(&part.triangles[(i / 3U) * 3U], i % 3U)].push_back(i);
    }
    enum class Turn : std::uint8_t {
      Unknown,
      Keep,
      Swap
    };
    std::vector<Turn> turns(count, Turn::Unknown);
    std::vector<std::size_t> together;
    for (std::size_t first = 0; first < count; ++first) {
      if (turns[first] != Turn::Unknown) {
        continue;
      }
      turns[first] = Turn::Keep;
      together.assign(1U, first);
      float agrees = 0.0F;
      for (std::size_t next = 0; next < together.size(); ++next) {
        const std::size_t i = together[next];
        const float own = agreement(part.triangles, i * 3U);
        agrees += turns[i] == Turn::Keep ? own : -own;
        for (std::size_t corner = 0; corner < 3U; ++corner) {
          const auto& edge = beside[m_corners.edge(&part.triangles[i * 3U], corner)];
          if (edge.size() != 2U) {
            continue;
          }
          const std::size_t here = (i * 3U) + corner;
          const std::size_t there = edge[edge[0] == here ? 1U : 0U];
          Turn& other = turns[there / 3U];
          if (other == Turn::Unknown) {
            const bool alike = m_corners.place(part.triangles[here]) !=
                               m_corners.place(part.triangles[there]);
            other = alike == (turns[i] == Turn::Keep) ? Turn::Keep : Turn::Swap;
            together.push_back(there / 3U);
          }
        }
      }
      for (const std::size_t i : together) {
        if ((turns[i] == Turn::Swap) != (agrees < 0.0F)) {
          std::swap(part.triangles[(i * 3U) + 1U], part.triangles[(i * 3U) + 2U]);
        }
      }
    }
  }

  // Whether the part is the whole skin of something solid, so that whoever looks at it
  // from outside never sees the back of a triangle.
  [[nodiscard]] auto is_closed(const Part& part) const -> bool {
    std::map<std::pair<std::uint32_t, std::uint32_t>, int> edges;
    const Triple& from = m_corners.at(part.triangles.front());
    double volume = 0.0;
    for (std::size_t i = 0; i + 2U < part.triangles.size(); i += 3U) {
      for (std::size_t corner = 0; corner < 3U; ++corner) {
        ++edges[{m_corners.place(part.triangles[i + corner]),
                 m_corners.place(part.triangles[i + ((corner + 1U) % 3U)])}];
      }
      volume += dot(m_corners.across(&part.triangles[i]),
                    minus(m_corners.at(part.triangles[i]), from));
    }
    return (part.turned ? -volume : volume) > 0.0 &&
           std::all_of(edges.begin(), edges.end(), [&edges](const auto& edge) {
             const auto back = edges.find({edge.first.second, edge.first.first});
             return back != edges.end() && back->second == edge.second;
           });
  }

  // New triangles are wound the way the part's own ones are.
  void add_triangle(const Part& part,
                    Triangles& to,
                    std::uint32_t a,
                    std::uint32_t b,
                    std::uint32_t c) const {
    to.insert(to.end(), {a, part.turned ? c : b, part.turned ? b : c});
  }

  // Bevels and the rims of slabs are left out once they are too narrow to be seen.
  void drop_narrow_facets(Part& part, float error) {
    auto trimmed = without_narrow_facets(m_corners, part.triangles, error);
    if (!trimmed.has_value()) {
      return;
    }
    part.triangles = std::move(trimmed->triangles);
    part.cover = std::min(part.cover, trimmed->area);
    part.closed = part.closed && is_closed(part);
  }

  void measure(Part& part) const {
    const auto resting = [this](std::uint32_t corner) {
      return m_corners.at(corner);
    };
    const Box box = box_around(part.triangles, resting);
    part.area = box.area;
    part.cover = box.area;
    part.frame = box.frame;
    part.size = box.size;
    part.middle = box.middle;
    // An arm that hangs down is thin, and an arm that bends is not.
    for (std::size_t pose = 0; pose < m_corners.pose_count(); ++pose) {
      const Box bent = box_around(part.triangles, [&](std::uint32_t corner) {
        return m_corners.posed(corner, pose);
      });
      for (std::size_t axis = 0; axis < 3U; ++axis) {
        part.size[axis] = std::max(part.size[axis], bent.size[axis]);
      }
    }
  }

  // The box around some triangles that lies the way they do.
  struct Box {
    Frame frame;
    std::array<float, 3> size{};
    Triple middle{};
    float area{0.0F};
  };
  template <typename Where>
  [[nodiscard]] static auto box_around(const Triangles& triangles,
                                       const Where& where) -> Box {
    std::vector<Triple> at(triangles.size());
    std::transform(triangles.begin(), triangles.end(), at.begin(), where);
    std::array<double, 3> mean{};
    double total = 0.0;
    const auto each = [&](const auto& visit) {
      for (std::size_t i = 0; i + 2U < at.size(); i += 3U) {
        const double area =
            0.5 * length(cross(minus(at[i + 1U], at[i]), minus(at[i + 2U], at[i])));
        for (std::size_t corner = 0; corner < 3U; ++corner) {
          visit(at[i + corner], area / 3.0);
        }
      }
    };
    each([&](const Triple& p, double weight) {
      total += weight;
      for (std::size_t axis = 0; axis < 3U; ++axis) {
        mean[axis] += weight * p[axis];
      }
    });
    Box box;
    box.area = static_cast<float>(total);
    if (total <= 0.0) {
      return box;
    }
    for (double& along : mean) {
      along /= total;
    }
    std::array<std::array<double, 3>, 3> spread{};
    each([&](const Triple& p, double weight) {
      for (std::size_t a = 0; a < 3U; ++a) {
        for (std::size_t b = 0; b < 3U; ++b) {
          spread[a][b] += weight * (p[a] - mean[a]) * (p[b] - mean[b]) / total;
        }
      }
    });
    box.frame = principal_frame(spread);
    for (std::size_t i = 0; i < 3U; ++i) {
      float low = std::numeric_limits<float>::max();
      float high = std::numeric_limits<float>::lowest();
      for (const Triple& p : at) {
        const float along = dot(p, box.frame.axes[i]);
        low = std::min(low, along);
        high = std::max(high, along);
      }
      box.size[i] = high - low;
      box.middle = plus(box.middle, times(box.frame.axes[i], 0.5F * (low + high)));
    }
    return box;
  }

  // Three sides without ends, as thick at either end as the part, that cover as much
  // from all around.
  void make_stick(Part& part) {
    if (part.triangles.size() <= 18U) {
      return;
    }
    const Triple& along = part.frame.axes[0];
    float sides = 0.0F;
    for (std::size_t i = 0; i + 2U < part.triangles.size(); i += 3U) {
      const Triple normal = m_corners.across(&part.triangles[i]);
      if (std::abs(dot(normal, along)) < 0.7F * length(normal)) {
        sides += 0.5F * length(normal);
      }
    }
    std::array<float, 2> thick{};
    std::array<float, 2> count{};
    for (const std::uint32_t corner : part.triangles) {
      const Triple from = minus(m_corners.at(corner), part.middle);
      const float height = dot(from, along);
      const std::size_t end = height > 0.0F ? 1U : 0U;
      thick[end] += length(minus(from, times(along, height)));
      count[end] += 1.0F;
    }
    for (std::size_t end = 0; end < 2U; ++end) {
      thick[end] = count[end] > 0.0F ? thick[end] / count[end] : 0.0F;
    }
    const float mean = 0.5F * (thick[0] + thick[1]);
    if (sides <= 0.0F || mean <= 0.0F) {
      return;
    }
    // A three-sided prism of radius r has 3 * sqrt(3) * r of side per length.
    const float growth =
        sides / (3.0F * std::sqrt(3.0F) * mean * std::max(part.size[0], 1.0e-6F));
    const Triple up = any_across(along);
    const Triple side = cross(along, up);
    std::array<std::array<Triple, 3>, 2> at{};
    for (std::size_t end = 0; end < 2U; ++end) {
      const Triple middle =
          plus(part.middle, times(along, (end == 0U ? -0.5F : 0.5F) * part.size[0]));
      for (std::size_t i = 0; i < 3U; ++i) {
        const float turn = (static_cast<float>(i) - 1.0F) * 2.0943951F + 1.0471976F;
        at[end][i] =
            plus(middle,
                 times(plus(times(up, std::cos(turn)), times(side, std::sin(turn))),
                       thick[end] * growth));
      }
    }
    Triangles made;
    const Triangles was = std::move(part.triangles);
    for (std::size_t i = 0; i < 3U; ++i) {
      const std::size_t next = (i + 1U) % 3U;
      const Triple normal = unit(cross(minus(at[0][next], at[0][i]), along));
      const std::uint32_t low = corner_like(was, normal, at[0][i]);
      const std::uint32_t high = corner_like(was, normal, at[1][i]);
      const std::array<std::uint32_t, 4> quad{m_corners.add_like(low, at[0][i]),
                                              m_corners.add_like(low, at[0][next]),
                                              m_corners.add_like(high, at[1][next]),
                                              m_corners.add_like(high, at[1][i])};
      add_triangle(part, made, quad[0], quad[1], quad[2]);
      add_triangle(part, made, quad[0], quad[2], quad[3]);
    }
    part.triangles = std::move(made);
  }

  // The corner that looks most like one at `at` facing along `normal` should.
  [[nodiscard]] auto corner_like(const Triangles& triangles,
                                 const Triple& normal,
                                 const Triple& at) const -> std::uint32_t {
    float farthest = 1.0e-6F;
    for (const std::uint32_t corner : triangles) {
      farthest = std::max(farthest, length(minus(m_corners.at(corner), at)));
    }
    std::uint32_t best = triangles.front();
    float best_fit = std::numeric_limits<float>::lowest();
    for (const std::uint32_t corner : triangles) {
      const float fit = dot(m_corners.facing(corner), normal) -
                        (length(minus(m_corners.at(corner), at)) / farthest);
      if (fit > best_fit) {
        best_fit = fit;
        best = corner;
      }
    }
    return best;
  }

  // Nobody can tell specks apart. Of those lying together only as many are left as it
  // takes to cover the same area, enlarged up to the size nobody can make out.
  void thin_out(std::vector<std::size_t>& together, float error) {
    float wanted = 0.0F;
    for (const std::size_t i : together) {
      wanted += m_parts[i].area;
    }
    const auto room = [&](std::size_t i) {
      const Part& part = m_parts[i];
      const float growth =
          (part.closed ? 1.0F : k_grown_leaf) * error / std::max(part.size[0], 1.0e-6F);
      return part.area * growth * growth;
    };
    std::sort(together.begin(), together.end(), [&](std::size_t a, std::size_t b) {
      return std::pair(-room(a), a) < std::pair(-room(b), b);
    });
    std::size_t kept = 0;
    float covered = 0.0F;
    for (float possible = 0.0F; kept < together.size() && possible < wanted; ++kept) {
      possible += room(together[kept]);
      covered += m_parts[together[kept]].area;
    }
    const float growth = covered > 0.0F ? std::sqrt(wanted / covered) : 1.0F;
    for (std::size_t i = 0; i < together.size(); ++i) {
      Part& part = m_parts[together[i]];
      if (i >= kept) {
        part.triangles.clear();
        continue;
      }
      make_speck(part);
      if (growth > 1.01F) {
        std::map<std::uint32_t, std::uint32_t> moved;
        for (std::uint32_t& corner : part.triangles) {
          const auto [found, is_new] = moved.try_emplace(corner, 0U);
          if (is_new) {
            found->second = m_corners.add_like(
                corner,
                plus(part.middle,
                     times(minus(m_corners.at(corner), part.middle), growth)));
          }
          corner = found->second;
        }
        part.area *= growth * growth;
        for (float& size : part.size) {
          size *= growth;
        }
      }
    }
  }

  // Four triangles around the middle that cover as much from all around.
  void make_speck(Part& part) {
    if (part.triangles.size() <= 12U) {
      return;
    }
    constexpr std::array<Triple, 4> k_tips{{{0.0F, 1.0F, 0.0F},
                                            {0.942809F, -0.333333F, 0.0F},
                                            {-0.471405F, -0.333333F, 0.816497F},
                                            {-0.471405F, -0.333333F, -0.816497F}}};
    // A tetrahedron of radius r has 8 / sqrt(3) * r * r of surface.
    const float radius = std::sqrt(part.area * std::sqrt(3.0F) / 8.0F);
    const Triangles was = std::move(part.triangles);
    part.triangles.clear();
    constexpr std::array<std::array<std::size_t, 3>, 4> k_faces{
        {{0, 2, 1}, {0, 3, 2}, {0, 1, 3}, {1, 2, 3}}};
    for (const auto& face : k_faces) {
      std::array<Triple, 3> at{};
      for (std::size_t i = 0; i < 3U; ++i) {
        at[i] = plus(part.middle, times(k_tips[face[i]], radius));
      }
      const Triple normal = unit(cross(minus(at[1], at[0]), minus(at[2], at[0])));
      const std::uint32_t like = corner_like(was, normal, at[0]);
      add_triangle(part,
                   part.triangles,
                   m_corners.add_like(like, at[0]),
                   m_corners.add_like(like, at[1]),
                   m_corners.add_like(like, at[2]));
    }
  }

  // Something round loses a little all around with every corner it loses. This lets it
  // grow until it covers as much as before, by no more than `error`. Its flat faces
  // stay in their planes.
  auto grow_back(Triangles& triangles, const Part& part, float error) -> bool {
    const float enough =
        part.cover * std::clamp(1.0F - (k_lost_width * error / part.size[1]),
                                k_least_cover,
                                k_most_cover);
    float flat = 0.0F;
    float round = 0.0F;
    float widest = 0.0F;
    Triple plane{};
    bool level = true;
    for (std::size_t i = 0; i + 2U < triangles.size(); i += 3U) {
      const Triple across = m_corners.across(&triangles[i]);
      const float area = 0.5F * length(across);
      if (!m_corners.is_flat(&triangles[i])) {
        round += area;
        continue;
      }
      flat += area;
      if (widest == 0.0F) {
        plane = unit(across);
      }
      widest = std::max(widest, area);
      level = level && std::abs(dot(plane, across)) > 0.999F * length(across);
    }
    const float covered = flat + round;
    if (covered >= part.cover * 0.985F) {
      return true;
    }
    if (covered <= 0.0F || !level || part.joined) {
      return covered >= enough;
    }
    const bool uniform = flat <= 0.0F;
    // Across its flat faces a part covers flat * g * g + round * g when it grows by g.
    float growth =
        uniform ? std::sqrt(part.cover / round)
                : (std::sqrt((round * round) + (4.0F * flat * part.cover)) - round) /
                      (2.0F * flat);
    const auto from_middle = [&](std::uint32_t corner) {
      const Triple out = minus(m_corners.at(corner), part.middle);
      return uniform ? out : minus(out, times(plane, dot(out, plane)));
    };
    float reach = 0.0F;
    for (const std::uint32_t corner : triangles) {
      reach = std::max(reach, length(from_middle(corner)));
    }
    growth = std::min(growth, 1.0F + (error / std::max(reach, 1.0e-6F)));
    const float now =
        uniform ? round * growth * growth : (flat * growth * growth) + (round * growth);
    if (now < enough) {
      return false;
    }
    std::map<std::uint32_t, std::uint32_t> moved;
    for (std::uint32_t& corner : triangles) {
      const auto [found, is_new] = moved.try_emplace(corner, 0U);
      if (is_new) {
        found->second = m_corners.add_like(
            corner,
            plus(m_corners.at(corner), times(from_middle(corner), growth - 1.0F)));
      }
      corner = found->second;
    }
    return true;
  }

  [[nodiscard]] auto simplify_still(const Triangles& triangles,
                                    float error) const -> Triangles {
    Triangles left(triangles.size());
    left.resize(meshopt_simplify(left.data(),
                                 triangles.data(),
                                 triangles.size(),
                                 m_corners.positions().front().data(),
                                 m_corners.positions().size(),
                                 sizeof(Triple),
                                 0U,
                                 error,
                                 meshopt_SimplifyErrorAbsolute | meshopt_SimplifySparse,
                                 nullptr));
    return left;
  }

  // Parts that would lose too much of what they cover are tried again more carefully,
  // and otherwise stay as they are.
  void simplify(std::vector<std::size_t> parts, float error) {
    for (const float share : {1.0F, 0.5F, 0.25F}) {
      Triangles triangles;
      for (const std::size_t i : parts) {
        const Triangles& part = m_parts[i].triangles;
        triangles.insert(triangles.end(), part.begin(), part.end());
      }
      if (triangles.empty()) {
        return;
      }
      const Triangles left = m_format.moving != nullptr
                                 ? simplify_moving(m_corners, triangles, error * share)
                                 : simplify_still(triangles, error * share);
      std::map<std::size_t, Triangles> now;
      for (std::size_t i = 0; i + 2U < left.size(); i += 3U) {
        Triangles& part = now[m_corners.part(left[i])];
        part.insert(part.end(), {left[i], left[i + 1U], left[i + 2U]});
      }
      std::vector<std::size_t> again;
      for (const std::size_t i : parts) {
        if (now[i].size() == m_parts[i].triangles.size()) {
          continue;
        }
        if (grow_back(now[i], m_parts[i], error)) {
          m_parts[i].triangles = std::move(now[i]);
        } else {
          again.push_back(i);
        }
      }
      parts = std::move(again);
    }
  }

  const CornerFormat& m_format;
  ModelCorners m_corners;
  std::vector<Part> m_whole;
  std::vector<Part> m_parts;
};

// Leaves out the corners no version uses, keeps those that are alike once and puts them
// in the order they are drawn in.
void keep_used_corners(std::size_t words,
                       std::vector<std::uint32_t>& corners,
                       std::vector<std::uint32_t>& indices) {
  std::vector<std::uint32_t> now(corners.size() / words, k_none);
  std::unordered_map<std::string_view, std::uint32_t> known;
  std::vector<std::uint32_t> rows;
  for (std::uint32_t& index : indices) {
    if (now[index] == k_none) {
      const auto row = std::span(corners).subspan(index * words, words);
      const auto [found, is_new] = known.try_emplace(
          std::string_view(reinterpret_cast<const char*>(row.data()), row.size_bytes()),
          static_cast<std::uint32_t>(known.size()));
      if (is_new) {
        rows.insert(rows.end(), row.begin(), row.end());
      }
      now[index] = found->second;
    }
    index = now[index];
  }
  corners = std::move(rows);
}

} // namespace

auto add_coarser_versions(const CornerFormat& format,
                          std::vector<std::uint32_t>& corners,
                          std::vector<std::uint32_t>& indices) -> DetailLevels {
  if (indices.size() < 3U || format.words == 0U) {
    return DetailLevels(static_cast<std::uint32_t>(indices.size()));
  }
  Reducer reducer(format, corners, indices);
  indices.clear();
  DetailLevels levels;
  const auto add = [&](float error) {
    const auto [triangles, closed] = reducer.drawn();
    levels.add_coarser({.first_index = static_cast<std::uint32_t>(indices.size()),
                        .index_count = static_cast<std::uint32_t>(triangles.size()),
                        .closed_count = closed,
                        .error = error});
    // The two stretches are drawn apart, so each is put in a good order by itself.
    const auto put_in_order = [&](std::size_t first, std::size_t count) {
      if (count > 0U) {
        const std::size_t at = indices.size();
        indices.resize(at + count);
        meshopt_optimizeVertexCache(indices.data() + at,
                                    triangles.data() + first,
                                    count,
                                    corners.size() / format.words);
      }
    };
    put_in_order(0U, closed);
    put_in_order(closed, triangles.size() - closed);
    return triangles.size();
  };
  auto kept = static_cast<double>(add(0.0F));
  const float coarsest = reducer.size() * k_coarsest_error;
  const float finest = std::min(reducer.size() * k_finest_error, k_finest_error_metres);
  const float range = std::log(coarsest / finest);
  // One version is the model itself, and the last one is there whatever comes before.
  const float steps = std::clamp(std::round(range / std::log(k_next_error)),
                                 1.0F,
                                 static_cast<float>(DetailLevels::k_most - 2U));
  for (float step = steps; step >= 0.0F; step -= 1.0F) {
    const float error = coarsest * std::exp(-range * step / steps);
    reducer.reduce(error);
    if (static_cast<double>(reducer.drawn().triangles.size()) <=
        kept * (1.0 - k_least_saving)) {
      kept = static_cast<double>(add(error));
    }
  }
  keep_used_corners(format.words, corners, indices);
  return levels;
}

} // namespace Render::GL
