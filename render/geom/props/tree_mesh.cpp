#include "render/geom/props/tree_mesh.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace Render::GL::BackendPipelines {
namespace {

constexpr float k_tau = 2.0F * std::numbers::pi_v<float>;

} // namespace

auto build_pine_tree_mesh(Leafage leafage) -> FoliageMesh {
  FoliageBuilder tree(leafage);
  tree.limb(std::array<FoliageBuilder::Joint, 5>{{{{0.0F, -0.03F, 0.0F}, 0.092F},
                                                  {{0.003F, 0.07F, 0.0F}, 0.062F},
                                                  {{0.014F, 0.40F, -0.010F}, 0.046F},
                                                  {{0.008F, 0.90F, 0.006F}, 0.026F},
                                                  {{0.0F, 1.36F, 0.0F}, 0.006F}}},
            7U,
            0.10F,
            11U);

  // Boughs stand around the stem in whorls, one for each year. The oldest have sunk
  // under their own weight, the youngest still point up.
  constexpr unsigned k_whorls = 12;
  const Crown crown{.middle = {0.0F, 0.42F, 0.0F}, .radii = {0.52F, 1.0F, 0.52F}};
  tree.heart(
      {.middle = {0.0F, 0.70F, 0.0F}, .radii = {0.095F, 0.38F, 0.095F}}, 0.55F, 3U);
  for (unsigned whorl = 0; whorl < k_whorls; ++whorl) {
    const float age = 1.0F - static_cast<float>(whorl) / (k_whorls - 1U);
    const float height = 1.31F - 0.96F * std::pow(age, 1.05F);
    const float reach = 0.085F + 0.405F * std::pow(age, 0.80F);
    const unsigned boughs = 5U + static_cast<unsigned>(std::lround(3.0F * age));
    for (unsigned bough = 0; bough < boughs; ++bough) {
      const unsigned seed = whorl * 131U + bough * 17U + 5U;
      const float yaw =
          k_tau * (static_cast<float>(bough) + chance(seed, -0.22F, 0.22F)) / boughs +
          static_cast<float>(whorl) * k_golden_turn;
      const QVector3D out(std::cos(yaw), 0.0F, std::sin(yaw));
      const QVector3D side(-out.z(), 0.0F, out.x());
      const float span = reach * chance(seed + 1U, 0.80F, 1.14F);
      const float rise = std::lerp(0.95F, -0.46F, std::pow(age, 0.45F)) +
                         chance(seed + 2U, -0.09F, 0.09F);
      const QVector3D base(0.0F, height + chance(seed + 3U, -0.03F, 0.03F), 0.0F);
      const QVector3D tip = base + out * span + QVector3D(0.0F, rise * span, 0.0F);
      tree.spray({.base = base,
                  .tip = tip,
                  .arch = 0.08F * span,
                  .width = std::lerp(0.46F, 0.31F, age) * span,
                  .fold = 0.50F,
                  .sweep = 1.0F,
                  .twigs = 8U,
                  .open_base = 0.05F},
                 crown,
                 seed + 5U);
      if (age < 0.30F) {
        continue;
      }
      for (const float hand : {-1.0F, 1.0F}) {
        const unsigned key = seed + (hand > 0.0F ? 9U : 13U);
        const QVector3D fork = base + (tip - base) * 0.20F;
        const QVector3D end = base + out * (span * chance(key, 0.66F, 0.86F)) +
                              side * (hand * span * chance(key + 1U, 0.32F, 0.48F)) +
                              QVector3D(0.0F, (rise - 0.16F) * span * 0.9F, 0.0F);
        tree.spray({.base = fork,
                    .tip = end,
                    .arch = 0.05F * span,
                    .width = 0.23F * span,
                    .fold = 0.55F,
                    .sweep = 1.0F,
                    .twigs = 6U,
                    .open_base = 0.10F},
                   crown,
                   key + 5U);
      }
    }
  }
  for (const auto& up : {QVector3D(1.0F, 0.0F, 0.0F), QVector3D(0.0F, 0.0F, 1.0F)}) {
    tree.spray({.base = {0.0F, 1.18F, 0.0F},
                .tip = {0.003F, 1.42F, 0.003F},
                .up = up,
                .width = 0.06F,
                .twigs = 5U,
                .open_base = 0.4F},
               crown,
               71U + static_cast<unsigned>(up.x() * 3.0F));
  }
  return tree.finish();
}

