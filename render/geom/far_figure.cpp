#include "render/geom/far_figure.h"

#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <map>
#include <meshoptimizer.h>
#include <numbers>
#include <numeric>
#include <tuple>
#include <utility>

#include "render/geom/triple.h"

namespace Render::GL {

using namespace InSpace;

namespace {

using Triangles = std::vector<std::uint32_t>;
using Places = std::vector<Triple>;

constexpr auto k_none = std::numeric_limits<std::uint32_t>::max();

// How far off the finest version is, as a share of how large the body is. The picture
// is allowed that much once a man is less than 45 pixels tall.
constexpr float k_finest_error = 1.0F / 120.0F;
constexpr float k_coarsest_error = 1.0F / 14.0F;
constexpr float k_next_error = 1.42F;
// A version has to save this share of the one before it to be worth its room.
constexpr float k_least_saving = 0.15F;

// So many times somebody is looked at from two opposite sides, in the pose at rest and
// in so many others.
constexpr std::size_t k_views = 16;
constexpr std::size_t k_most_poses = 3;
// Where nobody may tell the difference, a pixel is as large as this many errors.
constexpr float k_pixel = 2.8F;
constexpr float k_dots_per_pixel = 4.0F;
// The share of a pixel a part has to cover, on average, to be drawn at all.
constexpr float k_least_part = 0.25F;
// The share of what can be seen of a part that has to be left of it.
constexpr float k_least_cover = 0.7F;
// A triangle shows its back if that makes up this share of what can be seen of it.
constexpr float k_shows_back = 0.02F;
// Two sides this much of which lie back to back are those of one sheet.
constexpr float k_back_to_back = 0.7F;

// Turning a face by a right angle, or moving a pattern by its whole width, counts as
// much as moving the surface by this many errors.
constexpr float k_other_light = 1.5F;
constexpr float k_pattern_off = 1.0F;

struct Model {
  std::vector<RiggedVertex> corners;
  Triangles triangles;
};

auto across(const Model& model, std::size_t triangle) -> Triple {
  const auto at = [&](std::size_t corner) -> const Triple& {
    return model.corners[model.triangles[triangle + corner]].position_bone_local;
  };
  return cross(minus(at(1U), at(0U)), minus(at(2U), at(0U)));
}

// Every triangle gets corners of a single colour, that of its last one, which is what
// it is drawn in. And each is turned to face the way its corners do.
auto put_together(std::span<const FigurePart> parts) -> Model {
  Model all;
  for (const FigurePart& part : parts) {
    const auto first = static_cast<std::uint32_t>(all.corners.size());
    all.corners.insert(all.corners.end(), part.vertices.begin(), part.vertices.end());
    std::map<std::pair<std::uint32_t, std::uint8_t>, std::uint32_t> in_other_color;
    for (std::size_t i = 0; i + 2U < part.indices.size(); i += 3U) {
      const std::uint8_t color = part.vertices[part.indices[i + 2U]].color_role;
      for (std::size_t corner = 0; corner < 3U; ++corner) {
        std::uint32_t index = first + part.indices[i + corner];
        if (all.corners[index].color_role != color) {
          const auto [found, is_new] = in_other_color.try_emplace(
              {index, color}, static_cast<std::uint32_t>(all.corners.size()));
          if (is_new) {
            RiggedVertex copy = all.corners[index];
            copy.color_role = color;
            all.corners.push_back(copy);
          }
          index = found->second;
        }
        all.triangles.push_back(index);
      }
      const std::size_t triangle = all.triangles.size() - 3U;
      Triple faces{};
      for (std::size_t corner = 0; corner < 3U; ++corner) {
        faces = plus(faces,
                     all.corners[all.triangles[triangle + corner]].normal_bone_local);
      }
      if (dot(faces, across(all, triangle)) < 0.0F) {
        std::swap(all.triangles[triangle], all.triangles[triangle + 1U]);
      }
    }
  }
  return all;
}

auto places_in(const std::vector<RiggedVertex>& corners,
               std::span<const QMatrix4x4> pose) -> Places {
  Places places;
  places.reserve(corners.size());
  for (const RiggedVertex& corner : corners) {
    if (pose.empty()) {
      places.push_back(corner.position_bone_local);
      continue;
    }
    const auto& [x, y, z] = corner.position_bone_local;
    QVector3D sum;
    for (std::size_t i = 0; i < corner.bone_weights.size(); ++i) {
      if (corner.bone_weights[i] > 0.0F && corner.bone_indices[i] < pose.size()) {
        sum += corner.bone_weights[i] *
               pose[corner.bone_indices[i]].map(QVector3D(x, y, z));
      }
    }
    places.push_back({sum.x(), sum.y(), sum.z()});
  }
  return places;
}

// The area that can be seen of a triangle, averaged over all sides and poses.
struct Seen {
  float front{0.0F};
  float back{0.0F};

