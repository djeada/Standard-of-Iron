#include "directional_shadows.glsl"
#include "environment_lighting.glsl"
#include "local_lighting.glsl"
#include "surface_detail.glsl"

// What all plants that are built of real leaves have in common
// (render/geom/props/foliage_builder.h): how their leaves and their wood take the
// light, the snow and the blight. Which colour the leaves have is up to each plant.

uniform float u_snow_coverage;

// What is no green leaf adds its kind to its openness: 2 for dry leaves, 4 for blossom
// and fruit.
float foliage_kind(float open) {
  return 2.0 * floor(open * 0.5);
}

const float k_leaf_dry = 2.0;
const float k_leaf_bloom = 4.0;

struct FoliageSpot {
  vec3 color;
  vec3 normal;
  vec3 world;   // where to look for its shadow
  float sky;    // how much of it it sees
  float thin;   // how much sun comes through from behind
  float passed; // how much light the leaves around pass on to it
};

// The heart of a crown stands for all the leaves behind the outer ones. It has no tips.
bool foliage_is_heart(float along) {
  return along <= 0.0;
}

// Where the dead have been, whole sprays are bare. `own` sets a spray apart. The hearts
// go first, or they would be left as bare lumps.
bool foliage_has_fallen(float own, float along, float corruption) {
  return own <
         (foliage_is_heart(along) ? corruption * 4.2 - 0.3 : corruption * 0.86 - 0.06);
}

// Up close each sliver of the mesh is a twig with leaflets or needles on both sides,
// `count` of them on its whole length. This is 0 between them, or less, and 1 along the
// middle of each. From where they would be finer than the pixels the twig is whole.
float foliage_leaflet(vec3 spray, float count) {
  if (foliage_is_heart(spray.y)) {
    return 0.5;
  }
  float side = abs(spray.x - 0.5) * 2.0;
  float run = spray.y * count - side * 0.9;
  float carved = 1.0 - smoothstep(0.10, 0.34, fwidth(run));
  float width = mix(1.0, 1.0 - 0.78 * side, carved);
  float across = abs(fract(run) - 0.5) * 2.0;
  return mix(0.5, 1.0 - across / max(width, 0.001), carved);
}

vec3 foliage_blighted(vec3 color, float own, float corruption) {
  return mix(color,
             vec3(0.21, 0.195, 0.19) * mix(0.8, 1.2, own),
             smoothstep(0.05, 0.78, corruption));
}

// Leaves for those who play without painted surfaces: light and dark spots from -1 to
// 1, gone before they are smaller than a pixel.
float foliage_speckle(SoiPlace modelled, float tile) {
  float leaves = 25.0 / tile;
  vec3 p = modelled.position * leaves;
  vec3 bent = p + 1.9 * sin(p.yzx * 0.73 + 1.3);
  float width = leaves * (length(modelled.dx) + length(modelled.dy));
  return (sin(bent.x) * sin(bent.y) + sin(bent.z) * sin(bent.x + 2.1)) * 0.6 *
         (1.0 - smoothstep(1.2, 3.4, width));
}

// `open` is 0 in the dark heart of the crown and 1 at its outside, `along` runs from
// the foot of a spray to its tips. `tile` is how much of the model one tile of the
// painted leaves covers.
FoliageSpot foliage_leaf(vec3 color,
                         float open,
                         float along,
                         float corruption,
                         vec3 normal,
                         SoiPlace at,
                         SoiPlace modelled,
                         float tile) {
  if (foliage_is_heart(along)) {
#if SOI_SURFACE_DETAIL
    SoiSurface leaves =
        soi_clothe_surface(at, modelled, normal, k_surface_leaves, tile, 1.30);
    color *= leaves.tone;
    normal = leaves.normal;
    open *= soi_surface_cavity(leaves, 0.60);
#else
    open *= 0.66 + 0.62 * foliage_speckle(modelled, tile);
#endif
  }
  // Where the sun falls on the outer leaves they are lighter and warmer.
  float caught = smoothstep(0.40, 1.0, soi_wrapped_diffuse(normal)) * open;
  color *= mix(vec3(0.94, 0.98, 1.03), vec3(1.50, 1.42, 1.06), caught);
  // Snow lies on what is uppermost first. The more there is, the further down it comes.
  float upper =
      smoothstep(-0.10, 0.70, normal.y + 0.45 * along) * smoothstep(0.10, 0.75, open);
  float snow = smoothstep(1.05, 1.5, upper + clamp(u_snow_coverage, 0.0, 1.0)) *
               (1.0 - 0.75 * corruption);
  // Leaves turn to the sky. Those right beside a leaf let the sun through to it, so
  // only what stands further off throws a shadow.
  return FoliageSpot(mix(color, vec3(0.86, 0.89, 0.94), 0.88 * snow),
                     normalize(normal + vec3(0.0, 0.40, 0.0)),
                     at.position + environment_primary_direction() * 0.32,
                     mix(0.38, 1.26, open),
                     open * along * (1.0 - snow),
                     0.72);
}

FoliageSpot foliage_wood(vec3 color, vec3 normal, SoiPlace at, SoiPlace modelled) {
#if SOI_SURFACE_DETAIL
  SoiSurface bark =
      soi_clothe_surface(at, modelled, normal, k_surface_bark, 0.34, 1.10);
#else
  SoiSurface bark = soi_plain_surface(normal);
#endif
  return FoliageSpot(color * bark.tone,
                     bark.normal,
                     at.position,
                     0.85 * soi_surface_cavity(bark, 0.42),
                     0.0,
                     0.0);
}

// The lit colour of a spot. `key` is soi_key_light().
vec3 foliage_light(FoliageSpot spot, vec3 key, vec3 view_dir) {
  vec3 n = spot.normal;
  // The shaded side of a crown is never black.
  vec3 scattered = soi_canopy_scatter(n) * spot.passed;
  vec3 color = spot.color * (environment_ambient_light(n) * spot.sky +
                             (key + scattered) * sqrt(spot.sky));
  float behind = max(-dot(view_dir, environment_primary_direction()), 0.0);
  color += spot.color * soi_leaf_transmission(behind * behind * spot.thin * 1.4) *
           environment_primary_color() * environment_primary_intensity();
  color *= environment_exposure();
  color = mix(color,
              color * environment_shadow_tint(),
              directional_shadow_amount(spot.world, n, k_shadow_per_corner));
  return color + spot.color * spot.sky * local_lighting(spot.world, n);
}
