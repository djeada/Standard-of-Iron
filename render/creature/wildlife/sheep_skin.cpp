#include <algorithm>
#include <cmath>

#include "render/creature/wildlife/organic_skin.h"
#include "render/creature/wildlife/sheep.h"
#include "render/creature/wildlife/sheep_build.h"
#include "render/creature/wildlife/wildlife_parts.h"

namespace Render::Wildlife {

namespace {

constexpr auto role(SheepRole r) -> std::uint8_t {
  return static_cast<std::uint8_t>(r);
}

constexpr QVector3D k_round(1.0F, 1.0F, 1.0F);

auto fleece() -> std::vector<Flesh> {
  const Anatomy& a = k_sheep_anatomy;
  constexpr std::uint8_t wool = role(SheepRole::Wool);
  constexpr QVector3D k_barrel(0.88F, 1.0F, 1.0F);
  QVector3D const nape = a.poll - a.withers;
  std::vector<Flesh> flesh{
      {{0, .440F, .190F},
       {0, .426F, .020F},
       .158F,
       .170F,
       Bone::Chest,
       wool,
       .06F,
       k_barrel,
       .030F},
      {{0, .430F, -.040F},
       {0, .438F, -.230F},
       .168F,
       .150F,
       Bone::Body,
       wool,
       .06F,
       k_barrel,
       .030F},
      {{0, .366F, .250F},
       {0, .380F, .200F},
       .078F,
       .090F,
       Bone::Chest,
       wool,
       .05F,
       k_round,
       .024F},
      {a.withers - QVector3D(0, .020F, .010F),
       a.withers + (nape * .55F) - QVector3D(0, .010F, 0),
       .116F,
       .094F,
       Bone::NeckTop,
       wool,
       .05F,
       k_round,
       .026F},
      {a.withers + (nape * .55F),
       a.poll - QVector3D(0, .020F, .024F),
       .090F,
       .066F,
       Bone::NeckTop,
       wool,
       .035F,
       k_round,
       .020F},
      {a.poll + QVector3D(0, .042F, .000F),
       a.poll + QVector3D(0, .036F, .036F),
       .046F,
       .034F,
       Bone::Head,
       role(SheepRole::WoolLight),
       .02F,
       {1.1F, 1, 1},
       .016F},
      {a.tail_base + QVector3D(0, 0, .030F),
       a.tail_mid,
       .046F,
       .040F,
       Bone::TailBase,
       wool,
       .035F,
       k_round,
       .014F},
      {a.tail_mid,
       a.tail_tip,
       .038F,
       .024F,
       Bone::TailTip,
       role(SheepRole::WoolGrubby),
       .03F,
       k_round,
       .012F},
  };
  constexpr std::array<Bone, k_leg_count> k_upper{
      Bone::ShoulderFL, Bone::ShoulderFR, Bone::ShoulderBL, Bone::ShoulderBR};
  for (std::size_t i = 0; i < k_leg_count; ++i) {
    const LegJoints& leg = a.legs[i];
    bool const front = i < 2U;
    flesh.push_back({leg.shoulder + QVector3D(-.10F * leg.shoulder.x(), .055F, 0),
                     leg.shoulder + ((leg.knee - leg.shoulder) * .42F),
                     front ? .070F : .086F,
                     front ? .050F : .056F,
                     k_upper[i],
                     wool,
                     .045F,
                     {.80F, 1, 1},
                     .020F});
  }
  return flesh;
}

auto skin() -> std::vector<Flesh> {
  const Anatomy& a = k_sheep_anatomy;
  constexpr std::uint8_t face = role(SheepRole::Face);
  constexpr std::uint8_t hoof = role(SheepRole::Hoof);
  constexpr std::array<Bone, k_leg_count> k_upper{
      Bone::ShoulderFL, Bone::ShoulderFR, Bone::ShoulderBL, Bone::ShoulderBR};
  constexpr std::array<Bone, k_leg_count> k_lower{
      Bone::KneeFL, Bone::KneeFR, Bone::KneeBL, Bone::KneeBR};
  constexpr std::array<Bone, k_leg_count> k_foot{
      Bone::FootFL, Bone::FootFR, Bone::FootBL, Bone::FootBR};
  std::vector<Flesh> flesh;
  for (std::size_t i = 0; i < k_leg_count; ++i) {
    const LegJoints& leg = a.legs[i];
    flesh.push_back({leg.shoulder, leg.knee, .046F, .027F, k_upper[i], face, .02F});
    flesh.push_back({leg.knee, leg.foot, .027F, .019F, k_lower[i], face, .018F});
    flesh.push_back({leg.foot,
                     leg.toe + QVector3D(0, .016F, 0),
                     .022F,
                     .021F,
                     k_foot[i],
                     face,
                     .016F});
    flesh.push_back({leg.toe + QVector3D(0, .014F, .002F),
                     leg.toe + QVector3D(0, .010F, .020F),
                     .024F,
                     .019F,
                     k_foot[i],
                     hoof,
                     .008F,
                     {1.1F, .8F, 1}});
  }
  return flesh;
}

auto skull() -> std::vector<Flesh> {
  const Anatomy& a = k_sheep_anatomy;
  constexpr std::uint8_t face = role(SheepRole::Face);
  return {
      {a.poll + QVector3D(0, -.004F, -.006F),
       a.poll + QVector3D(0, -.014F, .040F),
       .062F,
       .055F,
       Bone::Head,
       face,
       .03F,
       {.94F, 1, 1}},
      {a.poll + QVector3D(0, -.022F, .052F),
       a.muzzle + QVector3D(0, .008F, -.016F),
       .050F,
       .032F,
       Bone::Head,
       face,
       .03F,
       {.88F, 1, 1}},
  };
}

// Tight rolls of wool, bigger than life so they still read from the war map's height.
auto curl_at(const QVector3D& p) -> float {
  // Sampled at a slant, so rows of curls never line up with the rows of the mesh.
  QVector3D const slant(p.x() + (0.55F * p.z()),
                        p.y() - (0.45F * p.x()) + (0.35F * p.z()),
                        p.z() - (0.50F * p.y()));
  return coat_curls(slant * 13.0F);
}

auto curls(const QVector3D& p) -> float {
  return (curl_at(p) * 1.25F) + (coat_noise(p * 7.0F) * 0.5F) - 0.75F;
}

// Bright on top, in shadow where the fleece folds under, dirty along the belly.
auto fleece_tone(const QVector3D& p,
                 const QVector3D& n,
                 std::uint8_t from) -> std::uint8_t {
  if (from != role(SheepRole::Wool)) {
    return from;
  }
  float const crown = curl_at(p);
  if (n.y() < -0.35F && p.y() < 0.36F) {
    return role(SheepRole::WoolGrubby);
  }
  if (crown < 0.50F) {
    return role(SheepRole::WoolShade);
  }
  return role(n.y() + (crown * 0.5F) > 1.05F ? SheepRole::WoolLight : SheepRole::Wool);
}

void add_face(MeshNodes& nodes) {
  const Anatomy& a = k_sheep_anatomy;
  for (float const side : {-1.0F, 1.0F}) {
    nodes.push_back(bead("sheep.eye",
                         Bone::Head,
                         role(SheepRole::Eye),
                         a.poll + QVector3D(side * .053F, -.004F, .052F),
                         {.014F, .015F, .017F}));
    nodes.push_back(bead("sheep.glint",
                         Bone::Head,
                         role(SheepRole::WoolLight),
                         a.poll + QVector3D(side * .063F, .003F, .058F),
                         {.0045F, .0045F, .0045F}));
    nodes.push_back(bead("sheep.nostril",
                         Bone::Head,
                         role(SheepRole::Eye),
                         a.muzzle + QVector3D(side * .013F, .010F, .014F),
                         {.006F, .005F, .006F}));
  }
}

} // namespace

auto grow_sheep(SkinDetail detail) -> MeshNodes {
  const Anatomy& a = k_sheep_anatomy;
  bool const full = detail == SkinDetail::Full;
  MeshNodes nodes = grow_skin({.name = "sheep.fleece",
                               .flesh = fleece(),
                               .cell = full ? 0.0215F : 0.044F,
                               .coat = &curls,
                               .paint = &fleece_tone});
  append(nodes,
         grow_skin(
             {.name = "sheep.legs", .flesh = skin(), .cell = full ? 0.016F : 0.034F}));
  append(
      nodes,
      grow_skin(
          {.name = "sheep.skull", .flesh = skull(), .cell = full ? 0.016F : 0.034F}));
  append(nodes,
         grow_skin({.name = "sheep.jaw",
                    .flesh = {{a.jaw_hinge,
                               a.jaw_tip,
                               .036F,
                               .022F,
                               Bone::Jaw,
                               role(SheepRole::Face),
                               .02F,
                               {.9F, .8F, 1}}},
                    .cell = full ? 0.014F : 0.030F}));
  nodes.push_back(bead("sheep.nose",
                       Bone::Head,
                       role(SheepRole::Nose),
                       a.muzzle + QVector3D(0, .006F, .002F),
                       {.026F, .019F, .017F}));
  for (float const side : {-1.0F, 1.0F}) {
    bool const left = side < 0.0F;
    auto place = [&](const QVector3D& p) {
      return left ? mirrored(p) : p;
    };
    append(nodes,
           grow_leaf({.name = "sheep.ear",
                      .bone = left ? Bone::EarL : Bone::EarR,
                      .outer_role = role(SheepRole::Face),
                      .inner_role = role(SheepRole::Nose),
                      .base = place(a.ear_base),
                      .tip = place(a.ear_tip),
                      .opening = {0, -.45F, 1},
                      .half_width = .036F,
                      .fullness = .5F}));
  }
  if (full) {
    add_face(nodes);
  }
  return nodes;
}

} // namespace Render::Wildlife