  [[nodiscard]] auto all() const -> float { return front + back; }
};

class Onlooker {
public:
  Onlooker(std::span<const QMatrix4x4> poses, std::size_t bone_count) {
    m_poses.emplace_back();
    const std::size_t count = bone_count != 0U ? poses.size() / bone_count : 0U;
    for (std::size_t i = 0; i < std::min(count, k_most_poses); ++i) {
      m_poses.push_back(poses.subspan(i * bone_count, bone_count));
    }
    // Evenly spread over half a sphere.
    constexpr float k_turn = std::numbers::pi_v<float> * 0.76393202F;
    for (std::size_t i = 0; i < k_views; ++i) {
      const float up = 1.0F - ((static_cast<float>(i) + 0.5F) / k_views);
      const float out = std::sqrt(1.0F - (up * up));
      const float turn = k_turn * static_cast<float>(i);
      m_sides.push_back({out * std::cos(turn), up, out * std::sin(turn)});
    }
  }

  // What the triangles looked at from now on are made of.
  void watch(const std::vector<RiggedVertex>& corners) {
    m_places.clear();
    for (const auto pose : m_poses) {
      m_places.push_back(places_in(corners, pose));
    }
  }

  // What a picture with dots of this size shows of each triangle.
  [[nodiscard]] auto look(const Triangles& triangles,
                          float dot_size) -> std::vector<Seen> {
    std::vector<Seen> seen(triangles.size() / 3U);
    const float share =
        dot_size * dot_size / static_cast<float>(m_poses.size() * m_sides.size() * 2U);
    for (const Places& places : m_places) {
      for (const Triple& side : m_sides) {
        take_pictures(places, triangles, side, dot_size);
        for (const Dot& dot : m_dots) {
          if (dot.nearest != 0) {
            // Who faces one of the two sides turns its back on the other.
            const auto see = [&](std::int32_t number, bool front) {
              Seen& triangle = seen[static_cast<std::size_t>(std::abs(number)) - 1U];
              (front == (number > 0) ? triangle.front : triangle.back) += share;
            };
            see(dot.nearest, true);
            see(dot.furthest, false);
          }
        }
      }
    }
    return seen;
  }

private:
  // What two pictures of the same from opposite sides show in one place: the number of
  // the triangle nearest to the one side and to the other, from one, and less than zero
  // if it turns its back on the first side.
  struct Dot {
    float near{0.0F};
    float far{0.0F};
    std::int32_t nearest{0};
    std::int32_t furthest{0};
  };

