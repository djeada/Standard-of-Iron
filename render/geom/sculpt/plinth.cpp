#include "render/geom/sculpt/plinth.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

#include "render/geom/sculpt/field.h"
#include "render/geom/sculpt/fittings.h"

namespace Render::GL::Sculpt {

namespace {

constexpr float k_buried = -0.06F;
// Steps and foot moulding below the shaft, crown moulding and the figure's own
// slab above it.
constexpr float k_step = 0.154F;
constexpr float k_foot = 0.235F;
constexpr float k_crown = 0.185F;
constexpr float k_edge = 0.011F;

// One bend of the outline: how far it stands out from the shaft, its height,
// and whether the stone breaks there with a hard edge or flows on.
struct Bend {
  float out;
  float y;
  bool hard{true};
};

auto outline(const Plinth& plinth) -> std::vector<Bend> {
  float const top = k_foot + plinth.shaft;
  return {
      {0.185F, k_buried},
      {0.185F, 0.078F},
      {0.178F, 0.085F},
      {0.118F, 0.085F},
      {0.118F, k_step - 0.006F},
      {0.112F, k_step},
      // Foot moulding: a round roll, then a hollow running into the shaft.
      {0.078F, k_step},
      {0.086F, 0.166F, false},
      {0.086F, 0.180F, false},
      {0.074F, 0.193F},
      {0.050F, 0.197F, false},
      {0.018F, 0.212F, false},
      {0.000F, k_foot},
      {0.000F, k_foot + 0.050F},
      {-0.006F, top - 0.060F},
      {-0.006F, top},
      // Crown: hollow out to the drip edge, a flat band, and a sloped cap that
      // sheds the rain.
      {0.010F, top + 0.004F, false},
      {0.030F, top + 0.026F, false},
      {0.066F, top + 0.046F},
      {0.074F, top + 0.050F},
      {0.074F, top + 0.090F},
      {0.066F, top + 0.098F},
      {0.026F, top + 0.118F},
      // The slab the figure was carved with.
      {-0.006F, top + 0.118F},
      {-0.010F, top + k_crown - 0.008F},
      {-0.020F, top + k_crown},
  };
}

} // namespace

auto plinth_height(const Plinth& plinth) -> float {
  return plinth.ruined ? k_step : k_foot + plinth.shaft + k_crown;
}

auto plinth_field(const Plinth& plinth, const QVector3D& p) -> float {
  auto const slab = [&](float out, float y0, float y1) {
    return block(p,
                 {0.0F, (y0 + y1) * 0.5F, 0.0F},
                 {plinth.half_x + out, (y1 - y0) * 0.5F, plinth.half_z + out},
                 0.004F);
  };
  float const steps =
      std::min(slab(0.185F, k_buried, 0.085F), slab(0.118F, 0.0F, k_step));
  if (plinth.ruined) {
    float const rough = 0.030F * rubble(p);
    // The corner the fall took with it, a bite out of the steps, and a crack.
    float const corner =
        0.690F - (0.80F * p.x()) + (0.62F * p.z()) - (0.40F * p.y()) + rough;
    float const bite = ball(p, {-0.540F, 0.110F, 0.260F}, 0.150F) + rough;
    float const crack = std::abs(p.z() - 0.170F - (0.20F * p.x()) -
                                 (0.018F * std::sin(p.x() * 21.0F))) -
                        0.0085F;
    return cut_away(steps, std::min({corner, bite, crack}), 0.008F);
  }
  float const top = k_foot + plinth.shaft;
  return std::min({steps,
                   slab(0.070F, 0.0F, 0.195F),
                   slab(-0.002F, 0.0F, top + 0.010F),
                   slab(0.070F, top + 0.040F, top + 0.095F),
                   slab(0.030F, top + 0.020F, top + 0.115F),
                   slab(-0.020F, top, top + k_crown)});
}

void append_plinth(Mesh& mesh, const Plinth& plinth, const Field& everything) {
  if (plinth.ruined) {
    float const reach_x = plinth.half_x + 0.21F;
    float const reach_z = plinth.half_z + 0.21F;
    carve(mesh,
          {.solid = [&plinth](const QVector3D& p) { return plinth_field(plinth, p); },
           .low = {-reach_x, k_buried - 0.02F, -reach_z},
           .high = {reach_x, plinth_height(plinth) + 0.03F, reach_z},
           .grain = 0.0115F,
           .triangles = 520},
          everything);
    return;
  }
  std::size_t const first = mesh.vertices.size();
  std::vector<Bend> const bends = outline(plinth);

  // The outline's own normals, as (outward, up).
  std::vector<std::array<float, 2>> facing_of(bends.size() - 1);
  for (std::size_t i = 0; i + 1 < bends.size(); ++i) {
    float const run = bends[i + 1].out - bends[i].out;
    float const rise = bends[i + 1].y - bends[i].y;
    float const length = std::max(std::sqrt((run * run) + (rise * rise)), 1.0e-6F);
    facing_of[i] = {rise / length, -run / length};
  }
  auto const normal_at = [&](std::size_t segment, bool end) {
    std::size_t const bend = end ? segment + 1 : segment;
    std::array<float, 2> normal = facing_of[segment];
    if (!bends[bend].hard && bend > 0 && bend + 1 < bends.size()) {
      std::size_t const other = end ? segment + 1 : segment - 1;
      normal[0] += facing_of[other][0];
      normal[1] += facing_of[other][1];
    }
    return normal;
  };

  // Walk round the four sides; `out` points away from the side, `run` along it.
  constexpr std::array<std::array<float, 2>, 4> k_sides{
      {{1.0F, 0.0F}, {0.0F, 1.0F}, {-1.0F, 0.0F}, {0.0F, -1.0F}}};
  auto const place = [&](std::size_t side, const Bend& bend, float end) {
    auto const [ox, oz] = k_sides[side];
    float const depth =
        (std::abs(ox) > 0.5F ? plinth.half_x : plinth.half_z) + bend.out;
    float const width =
        (std::abs(ox) > 0.5F ? plinth.half_z : plinth.half_x) + bend.out;
    float const along_side = end * (width - k_edge);
    return QVector3D(
        (ox * depth) - (oz * along_side), bend.y, (oz * depth) + (ox * along_side));
  };
  auto const point = [&](std::size_t side, const std::array<float, 2>& normal) {
    auto const [ox, oz] = k_sides[side];
    return unit({ox * normal[0], normal[1], oz * normal[0]});
  };
  auto const quad = [&mesh](const std::array<QVector3D, 4>& corner,
                            const std::array<QVector3D, 4>& normal) {
    auto const base = static_cast<std::uint16_t>(mesh.vertices.size());
    for (std::size_t i = 0; i < 4; ++i) {
      mesh.vertices.emplace_back(corner[i], normal[i]);
    }
    for (int const i : {0, 1, 2, 0, 2, 3}) {
      mesh.indices.push_back(static_cast<std::uint16_t>(base + i));
    }
  };

  for (std::size_t segment = 0; segment + 1 < bends.size(); ++segment) {
    Bend const& low = bends[segment];
    Bend const& high = bends[segment + 1];
    auto const n0 = normal_at(segment, false);
    auto const n1 = normal_at(segment, true);
    for (std::size_t side = 0; side < 4; ++side) {
      std::size_t const next = (side + 1) % 4;
      quad({place(side, low, 1.0F),
            place(side, low, -1.0F),
            place(side, high, -1.0F),
            place(side, high, 1.0F)},
           {point(side, n0), point(side, n0), point(side, n1), point(side, n1)});
      // The corner is rubbed round, which is what makes it catch the light.
      quad({place(next, low, -1.0F),
            place(side, low, 1.0F),
            place(side, high, 1.0F),
            place(next, high, -1.0F)},
           {point(next, n0), point(side, n0), point(side, n1), point(next, n1)});
    }
  }

  Bend const& lid = bends.back();
  float const x = plinth.half_x + lid.out;
  float const z = plinth.half_z + lid.out;
  QVector3D const up(0.0F, 1.0F, 0.0F);
  quad({QVector3D(-x, lid.y, z),
        QVector3D(x, lid.y, z),
        QVector3D(x, lid.y, -z),
        QVector3D(-x, lid.y, -z)},
       {up, up, up, up});
  weather(mesh, first, Material::Stone, everything);
}

void append_votive_lamps(Mesh& mesh, const Plinth& plinth, const Field& everything) {
  constexpr std::array<Turn, 7> k_bowl{{{0.000F, 0.000F, true},
                                        {0.000F, 0.026F, true},
                                        {0.014F, 0.017F, false},
                                        {0.030F, 0.030F, false},
                                        {0.052F, 0.045F, true},
                                        {0.052F, 0.036F, true},
                                        {0.040F, 0.000F, true}}};
  constexpr std::array<Turn, 5> k_flame{{{0.036F, 0.000F, false},
                                         {0.052F, 0.017F, false},
                                         {0.078F, 0.021F, false},
                                         {0.112F, 0.011F, false},
                                         {0.150F, 0.000F, false}}};
  for (float const side : {-1.0F, 1.0F}) {
    Pose const spot{
        .origin = {plinth.half_x + 0.144F, 0.085F, side * (plinth.half_z + 0.144F)}};
    std::size_t first = mesh.vertices.size();
    append_turned(mesh, spot, k_bowl, 8);
    weather(mesh, first, Material::Bronze, everything);
    first = mesh.vertices.size();
    append_turned(mesh, spot, k_flame, 6);
    weather(mesh, first, Material::Flame, everything);
  }
}

} // namespace Render::GL::Sculpt
