#include "render/geom/props/foliage_builder.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <limits>
#include <numbers>
#include <utility>

#include "render/geom/detail_build.h"

namespace Render::GL::BackendPipelines {
namespace {

constexpr float k_tau = 2.0F * std::numbers::pi_v<float>;

// Between the twigs a bough has gaps. As one leaf it is narrower, to cover as much.
constexpr float k_bough_width = 0.62F;
// Of a crown's tufts one in so many is left, and grows until they cover as much.
constexpr unsigned k_tufts_in_one = 3;
// The outline stays, and what closes are gaps between twigs about this wide.
constexpr float k_whole_bough_error = 0.025F;

auto mix(const QVector3D& from, const QVector3D& to, float share) -> QVector3D {
  return from + (to - from) * share;
}

auto across(const QVector3D& axis) -> QVector3D {
  const QVector3D aside = std::abs(axis.y()) > 0.9F ? QVector3D(1.0F, 0.0F, 0.0F)
                                                    : QVector3D(0.0F, 1.0F, 0.0F);
  return QVector3D::crossProduct(axis, aside).normalized();
}

} // namespace

auto chance(unsigned seed) -> float {
  seed ^= seed >> 16U;
  seed *= 0x7FEB352DU;
  seed ^= seed >> 15U;
  seed *= 0x846CA68BU;
  seed ^= seed >> 16U;
  return static_cast<float>(seed & 0xFFFFU) / 65535.0F;
}

auto chance(unsigned seed, float low, float high) -> float {
  return low + (high - low) * chance(seed);
}

auto Crown::outward(const QVector3D& at) const -> QVector3D {
  const QVector3D from = (at - middle) / radii / radii;
  return from.isNull() ? QVector3D(0.0F, 1.0F, 0.0F) : from.normalized();
}

auto FoliageBuilder::place(float across) const -> float {
  // Kept off the whole numbers, which rounding on the way to a pixel could cross.
  return static_cast<float>(m_sprays) + std::lerp(0.02F, 0.98F, across);
}

auto FoliageBuilder::corner(const FoliageVertex& vertex) -> unsigned {
  m_mesh.vertices.push_back(vertex);
  return static_cast<unsigned>(m_mesh.vertices.size() - 1U);
}

void FoliageBuilder::triangle(unsigned a, unsigned b, unsigned c) {
  const auto& all = m_mesh.vertices;
  const QVector3D face = QVector3D::crossProduct(all[b].position - all[a].position,
                                                 all[c].position - all[a].position);
  const QVector3D normals = all[a].normal + all[b].normal + all[c].normal;
  if (QVector3D::dotProduct(face, normals) < 0.0F) {
    std::swap(b, c);
  }
  for (const unsigned at : {a, b, c}) {
    m_mesh.indices.push_back(static_cast<std::uint16_t>(at));
  }
}

void FoliageBuilder::limb(std::span<const Joint> joints,
                          unsigned sides,
                          float ridge,
                          unsigned seed) {
  if (!grows_every_leaf()) {
    sides = 3U;
  }
  QVector3D side;
  float climbed = 0.0F;
  unsigned below = 0;
  for (std::size_t i = 0; i < joints.size(); ++i) {
    const Joint& joint = joints[i];
    const Joint& before = joints[i > 0U ? i - 1U : 0U];
    const Joint& after = joints[std::min(i + 1U, joints.size() - 1U)];
    const QVector3D way = after.at - before.at;
    const QVector3D axis = way.normalized();
    // Carried on from ring to ring, or the bark would twist at every bend.
    side = i == 0U ? across(axis)
                   : (side - axis * QVector3D::dotProduct(side, axis)).normalized();
    const QVector3D ahead = QVector3D::crossProduct(axis, side);
    const float slope = (before.radius - after.radius) / way.length();
    climbed += (joint.at - before.at).length();
    const auto ring = static_cast<unsigned>(m_mesh.vertices.size());
    for (unsigned s = 0; s < sides; ++s) {
      const float turn = static_cast<float>(s) / static_cast<float>(sides);
      const QVector3D out =
          side * std::cos(turn * k_tau) + ahead * std::sin(turn * k_tau);
      const float bulge = 1.0F + ridge * (chance(seed + s * 37U) - 0.5F) * 2.0F;
      corner({joint.at + out * (joint.radius * bulge),
              (out + axis * slope).normalized(),
              turn,
              climbed,
              k_wood});
    }
    for (unsigned s = 0; i > 0U && s < sides; ++s) {
      const unsigned next = (s + 1U) % sides;
      triangle(below + s, below + next, ring + next);
      triangle(below + s, ring + next, ring + s);
    }
    below = ring;
  }
}

void FoliageBuilder::spray(const Spray& shape, const Crown& crown, unsigned seed) {
  const QVector3D way = shape.tip - shape.base;
  const QVector3D side = QVector3D::crossProduct(way, shape.up).normalized();
  const QVector3D up = QVector3D::crossProduct(side, way).normalized();
  const float step = 1.0F / static_cast<float>(shape.twigs);
  const auto rib = [&](float t) {
    return mix(shape.base, shape.tip, t) + up * (4.0F * shape.arch * t * (1.0F - t));
  };
  const auto grow = [&](const QVector3D& at,
                        float across,
                        float along,
                        const QVector3D& lean) {
    return corner({at,
                   (crown.outward(at) + up * 0.55F + lean * (0.3F + 0.7F * shape.fold))
                       .normalized(),
                   place(across),
                   along,
                   shape.kind + std::lerp(shape.open_base, shape.open_tip, along)});
  };
  if (!grows_every_leaf()) {
    const unsigned base = grow(shape.base, 0.0F, 0.0F, {});
    const unsigned tip = grow(shape.tip, 1.0F, 1.0F, {});
    // A long frond bends over on its way.
    const bool bends = shape.arch > 0.2F * way.length();
    const unsigned bent = bends ? grow(rib(0.5F), 0.5F, 0.5F, {}) : 0U;
    for (const float hand : {-1.0F, 1.0F}) {
      const float reach = shape.width * k_bough_width;
      const unsigned end =
          grow(rib(0.45F) + side * (hand * reach) - up * (shape.fold * reach),
               0.5F,
               0.65F,
               side * hand);
      if (bends) {
        triangle(base, bent, end);
        triangle(bent, tip, end);
      } else {
        triangle(base, tip, end);
      }
    }
    ++m_sprays;
    return;
  }
  // Twigs share their corners on the rib, so every other one runs the other way across.
  const auto on_rib = [&](unsigned joint) {
    const float t = static_cast<float>(joint) * step;
    return grow(rib(t),
                joint % 2U == 0U ? 0.0F : 1.0F,
                joint == shape.twigs ? 1.0F : 0.6F * t,
                {});
  };
  unsigned joint = on_rib(0U);
  for (unsigned twig = 0; twig < shape.twigs; ++twig) {
    const float from = static_cast<float>(twig) * step;
    const unsigned next = on_rib(twig + 1U);
    // Widest a third of the way along.
    const float middle = from + 0.5F * step;
    const float full = middle < 0.34F ? 0.62F + 0.38F * (middle / 0.34F)
                                      : std::pow((1.0F - middle) / 0.66F, 1.25F);
    // Every twig points past the next joint, or the spray would end in flat steps. Only
    // the last one does not: with it the spray runs out in a point.
    const float furthest =
        twig + 1U < shape.twigs ? std::lerp(from + step, 1.0F, 0.45F) : middle;
    for (const float hand : {-1.0F, 1.0F}) {
      const unsigned key = seed + twig * 13U + (hand > 0.0F ? 7U : 0U);
      const float reach = shape.width * full * chance(key, 0.78F, 1.16F);
      const float ahead =
          std::min(from + step * (0.5F + shape.sweep * chance(key + 3U, 0.75F, 1.25F)),
                   furthest);
      const QVector3D end = rib(ahead) + side * (hand * reach) -
                            up * (shape.fold * reach * chance(key + 5U, 0.7F, 1.3F));
      triangle(joint, next, grow(end, 0.5F, 0.5F + 0.5F * ahead, side * hand));
    }
    joint = next;
  }
  ++m_sprays;
}

void FoliageBuilder::tuft(const Tuft& shape, const Crown& crown, unsigned seed) {
  const unsigned leaves = grows_every_leaf() ? shape.leaves : (shape.leaves + 2U) / 3U;
  const float width =
      shape.width * static_cast<float>(shape.leaves) / static_cast<float>(leaves);
  const QVector3D side = across(shape.out);
  const QVector3D ahead = QVector3D::crossProduct(shape.out, side);
  const auto grow = [&](const QVector3D& at,
                        float edge,
                        float along,
                        const QVector3D& lean) {
    return corner({at,
                   (crown.outward(at) + shape.out * 0.45F + lean * 0.55F).normalized(),
                   place(edge),
                   along,
                   shape.kind + std::lerp(shape.open_base, shape.open_tip, along)});
  };
  const unsigned foot = grow(shape.at, 0.5F, 0.0F, {});
  for (unsigned leaf = 0; leaf < leaves; ++leaf) {
    const unsigned key = seed + leaf * 11U;
    const float turn =
        static_cast<float>(leaf) * k_golden_turn + chance(key, -0.4F, 0.4F);
    const float lean = 0.25F * k_tau * shape.spread *
                       std::sqrt((static_cast<float>(leaf) + chance(key + 1U)) /
                                 static_cast<float>(leaves));
    const QVector3D aside = side * std::cos(turn) + ahead * std::sin(turn);
    const QVector3D way = shape.out * std::cos(lean) + aside * std::sin(lean);
    const QVector3D flat =
        QVector3D::crossProduct(way, shape.out * 0.3F + aside).normalized();
    const QVector3D fold = QVector3D::crossProduct(flat, way) * 0.4F;
    const float length = shape.length * chance(key + 2U, 0.74F, 1.22F);
    const unsigned tip = grow(shape.at + way * length, 0.5F, 1.0F, {});
    for (const float hand : {-1.0F, 1.0F}) {
      const QVector3D edge =
          shape.at + way * (length * 0.45F) + (flat * hand + fold) * width;
      triangle(foot, grow(edge, 0.5F + 0.5F * hand, 0.5F, flat * hand), tip);
    }
  }
  ++m_sprays;
}

void FoliageBuilder::blade(const Blade& shape, const Crown& crown, unsigned seed) {
  const QVector3D way = shape.tip - shape.base;
  // Turned about its own length, or a whole bed of them would vanish seen edge-on.
  const float turn = chance(seed, 0.0F, k_tau);
  const QVector3D aside = across(way.normalized());
  const QVector3D side =
      aside * std::cos(turn) +
      QVector3D::crossProduct(way.normalized(), aside) * std::sin(turn);
  const auto grow = [&](float t, float edge) {
    const float girth = shape.width * (t < 0.5F ? 0.55F + 0.9F * t : 2.0F - 2.0F * t);
    const QVector3D at = mix(shape.base, shape.tip, t) +
                         QVector3D(0.0F, 4.0F * shape.arch * t * (1.0F - t), 0.0F) +
                         side * (girth * (edge - 0.5F));
    return corner({at,
                   crown.outward(at),
                   place(edge),
                   t,
                   shape.kind + std::lerp(shape.open_base, shape.open_tip, t)});
  };
  const unsigned left = grow(0.0F, 0.0F);
  const unsigned right = grow(0.0F, 1.0F);
  if (!grows_every_leaf()) {
    triangle(left, right, grow(1.0F, 0.5F));
    ++m_sprays;
    return;
  }
  const unsigned bent_left = grow(0.5F, 0.0F);
  const unsigned bent_right = grow(0.5F, 1.0F);
  triangle(left, right, bent_right);
  triangle(left, bent_right, bent_left);
  triangle(bent_left, bent_right, grow(1.0F, 0.5F));
  ++m_sprays;
}

void FoliageBuilder::heart(const Crown& shape, float open, unsigned seed) {
  heart(shape, [open](const QVector3D&) { return open; }, seed);
}

void FoliageBuilder::heart(const Crown& shape,
                           const std::function<float(const QVector3D&)>& open,
                           unsigned seed) {
  const unsigned sides = grows_every_leaf() ? 7U : 5U;
  const unsigned rings = grows_every_leaf() ? 3U : 2U;
  const auto dark = [&](const QVector3D& way, float bulge) {
    const QVector3D at = shape.middle + way * shape.radii * bulge;
    // The sky is above it. What stands out catches more of the light than the hollows.
    const float seen =
        open(at) * (0.62F + 0.38F * way.y()) * (0.3F + 0.7F * bulge * bulge);
    return corner({at, shape.outward(at), place(0.5F), 0.0F, seen});
  };
  const unsigned bottom = dark({0.0F, -1.0F, 0.0F}, 1.0F);
  unsigned below = 0;
  for (unsigned ring = 0; ring < rings; ++ring) {
    const float latitude =
        (static_cast<float>(ring + 1U) / (rings + 1U) - 0.5F) * 0.5F * k_tau;
    const auto first = static_cast<unsigned>(m_mesh.vertices.size());
    for (unsigned s = 0; s < sides; ++s) {
      const float turn = (static_cast<float>(s) + 0.5F * ring) / sides * k_tau;
      dark({std::cos(latitude) * std::cos(turn),
            std::sin(latitude),
            std::cos(latitude) * std::sin(turn)},
           chance(seed + ring * 31U + s * 7U, 0.72F, 1.14F));
    }
    for (unsigned s = 0; s < sides; ++s) {
      const unsigned next = (s + 1U) % sides;
      if (ring == 0U) {
        triangle(bottom, first + s, first + next);
      } else {
        triangle(below + s, below + next, first + s);
        triangle(below + next, first + next, first + s);
      }
    }
    below = first;
  }
  const unsigned top = dark({0.0F, 1.0F, 0.0F}, 1.0F);
  for (unsigned s = 0; s < sides; ++s) {
    triangle(below + s, below + (s + 1U) % sides, top);
  }
  ++m_sprays;
}

void FoliageBuilder::clouds(std::span<const Cloud> all,
                            const Leaves& leaves,
                            const Crown& crown,
                            unsigned seed) {
  for (const Cloud& cloud : all) {
    seed += 1009U;
    // Lit as a part of the whole crown as well as by itself.
    const Crown round{.middle = mix(crown.middle, cloud.middle, 0.7F),
                      .radii = cloud.radii};
    // 0 within the nearest other cloud, 1 where none of them takes any of the sky.
    const auto sky = [&](const QVector3D& at) {
      float left = 1.0F;
      for (const Cloud& other : all) {
        if (&other != &cloud) {
          const float away = ((at - other.middle) / other.radii).length();
          left *= std::clamp((away - 0.80F) / 0.75F, 0.0F, 1.0F);
        }
      }
      return left;
    };
    heart(
        {.middle = cloud.middle, .radii = cloud.radii * 0.81F},
        [&](const QVector3D& at) { return leaves.heart * (0.22F + 0.78F * sky(at)); },
        seed);
    const unsigned in_one = grows_every_leaf() ? 1U : k_tufts_in_one;
    const float grown = std::sqrt(static_cast<float>(in_one));
    const unsigned tufts = std::max(cloud.tufts / in_one, 1U);
    for (unsigned tuft = 0; tuft < tufts; ++tuft) {
      const unsigned key = seed + 2U + tuft * 29U;
      const float up = std::lerp(
          -0.80F, 0.98F, (static_cast<float>(tuft) + 0.5F) / static_cast<float>(tufts));
      const float turn =
          static_cast<float>(tuft) * k_golden_turn + chance(key, -0.3F, 0.3F);
      const float flat = std::sqrt(1.0F - up * up);
      const QVector3D out(std::cos(turn) * flat, up, std::sin(turn) * flat);
      const QVector3D at =
          cloud.middle + out * cloud.radii * chance(key + 1U, 0.88F, 1.03F);
      const float left = sky(at);
      if (left <= 0.0F) {
        continue;
      }
      const QVector3D aside(-std::sin(turn), 0.0F, std::cos(turn));
      const float heading = chance(key + 4U, 0.0F, k_tau);
      const QVector3D along = aside * std::cos(heading) +
                              QVector3D::crossProduct(out, aside) * std::sin(heading);
      const float open = (0.62F + 0.38F * up) * (0.36F + 0.64F * left);
      this->tuft({.at = at - along * (0.34F * grown * leaves.length),
                  .out = (out * 0.62F + along).normalized(),
                  .length = grown * leaves.length * chance(key + 2U, 0.85F, 1.2F),
                  .width = grown * leaves.width,
                  .spread = 0.62F,
                  .leaves = leaves.in_a_tuft,
                  .open_base = 0.42F * open,
                  .open_tip = open},
                 round,
                 key + 3U);
    }
  }
}

auto FoliageBuilder::finish() -> FoliageMesh {
  // What hangs low stands in the shade of all that is above it.
  const auto is_wood = [](const FoliageVertex& vertex) {
    return vertex.open < 0.0F;
  };
  float lowest = std::numeric_limits<float>::max();
  float highest = std::numeric_limits<float>::lowest();
  for (const FoliageVertex& vertex : m_mesh.vertices) {
    if (!is_wood(vertex)) {
      lowest = std::min(lowest, vertex.position.y());
      highest = std::max(highest, vertex.position.y());
    }
  }
  for (FoliageVertex& vertex : m_mesh.vertices) {
    if (!is_wood(vertex)) {
      const float level = (vertex.position.y() - lowest) / (highest - lowest);
      const float kind = k_dry * std::floor(vertex.open / k_dry);
      vertex.open =
          std::lerp(kind, vertex.open, std::lerp(0.55F, 1.0F, std::sqrt(level)));
    }
  }
  return std::exchange(m_mesh, {});
}

auto foliage_model(const FoliageMesh& every_leaf,
                   const FoliageMesh& whole_boughs) -> FoliageModel {
  constexpr std::size_t k_words = sizeof(FoliageVertex) / sizeof(std::uint32_t);
  std::vector<std::uint32_t> rows(every_leaf.vertices.size() * k_words);
  std::memcpy(rows.data(), every_leaf.vertices.data(), rows.size() * sizeof(rows[0]));
  FoliageModel model;
  model.indices.assign(every_leaf.indices.begin(), every_leaf.indices.end());
  const DetailLevels thinned = add_coarser_versions(
      {.words = k_words,
       .position = offsetof(FoliageVertex, position) / sizeof(std::uint32_t),
       .normal = offsetof(FoliageVertex, normal) / sizeof(std::uint32_t)},
      rows,
      model.indices);
  model.vertices.resize(rows.size() / k_words);
  std::memcpy(model.vertices.data(), rows.data(), rows.size() * sizeof(rows[0]));

  // Whatever is further off than the whole boughs, or no lighter, is of no more use.
  const auto lightest = static_cast<std::uint32_t>(whole_boughs.indices.size());
  for (const DetailLevel& level : thinned.all()) {
    if (level.error < k_whole_bough_error && level.index_count > lightest) {
      model.levels.add_coarser(level);
    }
  }
  model.levels.add_coarser(
      {.first_index = static_cast<std::uint32_t>(model.indices.size()),
       .index_count = lightest,
       .error = k_whole_bough_error});
  const auto first = static_cast<std::uint32_t>(model.vertices.size());
  for (const std::uint16_t corner : whole_boughs.indices) {
    model.indices.push_back(first + corner);
  }
  model.vertices.insert(
      model.vertices.end(), whole_boughs.vertices.begin(), whole_boughs.vertices.end());
  return model;
}

} // namespace Render::GL::BackendPipelines