  void take_pictures(const Places& places,
                     const Triangles& triangles,
                     const Triple& towards,
                     float dot_size) {
    m_dots.clear();
    if (triangles.empty()) {
      return;
    }
    const Triple up = any_across(towards);
    const Triple right = cross(up, towards);
    constexpr float k_far = std::numeric_limits<float>::max();
    Triple low{k_far, k_far, k_far};
    Triple high{-k_far, -k_far, -k_far};
    m_flat.resize(places.size());
    for (const std::uint32_t corner : triangles) {
      // In dots, but for the depth.
      const Triple& at = places[corner];
      const Triple flat{
          dot(at, right) / dot_size, dot(at, up) / dot_size, dot(at, towards)};
      m_flat[corner] = flat;
      for (std::size_t axis = 0; axis < 3U; ++axis) {
        low[axis] = std::min(low[axis], flat[axis]);
        high[axis] = std::max(high[axis], flat[axis]);
      }
    }
    const auto width = static_cast<std::size_t>(high[0] - low[0]) + 1U;
    const auto height = static_cast<std::size_t>(high[1] - low[1]) + 1U;
    m_dots.resize(width * height);

    for (std::size_t i = 0; i + 2U < triangles.size(); i += 3U) {
      // Whole numbers are in the middle of a dot.
      const Triple origin{low[0] + 0.5F, low[1] + 0.5F, 0.0F};
      const Triple a = minus(m_flat[triangles[i]], origin);
      const Triple b = minus(m_flat[triangles[i + 1U]], origin);
      const Triple c = minus(m_flat[triangles[i + 2U]], origin);
      const auto first = [](float x, float y, float z) {
        return static_cast<std::size_t>(std::max(std::ceil(std::min({x, y, z})), 0.0F));
      };
      const auto end = [](float x, float y, float z, std::size_t count) {
        const float last = std::floor(std::max({x, y, z}));
        return last < 0.0F ? 0U : std::min(static_cast<std::size_t>(last) + 1U, count);
      };
      const std::size_t first_x = first(a[0], b[0], c[0]);
      const std::size_t end_x = end(a[0], b[0], c[0], width);
      const std::size_t first_y = first(a[1], b[1], c[1]);
      const std::size_t end_y = end(a[1], b[1], c[1], height);
      const Triple ab = minus(b, a);
      const Triple ac = minus(c, a);
      const float twice = (ab[0] * ac[1]) - (ab[1] * ac[0]);
      if (first_x >= end_x || first_y >= end_y || std::abs(twice) < 1.0e-6F) {
        continue;
      }
      const float per_area = 1.0F / twice;
      const auto number =
          static_cast<std::int32_t>((i / 3U) + 1U) * (twice > 0.0F ? 1 : -1);
      for (std::size_t y = first_y; y < end_y; ++y) {
        const float from_y = static_cast<float>(y) - a[1];
        for (std::size_t x = first_x; x < end_x; ++x) {
          const float from_x = static_cast<float>(x) - a[0];
          const float to_b = ((from_x * ac[1]) - (from_y * ac[0])) * per_area;
          const float to_c = ((ab[0] * from_y) - (ab[1] * from_x)) * per_area;
          if (to_b < 0.0F || to_c < 0.0F || to_b + to_c > 1.0F) {
            continue;
          }
          const float depth = a[2] + (to_b * ab[2]) + (to_c * ac[2]);
          Dot& here = m_dots[(y * width) + x];
          if (here.nearest == 0 || depth > here.near) {
            here.near = depth;
            here.nearest = number;
          }
          if (here.furthest == 0 || depth < here.far) {
            here.far = depth;
            here.furthest = number;
          }
        }
      }
    }
  }

