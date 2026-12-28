#include "render/entity/wildlife/sheep_slapstick.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

#include "render/frame/submitter.h"
#include "render/geom/mesh.h"
#include "render/geom/shared_geometry_cache.h"

namespace Render::GL::Wildlife {

namespace {

constexpr float k_two_pi = 6.28318530718F;

auto smooth(float t) -> float {
  float const x = std::clamp(t, 0.0F, 1.0F);
  return x * x * (3.0F - (2.0F * x));
}

const QVector3D k_star_colour{1.0F, 0.84F, 0.20F};

const QVector3D k_fallen_star_centre{0.0F, 0.34F, 0.42F};
const QVector3D k_wool_burst_origin{0.0F, 0.50F, 0.0F};

// The reach of a tuft in one direction: a ball of wool is all curls, each a small
// dome of its own with a crease around it.
auto tuft_reach(const QVector3D& direction) -> float {
  constexpr int k_curls = 17;
  constexpr float k_golden_turn = 2.39996323F;
  float curl = 0.0F;
  for (int i = 0; i < k_curls; ++i) {
    float const y = 1.0F - (2.0F * (static_cast<float>(i) + 0.5F) / k_curls);
    float const around = std::sqrt(1.0F - (y * y));
    float const turn = k_golden_turn * static_cast<float>(i);
    float const near = QVector3D::dotProduct(
        direction, {std::cos(turn) * around, y, std::sin(turn) * around});
    curl = std::max(curl, std::sqrt(std::max(0.0F, 1.0F - ((1.0F - near) / 0.17F))));
  }
  return 0.72F + (0.28F * curl);
}

auto wool_tuft_mesh() -> Mesh* {
  return SharedGeometryCache::instance().get_or_build(
      geometry_key("sheep.wool_tuft"), [] {
        constexpr int k_rings = 12;
        constexpr int k_sides = 18;
        auto const at = [](float ring, float side) {
          float const down = k_two_pi * 0.5F * ring / k_rings;
          float const turn = k_two_pi * side / k_sides;
          QVector3D const direction(std::sin(down) * std::cos(turn),
                                    std::cos(down),
                                    std::sin(down) * std::sin(turn));
          return direction * tuft_reach(direction);
        };
        std::vector<Vertex> vertices;
        std::vector<unsigned int> indices;
        for (int ring = 0; ring <= k_rings; ++ring) {
          for (int side = 0; side <= k_sides; ++side) {
            // The poles have no side to lean on; a little off them is close enough.
            auto const y = std::clamp(static_cast<float>(ring), 0.05F, k_rings - 0.05F);
            auto const x = static_cast<float>(side);
            QVector3D const point = at(y, x);
            QVector3D const normal =
                QVector3D::crossProduct(at(y, x + 0.4F) - at(y, x - 0.4F),
                                        at(y + 0.04F, x) - at(y - 0.04F, x))
                    .normalized();
            vertices.push_back({{point.x(), point.y(), point.z()},
                                {normal.x(), normal.y(), normal.z()},
                                {x / k_sides, y / k_rings}});
            if (ring < k_rings && side < k_sides) {
              auto const a = static_cast<unsigned int>((ring * (k_sides + 1)) + side);
              unsigned int const below = a + k_sides + 1;
              indices.insert(indices.end(), {a, a + 1, below + 1, below + 1, below, a});
            }
          }
        }
        return std::make_unique<Mesh>(vertices, indices);
      });
}

// Five points, raised to a peak in the middle on both faces.
auto star_mesh() -> Mesh* {
  return SharedGeometryCache::instance().get_or_build(geometry_key("sheep.star"), [] {
    constexpr int k_corners = 10;
    auto const rim = [](int corner) {
      float const reach = corner % 2 == 0 ? 1.0F : 0.46F;
      float const turn = k_two_pi * static_cast<float>(corner) / k_corners;
      return QVector3D(std::sin(turn) * reach, std::cos(turn) * reach, 0.0F);
    };
    std::vector<Vertex> vertices;
    std::vector<unsigned int> indices;
    for (float const face : {1.0F, -1.0F}) {
      QVector3D const peak(0.0F, 0.0F, 0.34F * face);
      for (int corner = 0; corner < k_corners; ++corner) {
        QVector3D const from = rim(face > 0.0F ? corner + 1 : corner);
        QVector3D const to = rim(face > 0.0F ? corner : corner + 1);
        QVector3D const normal =
            QVector3D::crossProduct(from - peak, to - peak).normalized();
        for (QVector3D const& point : {peak, from, to}) {
          indices.push_back(static_cast<unsigned int>(vertices.size()));
          vertices.push_back({{point.x(), point.y(), point.z()},
                              {normal.x(), normal.y(), normal.z()},
                              {0.0F, 0.0F}});
        }
      }
    }
    return std::make_unique<Mesh>(vertices, indices);
  });
}

} // namespace

auto plan_sheep_slapstick(const DrawState& state) -> SheepSlapstick {
  SheepSlapstick gag;
  if (state.sink_progress > 0.0F) {
    return gag;
  }

  if (state.death_elapsed >= 0.0F) {
    gag.poof_time =
        state.death_elapsed < k_sheep_wool_poof_seconds ? state.death_elapsed : -1.0F;
    gag.stars = 1.0F - smooth((state.death_elapsed - k_sheep_star_linger_seconds) /
                              k_sheep_star_fade_seconds);
    float const fallen = state.dead ? 1.0F : smooth(state.death_progress / 0.6F);
    gag.star_centre =
        gag.star_centre + ((k_fallen_star_centre - gag.star_centre) * fallen);
    gag.star_radius = 0.17F + (0.05F * fallen);
    return gag;
  }

  if (state.dazed > 0.0F) {
    float const daze = smooth(state.dazed / 0.25F);
    gag.stars = daze;
    gag.sway_roll = std::sin(state.time * 6.8F) * 9.0F * daze;
    gag.sway_pitch = std::sin((state.time * 4.1F) + 1.1F) * 4.0F * daze;
    gag.sway_yaw = std::sin(state.time * 2.7F) * 8.0F * daze;
  }
  return gag;
}

auto sheep_sway_matrix(const SheepSlapstick& gag) -> QMatrix4x4 {
  QMatrix4x4 sway;
  sway.rotate(gag.sway_yaw, 0.0F, 1.0F, 0.0F);
  sway.rotate(gag.sway_roll, 0.0F, 0.0F, 1.0F);
  sway.rotate(gag.sway_pitch, 1.0F, 0.0F, 0.0F);
  return sway;
}

auto sheep_wool_tuft(std::uint32_t seed, int index, float poof_time) -> WoolTuft {
  WoolTuft tuft;
  if (poof_time < 0.0F || poof_time >= k_sheep_wool_poof_seconds) {
    return tuft;
  }
  auto const salt = static_cast<std::uint32_t>(index) * 7U;
  float const angle =
      k_two_pi *
      ((static_cast<float>(index) / static_cast<float>(k_sheep_wool_tuft_count)) +
       (hash_unit_float(seed, 101U + salt) * 0.08F));
  float const climb = 0.45F + (hash_unit_float(seed, 103U + salt) * 0.75F);
  float const speed = 1.4F + (hash_unit_float(seed, 107U + salt) * 1.0F);
  QVector3D const direction =
      QVector3D(std::cos(angle), climb, std::sin(angle)).normalized();

  constexpr float k_drag = 4.0F;
  float const travel = speed * (1.0F - std::exp(-k_drag * poof_time)) / k_drag;
  float const sink = 0.13F * poof_time * poof_time;
  float const rock = std::sin((poof_time * 5.0F) + static_cast<float>(index)) * 0.035F *
                     smooth(poof_time / 0.3F);
  tuft.position =
      k_wool_burst_origin + (direction * travel) + QVector3D(rock, -sink, rock * 0.6F);
  tuft.position.setY(std::max(tuft.position.y(), 0.03F));

  float const base = 0.034F + (hash_unit_float(seed, 109U + salt) * 0.030F);
  float const grow = smooth(poof_time / 0.12F);
  float const shrink = 1.0F - smooth((poof_time - (k_sheep_wool_poof_seconds - 1.0F)));
  tuft.radius = base * grow * shrink * (1.0F + (0.35F * smooth(poof_time / 0.6F)));
  return tuft;
}

void submit_sheep_slapstick(const QMatrix4x4& model,
                            const SheepSlapstick& gag,
                            float time,
                            std::uint32_t seed,
                            const QVector3D& wool,
                            ISubmitter& out) {
  if (gag.stars > 0.01F) {
    constexpr float k_star_radius = 0.048F;
    float const turn = time * 2.6F;
    for (int i = 0; i < k_sheep_star_count; ++i) {
      float const angle = turn + (k_two_pi * static_cast<float>(i) /
                                  static_cast<float>(k_sheep_star_count));
      QMatrix4x4 star = model;
      star.translate(gag.star_centre +
                     QVector3D(std::cos(angle) * gag.star_radius,
                               std::sin((angle * 2.0F) + time) * 0.025F,
                               std::sin(angle) * gag.star_radius));
      star.rotate(angle * 70.0F, 0.0F, 1.0F, 0.0F);
      star.scale(k_star_radius * gag.stars);
      out.mesh(star_mesh(), star, k_star_colour);
    }
  }

  if (gag.poof_time >= 0.0F) {
    for (int i = 0; i < k_sheep_wool_tuft_count; ++i) {
      WoolTuft const tuft = sheep_wool_tuft(seed, i, gag.poof_time);
      if (tuft.radius <= 0.002F) {
        continue;
      }
      QMatrix4x4 puff = model;
      puff.translate(tuft.position);
      puff.rotate(hash_unit_float(seed, 113U + (static_cast<std::uint32_t>(i) * 7U)) *
                      360.0F,
                  0.0F,
                  1.0F,
                  0.0F);
      puff.scale(tuft.radius, tuft.radius * 0.82F, tuft.radius);
      out.mesh(wool_tuft_mesh(), puff, wool);
    }
  }
}

} // namespace Render::GL::Wildlife
