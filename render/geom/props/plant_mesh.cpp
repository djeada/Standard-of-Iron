#include "render/geom/props/plant_mesh.h"

#include <cmath>
#include <numbers>

namespace Render::GL::BackendPipelines {
namespace {

constexpr float k_tau = 2.0F * std::numbers::pi_v<float>;

auto heading(float yaw) -> QVector3D {
  return {std::cos(yaw), 0.0F, std::sin(yaw)};
}

// Myrtle, broom, rock rose: a low dome that is all leaf, with flowers on top.
auto shrub(Leafage leafage) -> FoliageMesh {
  FoliageBuilder plant(leafage);
  const Crown dome{.middle = {0.0F, 0.24F, 0.0F}, .radii = {0.56F, 0.60F, 0.56F}};
  const std::array<FoliageBuilder::Cloud, 3> lobes{
      {{{0.02F, 0.42F, 0.0F}, {0.42F, 0.39F, 0.42F}, 25U},
       {{-0.32F, 0.26F, 0.16F}, {0.28F, 0.26F, 0.28F}, 13U},
       {{0.28F, 0.24F, -0.22F}, {0.26F, 0.24F, 0.26F}, 12U}}};
  plant.clouds(lobes,
               {.in_a_tuft = 3U, .length = 0.200F, .width = 0.046F, .heart = 0.76F},
               dome,
               41U);
  constexpr unsigned k_flowers = 9;
  for (unsigned flower = 0; flower < k_flowers; ++flower) {
    const float up =
        std::lerp(0.35F, 0.95F, (static_cast<float>(flower) + 0.5F) / k_flowers);
    const FoliageBuilder::Cloud& lobe = lobes[flower % lobes.size()];
    const QVector3D out = heading(static_cast<float>(flower) * k_golden_turn) *
                              std::sqrt(1.0F - up * up) +
                          QVector3D(0.0F, up, 0.0F);
    plant.tuft({.at = lobe.middle + out * lobe.radii * 1.04F,
                .out = out,
                .length = 0.115F,
                .width = 0.034F,
                .spread = 0.95F,
                .leaves = 5U,
                .open_base = 0.7F,
                .kind = k_bloom},
               dome,
               2174U + flower * 31U);
  }
  return plant.finish();
}

// Bear's breeches, the plant on the capitals of Corinth: broad lobed leaves that arch
// out of one root, and a tall spike of flowers.
auto acanthus(Leafage leafage) -> FoliageMesh {
  FoliageBuilder plant(leafage);
  const Crown rosette{.middle = {0.0F, -0.10F, 0.0F}, .radii = {0.75F, 0.55F, 0.75F}};
  constexpr unsigned k_leaves = 13;
  for (unsigned leaf = 0; leaf < k_leaves; ++leaf) {
    const unsigned seed = 71U + leaf * 53U;
    const float age = 1.0F - static_cast<float>(leaf) / (k_leaves - 1U);
    const QVector3D out =
        heading(static_cast<float>(leaf) * k_golden_turn + chance(seed, -0.2F, 0.2F));
    const float reach = std::lerp(0.28F, 0.80F, age) * chance(seed + 1U, 0.88F, 1.12F);
    plant.spray(
        {.base = out * 0.02F,
         .tip = out * reach + QVector3D(0.0F, std::lerp(0.42F, 0.05F, age), 0.0F),
         .arch = std::lerp(0.04F, 0.20F, age),
         .width = 0.200F,
         .fold = 0.10F,
         .sweep = 0.75F,
         .twigs = 5U,
         .open_base = 0.16F,
         .open_tip = 0.96F},
        rosette,
        seed + 5U);
  }
  constexpr std::array<QVector3D, 2> k_spikes{
      {{0.06F, 1.0F, 0.04F}, {-0.13F, 0.80F, 0.07F}}};
  for (unsigned spike = 0; spike < k_spikes.size(); ++spike) {
    const QVector3D top = k_spikes[spike];
    plant.blade(
        {.base = top * 0.04F, .tip = top, .width = 0.028F}, rosette, 7U + spike);
    for (const float yaw : {0.4F, 0.4F + 0.25F * k_tau}) {
      plant.spray({.base = top * 0.42F,
                   .tip = top,
                   .up = heading(yaw),
                   .width = 0.062F,
                   .fold = 0.0F,
                   .sweep = 0.8F,
                   .twigs = 6U,
                   .open_base = 0.55F,
                   .kind = k_bloom},
                  {.middle = top * 0.6F, .radii = {0.2F, 0.6F, 0.2F}},
                  91U + spike * 7U);
    }
  }
  return plant.finish();
}

auto fern(Leafage leafage) -> FoliageMesh {
  FoliageBuilder plant(leafage);
  const Crown mound{.middle = {0.0F, -0.15F, 0.0F}, .radii = {0.80F, 0.90F, 0.80F}};
  constexpr unsigned k_fronds = 13;
  for (unsigned frond = 0; frond < k_fronds; ++frond) {
    const unsigned seed = 101U + frond * 59U;
    const float age = 1.0F - static_cast<float>(frond) / (k_fronds - 1U);
    const QVector3D out =
        heading(static_cast<float>(frond) * k_golden_turn + chance(seed, -0.2F, 0.2F));
    const float reach = std::lerp(0.26F, 0.84F, age) * chance(seed + 1U, 0.86F, 1.12F);
    plant.spray(
        {.base = out * 0.02F,
         .tip = out * reach + QVector3D(0.0F, std::lerp(0.86F, 0.16F, age), 0.0F),
         .arch = std::lerp(0.06F, 0.34F, age),
         .width = 0.175F,
         .fold = 0.22F,
         .sweep = 0.7F,
         .twigs = 8U,
         .open_base = 0.10F},
        mound,
        seed + 5U);
  }
  return plant.finish();
}

// The giant reed of every river bank in the south, with last year's plumes.
auto reeds(Leafage leafage) -> FoliageMesh {
  FoliageBuilder plant(leafage);
  const Crown stand{.middle = {0.0F, 0.0F, 0.0F}, .radii = {0.35F, 0.80F, 0.35F}};
  constexpr unsigned k_stalks = 9;
  for (unsigned stalk = 0; stalk < k_stalks; ++stalk) {
    const unsigned seed = 131U + stalk * 61U;
    const QVector3D out = heading(static_cast<float>(stalk) * k_golden_turn);
    const QVector3D root =
        out * (0.17F * std::sqrt(static_cast<float>(stalk) / k_stalks));
    const float height = chance(seed + 1U, 0.66F, 0.94F);
    const QVector3D top =
        root + out * chance(seed + 2U, 0.02F, 0.14F) + QVector3D(0.0F, height, 0.0F);
    plant.blade({.base = root,
                 .tip = top,
                 .width = 0.034F,
                 .open_base = 0.12F,
                 .open_tip = 0.7F},
                stand,
                seed);
    // Leaves hang off the stalk to both sides, higher up on each.
    for (unsigned leaf = 0; leaf < 3U; ++leaf) {
      const unsigned key = seed + 11U + leaf * 7U;
      const float level = 0.30F + 0.21F * static_cast<float>(leaf);
      const QVector3D from = root + (top - root) * level;
      const QVector3D aside = heading(chance(key, 0.0F, k_tau));
      plant.blade({.base = from,
                   .tip = from + aside * chance(key + 1U, 0.18F, 0.30F) +
                          QVector3D(0.0F, chance(key + 2U, 0.02F, 0.20F), 0.0F),
                   .arch = 0.07F,
                   .width = 0.044F,
                   .open_base = 0.25F + 0.3F * level},
                  stand,
                  key + 3U);
    }
    if (stalk % 2U == 0U) {
      plant.tuft({.at = top - QVector3D(0.0F, 0.05F, 0.0F),
                  .out = (QVector3D(0.0F, 1.0F, 0.0F) + out * 0.22F).normalized(),
                  .length = 0.26F,
                  .width = 0.012F,
                  .spread = 0.22F,
                  .leaves = 6U,
                  .open_base = 0.6F,
                  .kind = k_dry},
                 stand,
                 seed + 41U);
    }
  }
  return plant.finish();
}

} // namespace

auto build_plant_mesh(PlantKind kind, Leafage leafage) -> FoliageMesh {
  switch (kind) {
  case PlantKind::Shrub:
    return shrub(leafage);
  case PlantKind::Acanthus:
    return acanthus(leafage);
  case PlantKind::Fern:
    return fern(leafage);
  case PlantKind::Reeds:
    return reeds(leafage);
  }
  return {};
}

} // namespace Render::GL::BackendPipelines