  std::vector<std::span<const QMatrix4x4>> m_poses;
  std::vector<Triple> m_sides;
  std::vector<Places> m_places;
  Places m_flat;
  std::vector<Dot> m_dots;
};

void keep_seen(Model& model, const std::vector<Seen>& seen) {
  Triangles left;
  for (std::size_t i = 0; i < seen.size(); ++i) {
    if (seen[i].all() > 0.0F) {
      const auto triangle =
          model.triangles.begin() + static_cast<std::ptrdiff_t>(i * 3U);
      left.insert(left.end(), triangle, triangle + 3);
    }
  }
  model.triangles = std::move(left);
}

// Corners with the same key move together in every pose.
using MoveKey = std::array<int, 3U + (2U * 4U)>;

auto move_key(const RiggedVertex& corner) -> MoveKey {
  constexpr float k_steps_per_metre = 10000.0F;
  constexpr float k_steps_of_pull = 50.0F;
  std::array<std::pair<int, int>, 4> pulls{};
  for (std::size_t i = 0; i < pulls.size(); ++i) {
    const auto steps =
        static_cast<int>(std::lround(corner.bone_weights[i] * k_steps_of_pull));
    pulls[i] =
        steps != 0 ? std::pair{corner.bone_indices[i] + 1, steps} : std::pair{0, 0};
  }
  std::sort(pulls.begin(), pulls.end());
  MoveKey key{};
  for (std::size_t axis = 0; axis < 3U; ++axis) {
    key[axis] = static_cast<int>(
        std::lround(corner.position_bone_local[axis] * k_steps_per_metre));
  }
  for (std::size_t i = 0; i < pulls.size(); ++i) {
    key[3U + (2U * i)] = pulls[i].first;
    key[4U + (2U * i)] = pulls[i].second;
  }
  return key;
}

// A hard edge has a corner for each of its sides, and may not be left out for as long
// as they are apart. This makes one of them, lit by all the sides. The two faces of a
// thin sheet stay two. What nobody sees does not count for the light.
auto without_hard_edges(const Model& model, const std::vector<Seen>& seen) -> Model {
  // The colour, and the whole number in front of a texture coordinate that picks a
  // pattern, say what a surface is made of.
  using Place = std::tuple<MoveKey, std::uint8_t, float>;
  constexpr float k_faces_away = -0.5F;

  std::vector<float> size(model.corners.size(), 0.0F);
  for (std::size_t i = 0; i < model.triangles.size(); i += 3U) {
    const float area = seen[i / 3U].all() > 0.0F ? length(across(model, i)) : 0.0F;
    for (std::size_t corner = 0; corner < 3U; ++corner) {
      size[model.triangles[i + corner]] += area;
    }
  }
  Model joined;
  std::vector<Triple> faces;
  std::map<Place, std::vector<std::uint32_t>> corners_at;
  std::vector<std::uint32_t> now(model.corners.size(), k_none);
  for (const std::uint32_t index : model.triangles) {
    if (now[index] != k_none) {
      continue;
    }
    const RiggedVertex& corner = model.corners[index];
    auto& here = corners_at[Place{
        move_key(corner), corner.color_role, std::floor(corner.tex_coord[0])}];
    const auto same = std::find_if(here.begin(), here.end(), [&](std::uint32_t other) {
      return dot(joined.corners[other].normal_bone_local, corner.normal_bone_local) >
             k_faces_away;
    });
    if (same != here.end()) {
      now[index] = *same;
    } else {
      now[index] = static_cast<std::uint32_t>(joined.corners.size());
      here.push_back(now[index]);
      joined.corners.push_back(corner);
      faces.push_back({});
    }
    faces[now[index]] =
        plus(faces[now[index]], times(corner.normal_bone_local, size[index]));
  }
  for (std::size_t i = 0; i < faces.size(); ++i) {
    if (length(faces[i]) > 1.0e-12F) {
      joined.corners[i].normal_bone_local = unit(faces[i]);
    }
  }
  for (std::size_t i = 0; i < model.triangles.size(); i += 3U) {
    const std::uint32_t a = now[model.triangles[i]];
    const std::uint32_t b = now[model.triangles[i + 1U]];
    const std::uint32_t c = now[model.triangles[i + 2U]];
    if (a != b && b != c && c != a) {
      joined.triangles.insert(joined.triangles.end(), {a, b, c});
    }
  }
  return joined;
}

// Which corners are joined by triangles, or by anything else.
class Groups {
public:
  explicit Groups(std::size_t count)
      : m_above(count) {
    std::iota(m_above.begin(), m_above.end(), 0U);
  }

  [[nodiscard]] auto of(std::uint32_t corner) -> std::uint32_t {
    while (m_above[corner] != corner) {
      corner = m_above[corner] = m_above[m_above[corner]];
    }
    return corner;
  }

  void join(std::uint32_t a, std::uint32_t b) { m_above[of(a)] = of(b); }

private:
  std::vector<std::uint32_t> m_above;
};

// Finds what lies right behind a corner and faces the other way: the inside of a cloak
// behind its outside.
class BackToBack {
public:
  BackToBack(const std::vector<RiggedVertex>& corners, float reach)
      : m_corners(corners)
      , m_reach(reach) {
    for (std::uint32_t i = 0; i < corners.size(); ++i) {
      m_near[cell_of(corners[i].position_bone_local)].push_back(i);
    }
  }