auto build_cypress_tree_mesh(Leafage leafage) -> FoliageMesh {
  FoliageBuilder tree(leafage);
  tree.limb(std::array<FoliageBuilder::Joint, 4>{{{{0.0F, -0.03F, 0.0F}, 0.064F},
                                                  {{0.004F, 0.08F, 0.0F}, 0.040F},
                                                  {{0.012F, 0.50F, -0.006F}, 0.028F},
                                                  {{0.0F, 1.10F, 0.0F}, 0.010F}}},
            7U,
            0.12F,
            17U);

  // Every branch climbs close to the stem and ends in a plume of its own, so that the
  // whole stands like a flame.
  const auto girth = [](float height) {
    const float level = std::clamp((height - 0.10F) / 1.54F, 0.0F, 1.0F);
    return 0.262F * std::pow(level, 0.42F) * std::pow(1.0F - level, 0.72F);
  };
  const Crown crown{.middle = {0.0F, 0.45F, 0.0F}, .radii = {0.16F, 1.1F, 0.16F}};
  tree.heart(
      {.middle = {0.0F, 0.74F, 0.0F}, .radii = {0.100F, 0.62F, 0.100F}}, 0.34F, 5U);
  constexpr unsigned k_rows = 16;
  for (unsigned row = 0; row < k_rows; ++row) {
    const float level = static_cast<float>(row) / (k_rows - 1U);
    const auto plumes =
        static_cast<unsigned>(std::lround(std::lerp(9.0F, 5.0F, level)));
    for (unsigned plume = 0; plume < plumes; ++plume) {
      const unsigned seed = row * 61U + plume * 23U + 9U;
      const float yaw =
          k_tau * (static_cast<float>(plume) + chance(seed, -0.3F, 0.3F)) / plumes +
          static_cast<float>(row) * k_golden_turn;
      const QVector3D out(std::cos(yaw), 0.0F, std::sin(yaw));
      const float foot = 0.13F + 1.20F * level + chance(seed + 1U, -0.04F, 0.04F);
      const float length =
          std::lerp(0.34F, 0.25F, level) * chance(seed + 2U, 0.82F, 1.18F);
      const float top = std::min(foot + length, 1.62F);
      const float stand = girth(top) * chance(seed + 3U, 0.92F, 1.16F) + 0.006F;
      tree.spray({.base = out * (0.55F * girth(foot)) + QVector3D(0.0F, foot, 0.0F),
                  .tip = out * stand + QVector3D(0.0F, top, 0.0F),
                  .up = out,
                  .arch = 0.035F * (1.0F - level),
                  .width = std::lerp(0.074F, 0.048F, level),
                  .fold = 0.30F,
                  .sweep = 2.6F,
                  .twigs = 6U,
                  .open_base = 0.16F},
                 crown,
                 seed + 5U);
    }
  }
  return tree.finish();
}

auto build_olive_tree_mesh(Leafage leafage) -> FoliageMesh {
  FoliageBuilder tree(leafage);
  // A short bole, old and twisted, which forks at the height of a man.
  const QVector3D knee(-0.050F, 0.22F, -0.030F);
  const QVector3D fork(-0.080F, 0.41F, 0.040F);
  tree.limb(std::array<FoliageBuilder::Joint, 5>{{{{0.014F, -0.03F, 0.004F}, 0.150F},
                                                  {{0.014F, 0.06F, 0.004F}, 0.098F},
                                                  {knee, 0.078F},
                                                  {{-0.074F, 0.32F, 0.010F}, 0.084F},
                                                  {fork, 0.056F}}},
            9U,
            0.26F,
            11U);

  // The crown is a handful of clouds, large and small, each at the end of its limb.
  // They stand apart, so that light and shade fall between them.
  const Crown crown{.middle = {-0.01F, 0.66F, 0.01F}, .radii = {0.72F, 0.62F, 0.72F}};
  struct Limb {
    float yaw;
    float from_stem;
    float height;
    float size;
  };
  constexpr std::array<Limb, 10> k_limbs{{{0.35F, 0.40F, 0.79F, 0.225F},
                                          {1.60F, 0.42F, 0.84F, 0.205F},
                                          {2.90F, 0.37F, 0.77F, 0.235F},
                                          {4.05F, 0.43F, 0.82F, 0.210F},
                                          {5.30F, 0.38F, 0.86F, 0.220F},
                                          {0.95F, 0.17F, 1.02F, 0.225F},
                                          {3.10F, 0.20F, 0.99F, 0.215F},
                                          {5.00F, 0.15F, 1.05F, 0.200F},
                                          {2.20F, 0.03F, 1.15F, 0.165F},
                                          {4.70F, 0.47F, 0.62F, 0.125F}}};
  std::array<FoliageBuilder::Cloud, k_limbs.size()> clouds;
  for (unsigned i = 0; i < clouds.size(); ++i) {
    const auto [yaw, from_stem, height, size] = k_limbs[i];
    const unsigned seed = 211U + i * 73U;
    const QVector3D middle(
        std::cos(yaw) * from_stem - 0.01F, height, std::sin(yaw) * from_stem + 0.01F);
    clouds[i] = {.middle = middle,
                 .radii = QVector3D(1.0F, 0.74F, 1.0F) * size,
                 .tufts =
                     6U + static_cast<unsigned>(std::lround(1420.0F * size * size))};

    const QVector3D bend = fork + (middle - fork) * 0.55F +
                           QVector3D(0.0F, chance(seed + 4U, -0.10F, -0.04F), 0.0F);
    tree.limb(
        std::array<FoliageBuilder::Joint, 3>{
            {{fork + (knee - fork) * 0.25F, 0.046F}, {bend, 0.028F}, {middle, 0.008F}}},
        5U,
        0.18F,
        seed);
  }
  tree.clouds(clouds,
              {.in_a_tuft = 3U, .length = 0.078F, .width = 0.0175F, .heart = 0.56F},
              crown,
              5U);
  return tree.finish();
}

