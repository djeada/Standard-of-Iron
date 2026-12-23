#include "render/geom/sculpt/ruins.h"

#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>

#include "game/map/world_prop_geometry.h"
#include "render/geom/sculpt/creepers.h"
#include "render/geom/sculpt/field.h"
#include "render/geom/sculpt/masonry.h"

namespace Render::GL::Sculpt {

namespace {

using namespace Game::Map::Props;

constexpr float k_floor = 0.12F;

// Two worn steps, a corner of the lower one gone, and paving on top.
auto steps(const QVector3D& p) -> float {
  float const rough = 0.030F * rubble(p * 0.8F);
  float const lower =
      block(p, {-0.010F, 0.000F, -0.010F}, {0.910F, 0.060F, 0.690F}, 0.010F);
  float upper = block(p, {0.0F, 0.050F, -0.010F}, {0.760F, 0.070F, 0.550F}, 0.010F);
  // Paving slabs, some of them sunk.
  float const slab_x = (p.x() + 0.05F) / 0.300F;
  float const slab_z = (p.z() + 0.02F) / 0.270F;
  float const joint = std::min(std::abs(slab_x - std::round(slab_x)) * 0.300F,
                               std::abs(slab_z - std::round(slab_z)) * 0.270F);
  float const sunk = 0.012F * std::sin((std::floor(slab_x + 0.5F) * 2.7F) +
                                       (std::floor(slab_z + 0.5F) * 4.1F));
  upper = std::max(upper, p.y() - k_floor + std::max(sunk, 0.0F));
  upper += 0.014F * ramp(0.016F, 0.004F, joint) * ramp(0.08F, 0.11F, p.y());
  upper = std::max(upper, -(ball(p, {0.80F, 0.10F, 0.56F}, 0.230F) + rough));
  upper = std::max(upper, -(ball(p, {-0.84F, 0.12F, -0.58F}, 0.170F) + rough));
  float const whole =
      std::max(lower, -(ball(p, {0.96F, 0.05F, 0.74F}, 0.200F) + rough));
  return std::min(whole, upper);
}

// The top of the back wall steps down from left to right; every step is a ledge
// one can stand on.
auto wall(const QVector3D& p) -> float {
  float const wander = 0.022F * rubble(p * 1.1F);
  auto const body = [&](float x0, float x1, float height) {
    return block(p,
                 {(x0 + x1) * 0.5F, height * 0.5F, -0.400F},
                 {(x1 - x0) * 0.5F, height * 0.5F, 0.112F},
                 0.008F);
  };
  float solid = std::min({body(-0.66F, -0.18F + wander, k_ruin_high_wall),
                          body(-0.40F, 0.12F + wander, k_ruin_broken_wall),
                          body(-0.20F, 0.24F + wander, k_ruin_low_wall)});
  solid += 0.006F * rubble(p * 0.9F);
  // A niche with a round head, long since robbed of its god.
  float const arch = std::max(
      limb(p, {-0.330F, 0.500F, -0.250F}, {-0.330F, 0.820F, -0.250F}, 0.125F, 0.125F),
      0.420F - p.y());
  solid = cut_away(solid, arch, 0.008F);
  float const sill =
      block(p, {-0.330F, 0.405F, -0.275F}, {0.165F, 0.022F, 0.030F}, 0.006F);
  return std::min(solid, sill);
}

constexpr float k_beam = 1.500F;

// Architrave, frieze and cornice over the two columns, with the left end of the
// gable still up and the right end of the cornice gone.
auto entablature(const QVector3D& p) -> float {
  float const z = p.z() + 0.020F;
  float const rough = 0.055F * rubble(p * 0.9F);
  auto const course = [&](float x0, float x1, float y0, float y1, float half) {
    return block({p.x(), p.y(), z},
                 {(x0 + x1) * 0.5F, (y0 + y1) * 0.5F, 0.0F},
                 {(x1 - x0) * 0.5F, (y1 - y0) * 0.5F, half},
                 0.006F);
  };
  float solid =
      std::min(course(-0.740F, 0.720F, k_beam, k_beam + 0.070F, 0.128F),
               course(-0.752F, 0.732F, k_beam + 0.066F, k_beam + 0.140F, 0.142F));
  // Frieze blocks stand proud between sunk panels.
  float const beat = (p.x() + 0.745F) / 0.186F;
  float const panel = std::abs(beat - std::round(beat)) * 0.186F;
  float frieze = course(-0.744F, 0.360F, k_beam + 0.136F, k_beam + 0.246F, 0.146F);
  frieze += 0.020F * ramp(0.046F, 0.054F, panel);
  frieze = std::max(frieze, p.x() - 0.300F + rough);
  float cornice =
      std::min(course(-0.800F, 0.200F, k_beam + 0.242F, k_beam + 0.272F, 0.180F),
               course(-0.830F, 0.200F, k_beam + 0.268F, k_beam + 0.312F, 0.208F));
  cornice =
      std::max(cornice, p.x() - 0.110F + rough + (0.5F * (p.y() - k_beam - 0.27F)));
  // The gable would have met its other half over the middle.
  float const slope = (p.y() - (k_beam + 0.300F)) - (0.300F * (p.x() + 0.830F));
  float gable =
      std::max({slope * 0.958F, std::abs(z) - 0.120F, (k_beam + 0.30F) - p.y()});
  float const rake = std::max({std::abs(slope * 0.958F - 0.012F) - 0.030F,
                               std::abs(z) - 0.196F,
                               (k_beam + 0.27F) - p.y()});
  gable = std::min(gable, rake);
  gable = std::max(gable, p.x() + 0.130F + rough + (0.35F * (p.y() - k_beam - 0.4F)));
  return std::min({solid, frieze, cornice, gable});
}

auto columns(const QVector3D& p) -> float {
  float const left = column(p,
                            {.foot = {-0.545F, k_floor - 0.005F, -0.030F},
                             .height = k_beam - k_floor + 0.010F,
                             .radius = 0.132F});
  float const right = column(p,
                             {.foot = {0.525F, k_floor - 0.005F, -0.010F},
                              .height = k_beam - k_floor + 0.010F,
                              .radius = 0.124F});
  return std::min(left, right);
}

auto stumps(const QVector3D& p) -> float {
  float const front = column(p,
                             {.foot = {-0.200F, k_floor - 0.005F, 0.405F},
                              .height = 0.700F,
                              .radius = 0.112F,
                              .broken = true});
  float const corner = column(p,
                              {.foot = {-0.800F, 0.050F, 0.470F},
                               .height = 0.440F,
                               .radius = 0.066F,
                               .broken = true,
                               .lean = {-0.10F, 1.0F, 0.06F}});
  float const other = column(p,
                             {.foot = {0.720F, 0.050F, 0.390F},
                              .height = 0.300F,
                              .radius = 0.066F,
                              .broken = true,
                              .lean = {0.12F, 1.0F, 0.05F}});
  return std::min({front, corner, other});
}

// A square pier whose cap is still level.
auto pier(const QVector3D& p) -> float {
  QVector3D const q = p - QVector3D(0.320F, 0.0F, 0.330F);
  float solid = block(q, {0.0F, 0.56F, 0.0F}, {0.142F, 0.46F, 0.132F}, 0.010F);
  // A sunk panel on each face.
  QVector3D const side(std::abs(q.x()), q.y(), std::abs(q.z()));
  float const front =
      block(side, {0.0F, 0.570F, 0.150F}, {0.090F, 0.270F, 0.034F}, 0.006F);
  float const flank =
      block(side, {0.160F, 0.570F, 0.0F}, {0.034F, 0.270F, 0.080F}, 0.006F);
  solid = std::max(solid, -std::min(front, flank));
  solid =
      std::min(solid, block(q, {0.0F, 0.165F, 0.0F}, {0.182F, 0.052F, 0.172F}, 0.012F));
  solid =
      std::min(solid, block(q, {0.0F, 0.935F, 0.0F}, {0.164F, 0.026F, 0.154F}, 0.010F));
  float cap =
      block(q, {0.0F, k_ruin_cap - 0.058F, 0.0F}, {0.200F, 0.058F, 0.190F}, 0.010F);
  cap = std::max(cap,
                 -(ball(q, {0.215F, k_ruin_cap - 0.03F, 0.200F}, 0.085F) +
                   (0.02F * rubble(p * 1.5F))));
  return std::min(solid, cap);
}

auto rubble_heap(const QVector3D& p) -> float {
  float solid =
      fallen_drum(p, {0.050F, 0.165F, 0.500F}, {-0.020F, 0.150F, 0.215F}, 0.092F);
  solid = std::min(
      solid,
      fallen_drum(p, {0.600F, 0.130F, -0.330F}, {0.340F, 0.135F, -0.420F}, 0.090F));
  // The missing length of cornice, face down in the grass.
  Pose const lost =
      facing({0.460F, 0.075F, -0.580F}, {1.0F, 0.10F, 0.16F}, {0.0F, 1.0F, 0.35F});
  solid = std::min(solid,
                   block(lost.local(p), {}, {0.200F, 0.060F, 0.075F}, 0.012F) +
                       (0.010F * rubble(p * 1.4F)));
  struct Lump {
    QVector3D at;
    float size;
  };
  for (Lump const& lump : {Lump{{-0.700F, 0.075F, -0.590F}, 0.080F},
                           Lump{{-0.480F, 0.050F, 0.610F}, 0.070F},
                           Lump{{0.560F, 0.075F, 0.560F}, 0.085F},
                           Lump{{0.180F, 0.045F, 0.625F}, 0.055F},
                           Lump{{-0.280F, 0.150F, -0.180F}, 0.060F}}) {
    float const facet =
        block(p, lump.at, QVector3D(1.25F, 0.80F, 1.0F) * lump.size, lump.size * 0.25F);
    solid = std::min(solid, facet + (0.018F * rubble(p * 1.5F)));
  }
  return solid;
}

} // namespace

auto build_ruined_temple() -> Mesh {
  std::array<Carving, 7> const parts{{
      {steps, {-0.96F, -0.04F, -0.74F}, {0.94F, 0.16F, 0.72F}, 0.0150F, 560},
      {wall,
       {-0.70F, 0.06F, -0.54F},
       {0.30F, 1.28F, -0.20F},
       0.0130F,
       560,
       Material::Ashlar},
      {columns, {-0.76F, 0.08F, -0.24F}, {0.74F, 1.54F, 0.20F}, 0.0125F, 940},
      {entablature, {-0.88F, 1.46F, -0.26F}, {0.78F, 2.10F, 0.24F}, 0.0130F, 700},
      {stumps, {-0.94F, 0.02F, 0.22F}, {0.86F, 0.92F, 0.60F}, 0.0120F, 460},
      {pier, {0.08F, 0.08F, 0.10F}, {0.56F, 1.12F, 0.56F}, 0.0125F, 330},
      {rubble_heap, {-0.82F, -0.03F, -0.70F}, {0.76F, 0.30F, 0.72F}, 0.0140F, 420},
  }};
  Field const stonework = all_of(parts);
  Mesh mesh;
  carve_all(mesh, parts, on_ground(stonework));
  append_ivy(mesh,
             stonework,
             {.centre = {0.150F, 0.360F, -0.400F}, .reach = 0.390F, .leaves = 210});
  append_ivy(mesh,
             stonework,
             {.centre = {-0.620F, 0.340F, 0.040F},
              .reach = 0.350F,
              .leaves = 160,
              .seed = 7U,
              .limit_x = 0.930F});
  append_ivy(mesh,
             stonework,
             {.centre = {-0.760F, 1.720F, 0.080F},
              .reach = 0.230F,
              .leaves = 70,
              .seed = 23U,
              .limit_x = 0.930F});
  return mesh;
}

} // namespace Render::GL::Sculpt