  [[nodiscard]] auto behind(std::uint32_t corner) const -> std::uint32_t {
    const RiggedVertex& from = m_corners[corner];
    const Cell middle = cell_of(from.position_bone_local);
    std::uint32_t found = k_none;
    float nearest = m_reach;
    for (int i = 0; i < 27; ++i) {
      const auto cell = m_near.find({middle[0] + (i % 3) - 1,
                                     middle[1] + ((i / 3) % 3) - 1,
                                     middle[2] + (i / 9) - 1});
      if (cell == m_near.end()) {
        continue;
      }
      for (const std::uint32_t other : cell->second) {
        const Triple there =
            minus(m_corners[other].position_bone_local, from.position_bone_local);
        const float distance = length(there);
        if (distance < nearest &&
            dot(m_corners[other].normal_bone_local, from.normal_bone_local) < -0.7F &&
            dot(there, from.normal_bone_local) <= -0.5F * distance) {
          nearest = distance;
          found = other;
        }
      }
    }
    return found;
  }

private:
  using Cell = std::array<int, 3>;

  [[nodiscard]] auto cell_of(const Triple& at) const -> Cell {
    return {static_cast<int>(std::floor(at[0] / m_reach)),
            static_cast<int>(std::floor(at[1] / m_reach)),
            static_cast<int>(std::floor(at[2] / m_reach))};
  }