auto build_palm_tree_mesh(Leafage leafage) -> FoliageMesh {
  FoliageBuilder tree(leafage);
  // A slim stem that swells under the crown, where the oldest fronds have been.
  tree.limb(std::array<FoliageBuilder::Joint, 8>{{{{0.0F, -0.04F, 0.0F}, 0.096F},
                                                  {{0.002F, 0.05F, 0.001F}, 0.072F},
                                                  {{0.012F, 0.30F, 0.005F}, 0.060F},
                                                  {{0.035F, 0.62F, 0.014F}, 0.054F},
                                                  {{0.060F, 0.92F, 0.023F}, 0.054F},
                                                  {{0.069F, 1.05F, 0.027F}, 0.068F},
                                                  {{0.073F, 1.14F, 0.028F}, 0.058F},
                                                  {{0.073F, 1.21F, 0.028F}, 0.016F}}},
            8U,
            0.08F,
            23U);

  const QVector3D top(0.073F, 1.15F, 0.028F);
  const Crown crown{.middle = top - QVector3D(0.0F, 0.34F, 0.0F),
                    .radii = {0.80F, 0.60F, 0.80F}};
  // From the young fronds, which still stand up, to the old ones that hang.
  struct Ring {
    unsigned fronds;
    unsigned leaflets;
    float reach;
    float rise;
    float arch;
    float width;
    float kind;
  };
  constexpr std::array<Ring, 4> k_rings{{
      {6U, 13U, 0.30F, 0.30F, 0.07F, 0.120F, k_green},
      {10U, 19U, 0.62F, 0.03F, 0.24F, 0.200F, k_green},
      {10U, 18U, 0.62F, -0.36F, 0.24F, 0.195F, k_green},
      {8U, 9U, 0.24F, -0.46F, 0.09F, 0.095F, k_dry},
  }};
  unsigned seed = 401U;
  for (const Ring& ring : k_rings) {
    for (unsigned frond = 0; frond < ring.fronds; ++frond, seed += 97U) {
      const float yaw = k_tau *
                            (static_cast<float>(frond) + chance(seed, -0.24F, 0.24F)) /
                            static_cast<float>(ring.fronds) +
                        ring.reach * 9.0F;
      const QVector3D out(std::cos(yaw), 0.0F, std::sin(yaw));
      const float grown = chance(seed + 1U, 0.88F, 1.10F);
      const float rise = ring.rise + chance(seed + 2U, -0.07F, 0.07F);
      const QVector3D base = top + out * 0.024F;
      tree.spray(
          {.base = base,
           .tip = base + out * (ring.reach * grown) + QVector3D(0.0F, rise, 0.0F),
           .arch = ring.arch * grown,
           .width = ring.width,
           .fold = 0.85F,
           .sweep = 1.8F,
           .twigs = ring.leaflets,
           .open_base = 0.22F,
           .open_tip = 1.0F,
           .kind = ring.kind},
          crown,
          seed + 5U);
    }
  }
  // Dates hang under them.
  for (unsigned bunch = 0; bunch < 4U; ++bunch, seed += 97U) {
    const float yaw = 0.7F + static_cast<float>(bunch) * 1.75F;
    const QVector3D out(std::cos(yaw), -1.6F, std::sin(yaw));
    tree.tuft({.at = top + QVector3D(std::cos(yaw), -0.55F, std::sin(yaw)) * 0.085F,
               .out = out.normalized(),
               .length = 0.125F,
               .width = 0.011F,
               .spread = 0.34F,
               .leaves = 9U,
               .open_base = 0.35F,
               .open_tip = 0.9F,
               .kind = k_bloom},
              crown,
              seed);
  }
  return tree.finish();
}

} // namespace Render::GL::BackendPipelines
