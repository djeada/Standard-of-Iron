#include <array>
#include <cmath>
#include <numbers>

#include "render/creature/iron_dragon/sculpt.h"

namespace Render::GL::IronDragon {
namespace {

// A raised, four-sided scale. The broad end catches the light while the
// underside disappears into the next plate. Mirror the winding too.
void scale_plate(Sculpt& surface, V root, V tip, V across, V raised) {
  V const centre = root * .60F + tip * .40F;
  V const ridge = centre + raised;
  V const back = centre - raised * .55F;
  if (V::dotProduct(V::crossProduct(across, tip - root), raised) < 0.F) {
    across = -across;
  }
  std::array<V, 4> const edge{root, centre + across, tip, centre - across};
  for (unsigned i = 0; i < edge.size(); ++i) {
    V const a = edge[i];
    V const b = edge[(i + 1U) % edge.size()];
    surface.triangle(a, b, ridge);
    surface.triangle(b, a, back);
  }
}

// The horn sweeps out above the eye, back along the neck, then inward to a
// white point. Cast iron sleeves grip the first two growth rings.
void crown(Sculpt& iron, Sculpt& bone, Sculpt& bronze, float side, bool full) {
  V const base{side * .155F, .186F, .048F};
  V const bow{side * .533F, .566F, -.072F};
  V const hook{side * .685F, .327F, -.691F};
  V const tip{side * .641F, .781F, -.972F};
  auto axis = [&](float t) {
    float const u = 1.F - t;
    return base * (u * u * u) + bow * (3.F * t * u * u) + hook * (3.F * t * t * u) +
           tip * (t * t * t);
  };
  auto radius = [](float t) {
    return .004F + .142F * (1.F - t) * (1.F - .32F * t);
  };
  int const steps = full ? 32 : 8;
  int const sides = full ? 10 : 6;
  std::array<V, 10> ring{};
  V v{0, 0, 1};
  for (int i = 0; i <= steps; ++i) {
    float const t = static_cast<float>(i) / steps;
    V const forward = (axis(t + .01F) - axis(t - .01F)).normalized();
    V const u = V::crossProduct(v, forward).normalized();
    v = V::crossProduct(forward, u);
    float const r = radius(t) * (full && t > .32F && i % 4 == 1 ? 1.18F : 1.F);
    V const centre = axis(t);
    bool const band = full && (i == 5 || i == 10);
    Sculpt& surface = band ? bronze : (t < .32F ? iron : bone);
    std::array<V, 10> next{};
    for (int j = 0; j < sides; ++j) {
      float const a = j * (2.F * std::numbers::pi_v<float> / sides);
      next[j] = centre + u * (std::cos(a) * r) + v * (std::sin(a) * r);
    }
    for (int j = 0; j < sides; ++j) {
      int const k = (j + 1) % sides;
      if (i > 0) {
        surface.triangle(ring[j], ring[k], next[k]);
        surface.triangle(ring[j], next[k], next[j]);
      } else {
        surface.triangle(next[k], next[j], centre);
      }
      if (i == steps) {
        surface.triangle(next[j], next[k], centre);
      }
    }
    ring = next;
  }
}

void eye(Sculpt& hollow, Sculpt& flame, float s, bool full) {
  // A small hot coal in a deep socket. Give the coal a slightly wider
  // silhouette at a distance so that it survives the battle camera.
  V const centre{s * .217F, .125F, .217F};
  V const front{s * .76F, .335F, .556F};
  V const span{s * .083F, .053F, -.145F};
  V const up{-s * .014F, .094F, -.012F};
  int const sides = full ? 24 : 8;
  std::array<V, 24> previous{};
  auto lid = [&](Sculpt& layer, float width, float height, float depth) {
    std::array<V, 24> next{};
    for (int i = 0; i < sides; ++i) {
      float const a =
          static_cast<float>(i) * (2.F * std::numbers::pi_v<float> / sides) * s;
      float const x = std::cos(a);
      float const y = std::sin(a);
      // Pinch the ends of the socket under the orbital ridge.
      next[i] = centre + span * (width * x) +
                up * (height * y * (1.F - .48F * std::abs(x))) + front * depth;
    }
    for (int i = 0; i < sides; ++i) {
      int const j = (i + 1) % sides;
      layer.triangle(previous[i], previous[j], next[j]);
      layer.triangle(previous[i], next[j], next[i]);
    }
    previous = next;
  };
  for (int i = 0; i < sides; ++i) {
    float const a =
        static_cast<float>(i) * (2.F * std::numbers::pi_v<float> / sides) * s;
    previous[i] =
        centre - front * .071F + span * (.58F * std::cos(a)) + up * (.5F * std::sin(a));
  }
  lid(hollow, 1.F, 1.08F, .039F);
  lid(hollow, full ? .43F : .55F, .54F, .028F);
  lid(flame, .16F, .37F, .039F);
  for (int i = 0; i < sides; ++i) {
    flame.triangle(previous[i], previous[(i + 1) % sides], centre + front * .048F);
  }
}

void brow(Sculpt& iron, Sculpt& bronze, Sculpt& bone, float s, bool full) {
  V const root{s * .113F, .130F, .375F};
  V const brow_tip{s * .361F, .415F, -.062F};
  scale_plate(bone, root, brow_tip, {s * .088F, -.021F, 0}, {0, .105F, 0});
  V const cheek{s * .185F, .060F, .295F};
  V const spur{s * .491F, .105F, -.372F};
  scale_plate(bone, cheek, spur, {s * .033F, .069F, 0}, {s * .061F, 0, .028F});
  bone.curve({s * .198F, .095F, .109F},
             {s * .587F, .095F, -.128F},
             {s * .646F, -.133F, -.584F},
             .102F,
             .004F,
             full ? 7 : 3,
             6);
  if (!full) {
    return;
  }
  bronze.curve(
      root, {s * .294F, .222F, .209F}, {s * .342F, .276F, .02F}, .016F, .010F, 5, 6);
  bone.curve({s * .132F, .025F, .345F},
             {s * .225F, .023F, .214F},
             {s * .292F, .064F, .092F},
             .021F,
             .034F);
  // Spurs sweep back from the cheekbone.
  for (int i = 1; i < 3; ++i) {
    float const y = .095F - .076F * i;
    scale_plate(i == 1 ? bone : iron,
                {s * .22F, y, .125F},
                {s * (.485F - .034F * i), .202F - .196F * i, -.233F + .03F * i},
                {0, .067F, 0},
                {s * .069F, -.014F, .039F});
  }
}

// A live coal in a bronze setting. Share the four edges instead of laying
// one scale over another so the inset stays visible from either side.
void diadem(Sculpt& frame, Sculpt& stone) {
  constexpr std::array<V, 4> rim{{{0, .363F, .065F},
                                  {-.078F, .270F, .225F},
                                  {0, .152F, .451F},
                                  {.078F, .270F, .225F}}};
  constexpr std::array<V, 4> inset{{{0, .386F, .117F},
                                    {-.043F, .331F, .225F},
                                    {0, .248F, .361F},
                                    {.043F, .331F, .225F}}};
  for (unsigned i = 0; i < rim.size(); ++i) {
    unsigned const j = (i + 1U) % rim.size();
    frame.triangle(rim[i], rim[j], inset[j]);
    frame.triangle(rim[i], inset[j], inset[i]);
    stone.triangle(inset[i], inset[j], {0, .371F, .213F});
  }
}

void fangs(Sculpt& bone, float s, bool full) {
  // Short teeth clasp inside the lower jaw. The sabre passes outside it.
  for (int i = 0; i < 6; ++i) {
    if (!full && (i == 0 || i == 2)) {
      continue;
    }
    float const z = .241F + i * .079F;
    float const x = s * (.102F + .017F * std::abs(i - 3));
    float const length = i == 4 ? .219F : .073F + .018F * ((i + 1) % 3);
    V const gum{x, .045F, z};
    V const tip{x + s * .011F, -length, z - (i == 4 ? .095F : .039F)};
    float const root = i == 4 ? .049F : .031F;
    if (full) {
      bone.curve(gum, {x + s * .029F, -.055F, z + .016F}, tip, root, .003F, 4, 6);
    } else {
      bone.taper(gum, tip, root, .003F, 5);
    }
  }
}
} // namespace

auto skull(bool full) -> Joint {
  Joint head;
  Sculpt bone, iron, bronze, hollow, flame;
  bone.loft({{-.185F, .082F, .143F, .131F},
             {-.046F, .097F, .257F, .209F},
             {.097F, .105F, .267F, .201F},
             {.220F, .086F, .217F, .144F},
             {.362F, .054F, .141F, .096F},
             {.48F, .042F, .131F, .080F},
             {.61F, .052F, .156F, .096F},
             {.723F, .011F, .078F, .07F},
             {.745F, -.032F, .039F, .044F}});

  scale_plate(iron, {0, .279F, -.156F}, {0, .106F, .512F}, {.125F, 0, 0}, {0, .16F, 0});
  if (full) {
    diadem(bronze, flame);
    bone.curve({0, .305F, .036F}, {0, .39F, -.171F}, {0, .558F, -.342F}, .095F);
  }
  for (float s : {-1.F, 1.F}) {
    crown(iron, bone, bronze, s, full);
    brow(iron, bronze, bone, s, full);
    eye(hollow, flame, s, full);
    fangs(bone, s, full);
    scale_plate(hollow,
                {s * .131F, .089F, .516F},
                {s * .050F, .025F, .735F},
                {s * -.022F, .068F, 0},
                {s * .071F, .063F, 0});
    if (full) {
      // A nasal ridge flares above each nostril and curls into the hook.
      bone.curve({s * .100F, .105F, .489F},
                 {s * .151F, .210F, .615F},
                 {s * .041F, .056F, .723F},
                 .031F,
                 .016F);
    }
    // A hollow separates the eye socket from the upper canine.
    scale_plate(hollow,
                {s * .176F, .061F, .297F},
                {s * .132F, .048F, .475F},
                {0, .036F, 0},
                {s * .018F, .019F, 0});
  }
  bone.attach(head, k_ivory);
  hollow.attach(head, k_grave_leather_dark, k_material_leather);
  iron.attach(head, k_patina);
  if (full) {
    bronze.attach(head, k_bronze);
  }
  flame.attach(head, k_ember);
  return head;
}

auto jaw(bool full) -> Joint {
  Joint jawbone;
  Sculpt bone, iron, bronze, throat, fire;
  bone.loft({{-.092F, -.052F, .149F, .084F},
             {.046F, -.067F, .198F, .113F},
             {.196F, -.114F, .156F, .079F},
             {.385F, -.128F, .126F, .049F},
             {.561F, -.116F, .112F, .043F},
             {.686F, -.094F, .067F, .028F}});
  fire.loft({{.036F, -.012F, .107F, .086F},
             {.218F, -.052F, .124F, .049F},
             {.488F, -.076F, .099F, .037F},
             {.618F, -.079F, .057F, .012F}});
  for (float s : {-1.F, 1.F}) {
    bone.taper({s * .083F, -.103F, .595F},
               {s * .128F, .024F, .656F},
               .032F,
               .003F,
               full ? 8 : 5);
    scale_plate(iron,
                {s * .188F, -.083F, -.051F},
                {s * .076F, -.143F, .588F},
                {s * .027F, .068F, 0},
                {s * .05F, -.005F, .017F});
    if (full) {
      // The split tongue sits to either side of the channel of fire.
      throat.curve({s * .087F, -.026F, .068F},
                   {s * .073F, -.031F, .365F},
                   {s * .039F, -.060F, .59F},
                   .050F,
                   .012F,
                   8);
      bronze.curve({s * .215F, -.084F, .024F},
                   {s * .218F, -.137F, .179F},
                   {s * .118F, -.147F, .434F},
                   .017F,
                   .004F,
                   6,
                   6);
      for (int i = 0; i < 4; ++i) {
        float const z = .269F + i * .084F;
        bone.taper(
            {s * .101F, -.108F, z}, {s * .094F, -.019F, z + .021F}, .019F, .002F, 5);
      }
      iron.taper({s * .177F, 0, 0}, {s * .267F, 0, 0}, .099F, .088F, 12);
      bronze.taper({s * .26F, 0, 0}, {s * .279F, 0, 0}, .071F, .057F, 10);
      iron.taper({s * .272F, 0, 0}, {s * .286F, 0, 0}, .032F, .026F, 6);
    }
    bone.curve({s * .126F, -.152F, .194F},
               {s * .19F, -.323F, .216F},
               {s * .252F, -.368F, -.090F},
               .054F,
               .004F,
               full ? 5 : 2,
               6);
  }
  bone.attach(jawbone, k_ivory);
  iron.attach(jawbone, k_patina);
  if (full) {
    bronze.attach(jawbone, k_bronze);
    throat.attach(jawbone, k_marrow, k_material_leather);
  }
  fire.attach(jawbone, k_cinder);
  return jawbone;
}

} // namespace Render::GL::IronDragon