  const std::vector<RiggedVertex>& m_corners;
  float m_reach;
  std::map<Cell, std::vector<std::uint32_t>> m_near;
};

// The corner of the other side for each corner of a sheet, and none for all others.
using Linings = std::vector<std::uint32_t>;

// The two sides of a cloak or a shield are closer to each other than a simple version
// is to the exact one. Simplified each by itself, the inside would come out through the
// outside. So the side that is seen less gives way to a copy of the other one, which
// every version gets anew, and which always lies the same distance behind it.
auto fold_sheets(Model& model, std::vector<Seen>& seen, float thickest) -> Linings {
  const auto opposed = [&](std::uint32_t a, std::uint32_t b) {
    return dot(model.corners[a].normal_bone_local, model.corners[b].normal_bone_local) <
           -0.5F;
  };
  const auto corners_of = [&](std::size_t triangle) {
    const auto at =
        model.triangles.begin() + static_cast<std::ptrdiff_t>(triangle * 3U);
    return std::array{at[0], at[1], at[2]};
  };
  const auto is_rim = [&](std::size_t triangle) {
    const auto [a, b, c] = corners_of(triangle);
    return opposed(a, b) || opposed(b, c) || opposed(c, a);
  };

  Groups sides(model.corners.size());
  for (std::size_t i = 0; i < seen.size(); ++i) {
    if (!is_rim(i)) {
      const auto [a, b, c] = corners_of(i);
      sides.join(a, b);
      sides.join(b, c);
    }
  }

  struct Side {
    std::size_t corners{0};
    float seen{0.0F};
    // How many corners have which other side behind them.
    std::map<std::uint32_t, std::size_t> behind;
  };
  std::map<std::uint32_t, Side> all;
  const BackToBack back_to_back(model.corners, thickest);
  std::vector<std::uint32_t> behind(model.corners.size(), k_none);
  for (std::uint32_t i = 0; i < model.corners.size(); ++i) {
    Side& side = all[sides.of(i)];
    ++side.corners;
    behind[i] = back_to_back.behind(i);
    if (behind[i] != k_none) {
      ++side.behind[sides.of(behind[i])];
    }
  }
  for (std::size_t i = 0; i < seen.size(); ++i) {
    all[sides.of(corners_of(i)[0])].seen += seen[i].all();
  }
  const auto lies_on = [&](std::uint32_t one, std::uint32_t other) {
    const Side& side = all[one];
    const auto found = side.behind.find(other);
    return found != side.behind.end() &&
           static_cast<float>(found->second) >=
               k_back_to_back * static_cast<float>(side.corners);
  };
  // The side that stays, and the one that gives way to it.
  std::map<std::uint32_t, std::uint32_t> gives_way;
  for (const auto& [one, side] : all) {
    for (const auto& [other, count] : side.behind) {
      if (one < other && lies_on(one, other) && lies_on(other, one)) {
        const bool first_stays = side.seen >= all[other].seen;
        gives_way.emplace(first_stays ? one : other, first_stays ? other : one);
      }
    }
  }

  // What the inside is made of, for each thing the outside is made of.
  using Material = std::pair<std::uint8_t, float>;
  const auto material = [&](std::uint32_t corner) {
    return Material{model.corners[corner].color_role,
                    std::floor(model.corners[corner].tex_coord[0])};
  };
  struct Inside {
    float thickness{0.0F};
    std::size_t corners{0};
    std::map<Material, std::map<Material, std::size_t>> made_of;
  };
  std::map<std::uint32_t, Inside> insides;
  for (std::uint32_t i = 0; i < model.corners.size(); ++i) {
    const auto stays = gives_way.find(sides.of(i));
    if (stays != gives_way.end() && behind[i] != k_none &&
        sides.of(behind[i]) == stays->second) {
      Inside& inside = insides[stays->first];
      inside.thickness += length(minus(model.corners[behind[i]].position_bone_local,
                                       model.corners[i].position_bone_local));
      ++inside.corners;
      ++inside.made_of[material(i)][material(behind[i])];
    }
  }

  const auto count = static_cast<std::uint32_t>(model.corners.size());
  Linings linings(count, k_none);
  std::map<std::uint32_t, bool> gone;
  for (const auto& [stays, goes] : gives_way) {
    gone[goes] = true;
  }
  Triangles left;
  std::vector<Seen> seen_left;
  for (std::size_t i = 0; i < seen.size(); ++i) {
    const auto corners = corners_of(i);
    const bool goes = std::any_of(corners.begin(), corners.end(), [&](auto corner) {
      return gone.contains(sides.of(corner));
    });
    // All of a sheet stays, since either side may be the one that is seen.
    if (!goes &&
        (seen[i].all() > 0.0F || gives_way.contains(sides.of(corners.front())))) {
      left.insert(left.end(), corners.begin(), corners.end());
      seen_left.push_back(seen[i]);
    }
  }
  for (std::uint32_t i = 0; i < count; ++i) {
    const auto found = insides.find(sides.of(i));
    if (found == insides.end()) {
      continue;
    }
    const Inside& inside = found->second;
    RiggedVertex corner = model.corners[i];
    if (const auto made_of = inside.made_of.find(material(i));
        made_of != inside.made_of.end()) {
      const auto most =
          std::max_element(made_of->second.begin(),
                           made_of->second.end(),
                           [](auto& a, auto& b) { return a.second < b.second; });
      corner.color_role = most->first.first;
      corner.tex_coord[0] += most->first.second - std::floor(corner.tex_coord[0]);
    }
    const float thickness = std::max(
        inside.thickness / static_cast<float>(inside.corners), 0.3F * thickest);
    corner.position_bone_local =
        minus(corner.position_bone_local, times(corner.normal_bone_local, thickness));
    corner.normal_bone_local = times(corner.normal_bone_local, -1.0F);
    linings[i] = static_cast<std::uint32_t>(model.corners.size());
    model.corners.push_back(corner);
  }
  linings.resize(model.corners.size(), k_none);
  model.triangles = std::move(left);
  seen = std::move(seen_left);
  return linings;
}

void add_linings(Triangles& triangles, const Linings& linings) {
  const std::size_t outside = triangles.size();
  for (std::size_t i = 0; i < outside; i += 3U) {
    const std::uint32_t a = linings[triangles[i]];
    const std::uint32_t b = linings[triangles[i + 1U]];
    const std::uint32_t c = linings[triangles[i + 2U]];
    if (a != k_none && b != k_none && c != k_none) {
      triangles.insert(triangles.end(), {a, c, b});
    }
  }
}

// Triangles that hang together. Those of each part lie one after the other.
struct Part {
  Triangles triangles;
  float seen{0.0F};
};

auto parts_of(const Model& model, const std::vector<Seen>& seen) -> std::vector<Part> {
  std::map<Triple, std::uint32_t> first_at;
  Groups groups(model.corners.size());
  for (std::uint32_t i = 0; i < model.corners.size(); ++i) {
    groups.join(
        i, first_at.try_emplace(model.corners[i].position_bone_local, i).first->second);
  }
  for (std::size_t i = 0; i < model.triangles.size(); i += 3U) {
    groups.join(model.triangles[i + 1U], model.triangles[i]);
    groups.join(model.triangles[i + 2U], model.triangles[i]);
  }
  std::map<std::uint32_t, std::size_t> number;
  std::vector<Part> parts;
  for (std::size_t i = 0; i < model.triangles.size(); i += 3U) {
    const auto [found, is_new] =
        number.try_emplace(groups.of(model.triangles[i]), parts.size());
    if (is_new) {
      parts.emplace_back();
    }
    Part& part = parts[found->second];
    const auto triangle = model.triangles.begin() + static_cast<std::ptrdiff_t>(i);
    part.triangles.insert(part.triangles.end(), triangle, triangle + 3);
    part.seen += seen[i / 3U].all();
  }
  return parts;
}

auto simplify(const std::vector<RiggedVertex>& corners,
              const Triangles& triangles,
              float error) -> Triangles {
  Triple low = corners[triangles.front()].position_bone_local;
  Triple high = low;
  for (const std::uint32_t corner : triangles) {
    for (std::size_t axis = 0; axis < 3U; ++axis) {
      const float at = corners[corner].position_bone_local[axis];
      low[axis] = std::min(low[axis], at);
      high[axis] = std::max(high[axis], at);
    }
  }
  const Triple size = minus(high, low);
  const float extent = std::max({size[0], size[1], size[2], 1.0e-6F});
  // The library measures everything in sizes of what it is given.
  const float light = k_other_light * error / extent;
  const float pattern = k_pattern_off * error / extent;
  const std::array<float, 5> weights{light, light, light, pattern, pattern};
  static_assert(offsetof(RiggedVertex, tex_coord) ==
                offsetof(RiggedVertex, normal_bone_local) + (3U * sizeof(float)));
  Triangles left(triangles.size());
  left.resize(meshopt_simplifyWithAttributes(
      left.data(),
      triangles.data(),
      triangles.size(),
      corners.front().position_bone_local.data(),
      corners.size(),
      sizeof(RiggedVertex),
      corners.front().normal_bone_local.data(),
      sizeof(RiggedVertex),
      weights.data(),
      weights.size(),
      nullptr,
      0U,
      error,
      meshopt_SimplifyErrorAbsolute | meshopt_SimplifySparse | meshopt_SimplifyPrune,
      nullptr));
  return left;
}

// The parts, each as simple as it may be with `error`. One that would lose too much of
// what can be seen of it, like the shaft of a spear, is tried again more carefully.
auto simplified(const Model& model,
                const std::vector<Part>& parts,
                const Linings& linings,
                Onlooker& onlooker,
                float error) -> Model {
  const float dot_size = error * k_pixel / k_dots_per_pixel;
  const float least = k_least_part * std::pow(error * k_pixel, 2.0F);
  std::vector<Triangles> now(parts.size());
  std::vector<std::size_t> to_do;
  for (std::size_t i = 0; i < parts.size(); ++i) {
    if (parts[i].seen >= least) {
      to_do.push_back(i);
    }
  }
  Model result{.corners = model.corners, .triangles = {}};
  std::vector<Seen> seen;
  for (const float share : {1.0F, 0.5F, 0.25F, 0.0F}) {
    for (const std::size_t i : to_do) {
      now[i] = share > 0.0F ? simplify(model.corners, parts[i].triangles, error * share)
                            : parts[i].triangles;
    }
    result.triangles.clear();
    for (const Triangles& triangles : now) {
      result.triangles.insert(
          result.triangles.end(), triangles.begin(), triangles.end());
    }
    seen = onlooker.look(result.triangles, dot_size);
    std::vector<std::size_t> again;
    std::size_t next = 0;
    for (std::size_t i = 0; i < parts.size(); ++i) {
      float left = 0.0F;
      for (std::size_t end = next + (now[i].size() / 3U); next < end; ++next) {
        left += seen[next].all();
      }
      if (left < k_least_cover * parts[i].seen &&
          std::find(to_do.begin(), to_do.end(), i) != to_do.end()) {
        again.push_back(i);
      }
    }
    to_do = std::move(again);
    if (to_do.empty()) {
      break;
    }
  }
  add_linings(result.triangles, linings);
  keep_seen(result, onlooker.look(result.triangles, dot_size));
  return result;
}

// Puts triangles whose backs nobody sees first and returns how many indices they take.
auto closed_first(Model& model, const std::vector<Seen>& seen) -> std::uint32_t {
  Triangles closed;
  Triangles open;
  for (std::size_t i = 0; i < seen.size(); ++i) {
    Triangles& to = seen[i].back <= k_shows_back * seen[i].all() ? closed : open;
    const auto triangle = model.triangles.begin() + static_cast<std::ptrdiff_t>(i * 3U);
    to.insert(to.end(), triangle, triangle + 3);
  }
  const auto count = static_cast<std::uint32_t>(closed.size());
  model.triangles = std::move(closed);
  model.triangles.insert(model.triangles.end(), open.begin(), open.end());
  return count;
}

auto size_of(const FigurePart& part) -> float {
  constexpr float k_far = std::numeric_limits<float>::max();
  Triple low{k_far, k_far, k_far};
  Triple high{-k_far, -k_far, -k_far};
  for (const std::uint32_t index : part.indices) {
    for (std::size_t axis = 0; axis < 3U; ++axis) {
      const float at = part.vertices[index].position_bone_local[axis];
      low[axis] = std::min(low[axis], at);
      high[axis] = std::max(high[axis], at);
    }
  }
  const Triple size = minus(high, low);
  return part.indices.empty() ? 0.0F : std::max({size[0], size[1], size[2]});
}

} // namespace

auto make_far_figure(std::span<const FigurePart> parts,
                     std::span<const QMatrix4x4> poses,
                     std::size_t bone_count) -> FarFigure {
  FarFigure figure;
  const float size = parts.empty() ? 0.0F : size_of(parts.front());
  if (!(size > 0.0F)) {
    return figure;
  }
  const float finest = size * k_finest_error;
  const float dot_size = finest * k_pixel / k_dots_per_pixel;
  Onlooker onlooker(poses, bone_count);
  Model whole = put_together(parts);
  onlooker.watch(whole.corners);
  whole = without_hard_edges(whole, onlooker.look(whole.triangles, dot_size));
  onlooker.watch(whole.corners);
  std::vector<Seen> seen = onlooker.look(whole.triangles, dot_size);
  const Linings linings = fold_sheets(whole, seen, finest);
  onlooker.watch(whole.corners);
  const std::vector<Part> pieces = parts_of(whole, seen);

  std::vector<std::uint32_t> now(whole.corners.size(), k_none);
  double kept = std::numeric_limits<double>::max();
  for (float error = finest;
       error <= size * k_coarsest_error && figure.levels.count() < DetailLevels::k_most;
       error *= k_next_error) {
    Model version = simplified(whole, pieces, linings, onlooker, error);
    if (version.triangles.empty()) {
      break;
    }
    if (static_cast<double>(version.triangles.size()) > kept * (1.0 - k_least_saving)) {
      continue;
    }
    kept = static_cast<double>(version.triangles.size());
    const std::uint32_t closed = closed_first(
        version, onlooker.look(version.triangles, error * k_pixel / k_dots_per_pixel));
    const std::size_t first = figure.indices.size();
    figure.levels.add_coarser(
        {.first_index = static_cast<std::uint32_t>(first),
         .index_count = static_cast<std::uint32_t>(version.triangles.size()),
         .closed_count = closed,
         .error = error});
    figure.indices.resize(first + version.triangles.size());
    // The two stretches are drawn apart, so each is put in a good order by itself.
    for (const auto& [from, count] : {std::pair<std::size_t, std::size_t>{0U, closed},
                                      std::pair<std::size_t, std::size_t>{
                                          closed, version.triangles.size() - closed}}) {
      if (count != 0U) {
        meshopt_optimizeVertexCache(figure.indices.data() + first + from,
                                    version.triangles.data() + from,
                                    count,
                                    whole.corners.size());
      }
    }
  }
  for (std::uint32_t& index : figure.indices) {
    if (now[index] == k_none) {
      now[index] = static_cast<std::uint32_t>(figure.vertices.size());
      figure.vertices.push_back(whole.corners[index]);
    }
    index = now[index];
  }
  return figure;
}

} // namespace Render::GL
