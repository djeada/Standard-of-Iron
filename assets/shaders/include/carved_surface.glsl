#include "environment_lighting.glsl"
#include "fire_surface.glsl"
#include "noise.glsl"
#include "surface_detail.glsl"

// The surfaces of everything the sculptor makes: marble and old masonry, gilding,
// roof tiles, timber, and what grows on them. The materials are numbered as in
// render/geom/sculpt/mesh.h.

const float k_carved_bronze = 1.0;
const float k_carved_iron = 2.0;
const float k_carved_flame = 3.0;
const float k_carved_masonry = 4.0;
const float k_carved_plaster = 5.0;
const float k_carved_clay = 6.0;
const float k_carved_timber = 7.0;
const float k_carved_earth = 8.0;
const float k_carved_leaf = 9.0;
const float k_carved_bone = 10.0;
const float k_carved_ashlar = 11.0;
const float k_carved_bark = 12.0;
const float k_carved_heartwood = 13.0;
const float k_carved_cast = 14.0;
const float k_carved_soul_flame = 15.0;

struct CarvedSpot {
  vec3 at;     // where it is in the model
  vec3 quarry; // the same, moved so that no two props share their veins
  vec3 world;
  vec3 normal;
  vec3 tint;
  float material;
  float crevice; // where dirt gathers
  float worn;    // where hands and rain have polished
  float shelter; // how much of the sky it sees
  float detail;  // fades the finest grain out before it can shimmer
  float age;     // 0 where somebody still sweeps, 1 for a ruin
  float grain;   // of the stuff itself, multiplies its colour
};

// The painted surface of a material. Courses and joints are drawn further below, since
// they belong to the wall and not to the stone.
SoiSurface carved_texture(SoiPlace at, SoiPlace modelled, vec3 normal, float material) {
#if SOI_SURFACE_DETAIL
  int kind = int(material + 0.5);
  if (kind == int(k_carved_timber) || kind == int(k_carved_heartwood)) {
    return soi_clothe_surface(at, modelled, normal, k_surface_timber, 0.42, 2.0);
  }
  if (kind == int(k_carved_bark)) {
    return soi_clothe_surface(at, modelled, normal, k_surface_bark, 0.40, 1.3);
  }
  if (kind == int(k_carved_earth)) {
    return soi_clothe_surface(at, modelled, normal, k_surface_earth, 0.60, 1.2);
  }
  if (kind == int(k_carved_leaf)) {
    return soi_clothe_surface(at, modelled, normal, k_surface_leaves, 0.35, 1.2);
  }
  if (kind == int(k_carved_clay)) {
    return soi_clothe_surface(at, modelled, normal, k_surface_clay, 0.40, 1.6);
  }
  if (kind == int(k_carved_bronze) || kind == int(k_carved_iron) ||
      kind == int(k_carved_cast)) {
    return soi_clothe_surface(at, modelled, normal, k_surface_bronze, 0.35, 0.8);
  }
  if (kind != int(k_carved_flame) && kind != int(k_carved_soul_flame)) {
    return soi_clothe_surface(at, modelled, normal, k_surface_plaster, 0.55, 2.2);
  }
#endif
  return soi_plain_surface(normal);
}

CarvedSpot carved_spot(vec3 at,
                       vec3 world,
                       vec3 normal,
                       vec3 tint,
                       float material,
                       float openness,
                       vec2 quarry_offset,
                       float age) {
  // Fine grain would shimmer on something far away.
  SoiPlace modelled = soi_place(at);
  float footprint = max(length(modelled.dx), length(modelled.dy));
  SoiSurface surface = carved_texture(soi_place(world), modelled, normal, material);
  return CarvedSpot(at,
                    at + vec3(quarry_offset.x, 0.0, quarry_offset.y),
                    world,
                    surface.normal,
                    tint,
                    material,
                    1.0 - smoothstep(0.16, 0.66, openness),
                    smoothstep(0.79, 0.95, openness),
                    smoothstep(0.0, 0.80, openness),
                    1.0 - smoothstep(0.004, 0.020, footprint),
                    age,
                    surface.tone * soi_surface_cavity(surface, 0.40));
}

bool carved_is(CarvedSpot spot, float material) {
  return abs(spot.material - material) < 0.5;
}

bool carved_burns(CarvedSpot spot) {
  return carved_is(spot, k_carved_flame) || carved_is(spot, k_carved_soul_flame);
}

// Noise on the surface of the block, whichever way that surface looks.
float carved_noise(CarvedSpot spot, float frequency, float shift) {
  vec3 p = spot.quarry * frequency;
  vec2 across = abs(spot.normal.y) > 0.72 ? p.xz : vec2(p.x + p.z, p.y);
  return soi_noise21_b0e82b(across + vec2(shift));
}

// Everything that settles on stone in the open: rain tears, dirt, lichen, moss.
vec3 carved_weather(CarvedSpot spot, vec3 stone) {
  float upright = 1.0 - smoothstep(0.30, 0.78, abs(spot.normal.y));
  float bearing = spot.at.x * 17.0 + spot.at.z * 14.0;
  float tears = soi_noise21_b0e82b(vec2(bearing, spot.at.y * 0.9));
  stone = mix(stone,
              stone * vec3(0.74, 0.755, 0.735),
              upright * smoothstep(0.58 - 0.12 * spot.age, 0.90, tears) *
                  (0.42 + 0.30 * spot.age));

  // Dirt and dark crust collect where neither rain nor hands reach.
  stone = mix(stone, stone * vec3(0.46, 0.405, 0.335), spot.crevice * 0.86);
  stone *= 1.0 + 0.075 * spot.worn;

  // Lichen on what faces the sky: a grey bloom, and gold rosettes on old stone.
  float sky_side = smoothstep(0.55, 0.95, spot.normal.y);
  float patches = soi_noise21_b0e82b(spot.world.xz * 5.1 + vec2(spot.at.y * 2.7));
  stone = mix(stone,
              stone * vec3(0.80, 0.82, 0.70),
              sky_side * smoothstep(0.45, 0.80, patches) * 0.60);
  float rosettes = carved_noise(spot, 9.5, 3.7);
  stone = mix(stone,
              vec3(0.56, 0.47, 0.25) * (0.60 + 0.40 * patches),
              spot.age * smoothstep(0.72, 0.84, rosettes) * spot.shelter * 0.42);

  // Moss creeps up from the ground and sits on the ledges of a ruin.
  float moss_field =
      soi_noise21_b0e82b(spot.world.xz * 3.3 + vec2(spot.at.y * 4.1, spot.at.x * 2.7));
  float reach = 1.0 - smoothstep(0.02, 0.16 + moss_field * 0.34, spot.at.y);
  reach = max(reach, spot.age * sky_side * (0.35 + 0.65 * spot.crevice));
  float moss = reach * smoothstep(0.34, 0.68, moss_field + sky_side * 0.16);
  float grain = carved_noise(spot, 34.0, 0.0);
  stone = mix(stone, vec3(0.215, 0.285, 0.125) * mix(0.75, 1.15, grain), moss * 0.72);
  float splash = 1.0 - smoothstep(0.0, 0.30, spot.at.y);
  return stone * mix(1.0, 0.84, splash);
}

vec3 carved_marble(CarvedSpot spot) {
  float mottle = carved_noise(spot, 5.5, 0.0);
  float grain = carved_noise(spot, 34.0, 0.0);
  vec3 stone = spot.tint;
  stone *= mix(0.915, 1.050, mottle);
  stone *= mix(1.0, mix(0.972, 1.028, grain), spot.detail);

  // One family of soft grey veins runs through the whole block.
  vec2 drift = vec2(spot.quarry.x * 1.9 + spot.at.y * 1.3,
                    spot.quarry.z * 1.9 - spot.at.y * 0.9);
  float field =
      soi_noise21_b0e82b(drift) * 0.66 + soi_noise21_b0e82b(drift * 2.7) * 0.34;
  float vein = 1.0 - smoothstep(0.0, 0.050, abs(field - 0.5));
  stone = mix(stone, stone * vec3(0.83, 0.84, 0.87), vein * 0.42);

  // Centuries of sun turn it to honey in some places and to ash in others.
  float broad = carved_noise(spot, 1.7, 9.1);
  stone *= mix(
      vec3(1.0), mix(vec3(0.74, 0.735, 0.72), vec3(1.06, 0.99, 0.86), broad), spot.age);
  float pits = smoothstep(0.62, 0.86, carved_noise(spot, 21.0, 0.0));
  stone *= 1.0 - 0.20 * pits * spot.age * mix(0.35, 1.0, spot.detail);
  return carved_weather(spot, stone);
}

// The plane of the wall a spot belongs to: along it, and up.
vec2 carved_wall(CarvedSpot spot) {
  vec3 side = abs(spot.normal);
  return side.y > 0.70 ? spot.at.xz : (side.x > side.z ? spot.at.zy : spot.at.xy);
}

// Dressed blocks laid without mortar.
vec3 carved_ashlar(CarvedSpot spot) {
  vec2 wall = carved_wall(spot);
  const vec2 k_block = vec2(0.300, 0.162);
  float course = floor(wall.y / k_block.y);
  vec2 place = vec2(wall.x / k_block.x + 0.5 * mod(course, 2.0) +
                        0.16 * soi_hash_f8bd2f(vec2(course, 9.0)),
                    wall.y / k_block.y);
  vec2 inset = (0.5 - abs(fract(place) - 0.5)) * k_block;
  // Chipped arrises: the joint is not equally wide everywhere.
  float chip = carved_noise(spot, 19.0, 2.0);
  float blur = max(fwidth(wall.x), fwidth(wall.y));
  float joint = 1.0 - smoothstep(0.001 + 0.004 * chip,
                                 0.005 + 0.008 * chip + blur,
                                 min(inset.x, inset.y));
  joint *= 1.0 - smoothstep(0.020, 0.060, blur);
  float tone = soi_hash_f8bd2f(vec2(floor(place.x) * 1.7 + 3.0, course * 2.3));
  vec3 stone = carved_marble(spot) * mix(0.84, 1.05, tone);
  return stone * mix(vec3(1.0), vec3(0.50, 0.45, 0.385), joint * 0.72);
}

// Where the joint above a course, or beside a stone, wanders to.
float carved_joint_at(float index, float seed) {
  return index + (soi_hash_f8bd2f(vec2(index, seed)) - 0.5) * 0.44;
}

// Fieldstones in rough courses, with the mortar long washed out.
vec3 carved_masonry(CarvedSpot spot) {
  vec2 wall = carved_wall(spot);
  wall += 0.016 * (vec2(soi_noise21_b0e82b(wall * 15.0),
                        soi_noise21_b0e82b(wall * 15.0 + vec2(7.3))) -
                   0.5);
  const float k_course = 0.092;
  float height = wall.y / k_course;
  float course = floor(height);
  course -= height < carved_joint_at(course, 3.0) ? 1.0 : 0.0;
  course += height > carved_joint_at(course + 1.0, 3.0) ? 1.0 : 0.0;
  float below = (height - carved_joint_at(course, 3.0)) * k_course;
  float above = (carved_joint_at(course + 1.0, 3.0) - height) * k_course;

  float width = mix(0.100, 0.205, soi_hash_f8bd2f(vec2(course, 11.0)));
  float along = wall.x / width + soi_hash_f8bd2f(vec2(course, 5.0));
  float stone_id = floor(along);
  float seed = course * 1.37 + 20.0;
  stone_id -= along < carved_joint_at(stone_id, seed) ? 1.0 : 0.0;
  stone_id += along > carved_joint_at(stone_id + 1.0, seed) ? 1.0 : 0.0;
  float left = (along - carved_joint_at(stone_id, seed)) * width;
  float right = (carved_joint_at(stone_id + 1.0, seed) - along) * width;

  // The corners of a fieldstone are round, so the joints open where they meet.
  const float k_round = 0.024;
  vec2 inset = vec2(min(left, right), min(below, above));
  float edge = length(max(vec2(k_round) - inset, vec2(0.0)));
  float blur = max(fwidth(wall.x), fwidth(wall.y));
  float joint = smoothstep(k_round * 0.62 - blur, k_round + blur, edge) *
                (1.0 - smoothstep(0.018, 0.055, blur));

  float tone = soi_hash_f8bd2f(vec2(stone_id * 1.7, course * 2.3 + 0.5));
  float hue = soi_hash_f8bd2f(vec2(stone_id * 3.1 + 4.0, course * 1.3));
  vec3 stone = spot.tint * mix(vec3(0.60, 0.575, 0.535), vec3(1.02, 0.97, 0.87), tone);
  stone *= mix(vec3(0.95, 0.99, 1.03), vec3(1.06, 0.98, 0.86), hue);
  stone *= mix(0.86, 1.09, carved_noise(spot, 13.0, 0.0));
  // Each stone bulges a little: its upper edge takes the light.
  stone *= 1.0 + 0.16 *
                     (smoothstep(0.0, 0.034, below) - smoothstep(0.0, 0.030, above)) *
                     (1.0 - smoothstep(0.014, 0.055, blur)) * spot.detail;
  stone = carved_weather(spot, stone);
  return stone * mix(vec3(1.0), vec3(0.50, 0.455, 0.40), joint * 0.80);
}

// Limewash over the masonry: red below the chair rail, cream above. It has come
// away from the ground up, and from the end of the house that fell.
vec3 carved_plaster(CarvedSpot spot) {
  vec3 bare = carved_masonry(spot);
  float hold =
      0.62 * carved_noise(spot, 3.3, 4.0) + 0.38 * carved_noise(spot, 10.0, 1.0);
  hold += 0.16 * smoothstep(0.30, 1.05, spot.at.y) -
          0.13 * (1.0 - smoothstep(0.10, 0.32, spot.at.y));
  hold -= 0.15 * smoothstep(-0.45, 0.65, spot.at.x);
  hold -= smoothstep(0.35, 0.70, abs(spot.normal.y));
  float blur = max(fwidth(hold), 0.006);
  float kept = smoothstep(0.535 - blur, 0.535 + blur, hold);
  // It is a finger thick, so its broken edge throws a small shadow.
  bare *= 1.0 - 0.34 * smoothstep(0.485, 0.530, hold) * (1.0 - kept);

  float fade = carved_noise(spot, 4.3, 0.0);
  float dado = 1.0 - smoothstep(0.455, 0.462, spot.at.y);
  float line =
      smoothstep(0.462, 0.468, spot.at.y) * (1.0 - smoothstep(0.484, 0.490, spot.at.y));
  vec3 paint = mix(vec3(0.80, 0.735, 0.615),
                   vec3(0.50, 0.200, 0.140),
                   dado * mix(0.90, 0.50, smoothstep(0.42, 0.80, fade)));
  paint = mix(paint, vec3(0.26, 0.17, 0.13), line * 0.75);
  paint *= mix(0.88, 1.05, carved_noise(spot, 17.0, 0.0));
  return mix(bare, carved_weather(spot, paint), kept);
}

vec3 carved_clay(CarvedSpot spot) {
  float firing = carved_noise(spot, 8.5, 6.0);
  vec3 clay = mix(vec3(0.400, 0.210, 0.140), vec3(0.655, 0.375, 0.240), firing);
  clay *= mix(0.84, 1.10, carved_noise(spot, 23.0, 0.0));
  clay = mix(clay, clay * vec3(0.40, 0.36, 0.34), spot.crevice * 0.90);
  float sky_side = smoothstep(0.35, 0.90, spot.normal.y);
  float bloom = carved_noise(spot, 6.1, 5.0);
  clay = mix(
      clay, vec3(0.37, 0.36, 0.25), sky_side * smoothstep(0.52, 0.80, bloom) * 0.60);
  return clay * (1.0 + 0.10 * spot.worn);
}

vec3 carved_timber(CarvedSpot spot) {
  float grain = soi_noise21_b0e82b(
      vec2(spot.quarry.x * 7.0 + spot.quarry.z * 7.0, spot.at.y * 7.0) +
      spot.quarry.zx * vec2(24.0, 5.0));
  vec3 wood = mix(vec3(0.235, 0.185, 0.140), vec3(0.500, 0.430, 0.345), grain);
  // Sun and rain silver the upper side.
  wood = mix(wood,
             vec3(0.545, 0.525, 0.480) * mix(0.70, 1.05, grain),
             smoothstep(0.1, 0.9, spot.normal.y) * 0.62);
  return mix(wood, wood * vec3(0.36, 0.31, 0.27), spot.crevice * 0.90);
}

// Wood grain that runs along x, the way a felled trunk lies.
float carved_grain(CarvedSpot spot, float frequency) {
  float bearing = spot.at.y + spot.at.z * 1.3 + 0.05 * sin(spot.quarry.x * 5.0);
  return soi_noise21_b0e82b(vec2(spot.quarry.x * 3.2, bearing * frequency));
}

vec3 carved_bark(CarvedSpot spot) {
  float ridge = carved_grain(spot, 30.0);
  vec3 bark = mix(vec3(0.130, 0.090, 0.060), vec3(0.350, 0.255, 0.172), ridge);
  bark *= mix(0.80, 1.18, carved_noise(spot, 3.1, 2.0)) *
          (0.45 + 1.7 * dot(spot.tint, vec3(0.333)));
  bark = mix(bark, bark * vec3(0.30, 0.26, 0.23), spot.crevice * 0.92);
  bark *= 1.0 + 0.22 * spot.worn;
  float sky_side = smoothstep(0.30, 0.90, spot.normal.y);
  float growth =
      0.65 * carved_noise(spot, 5.2, 7.0) + 0.35 * carved_noise(spot, 15.0, 3.0);
  float moss =
      smoothstep(0.50, 0.66, growth + 0.14 * sky_side) * mix(0.05, 1.0, sky_side);
  bark = mix(bark, vec3(0.200, 0.262, 0.098) * mix(0.70, 1.25, ridge), moss * 0.82);
  return bark;
}

vec3 carved_heartwood(CarvedSpot spot) {
  float fine = smoothstep(0.22, 0.78, carved_grain(spot, 44.0));
  float broad = smoothstep(0.25, 0.75, carved_grain(spot, 13.0));
  vec3 wood = mix(vec3(0.215, 0.168, 0.122),
                  vec3(0.525, 0.455, 0.352),
                  0.25 + 0.42 * broad + 0.33 * mix(0.5, fine, spot.detail));
  // It splits along the grain as it dries.
  float check = smoothstep(0.66, 0.76, carved_grain(spot, 25.0));
  wood = mix(wood, wood * 0.40, check * 0.72);
  return mix(wood, wood * vec3(0.22, 0.17, 0.14), spot.crevice * 0.95);
}

vec3 carved_earth(CarvedSpot spot) {
  float clods = carved_noise(spot, 19.0, 0.0);
  vec3 soil = mix(vec3(0.175, 0.128, 0.086), vec3(0.355, 0.270, 0.180), clods);
  float grass = carved_noise(spot, 8.0, 2.0);
  float edge = 1.0 - smoothstep(0.015, 0.085, spot.at.y);
  soil = mix(soil,
             vec3(0.235, 0.300, 0.120) * mix(0.7, 1.2, clods),
             max(edge, smoothstep(0.62, 0.80, grass)) * 0.75);
  return mix(soil, soil * 0.42, spot.crevice * 0.80);
}

vec3 carved_leaf(CarvedSpot spot) {
  float leaf = carved_noise(spot, 24.0, 0.0);
  float drift = carved_noise(spot, 4.0, 1.0);
  vec3 green = mix(vec3(0.115, 0.155, 0.068), vec3(0.270, 0.340, 0.140), leaf);
  green = mix(green, vec3(0.340, 0.185, 0.085), smoothstep(0.72, 0.90, drift) * 0.55);
  return mix(green, green * 0.52, spot.crevice * 0.80) * (1.0 + 0.25 * spot.worn);
}

vec3 carved_surface_albedo(CarvedSpot spot) {
  if (carved_is(spot, k_carved_ashlar)) {
    return carved_ashlar(spot);
  }
  if (carved_is(spot, k_carved_masonry)) {
    return carved_masonry(spot);
  }
  if (carved_is(spot, k_carved_plaster)) {
    return carved_plaster(spot);
  }
  if (carved_is(spot, k_carved_clay)) {
    return carved_clay(spot);
  }
  if (carved_is(spot, k_carved_timber)) {
    return carved_timber(spot);
  }
  if (carved_is(spot, k_carved_bark)) {
    return carved_bark(spot);
  }
  if (carved_is(spot, k_carved_heartwood)) {
    return carved_heartwood(spot);
  }
  if (carved_is(spot, k_carved_earth)) {
    return carved_earth(spot);
  }
  if (carved_is(spot, k_carved_leaf)) {
    return carved_leaf(spot);
  }
  if (carved_is(spot, k_carved_bone)) {
    return mix(vec3(0.80, 0.74, 0.60), vec3(0.34, 0.27, 0.19), spot.crevice * 0.85);
  }
  return carved_marble(spot);
}

// The lamps are lit at dusk. What sits in a hood opens its eyes with them: it glows
// from the depths, where a lamp burns in the open. Returns black by day.
vec3 carved_flame(CarvedSpot spot, float facing) {
  float awake = environment_darkness_amount();
  float breath = 0.86 + 0.14 * sin(environment_cloud_time() * 5.3 + spot.quarry.x);
  float clock = environment_cloud_time() * 2.1 + spot.quarry.x * 3.0;
  float licks =
      soi_fbm_23e5ab(vec2(spot.quarry.x * 21.0, spot.quarry.y * 17.0 - clock));
  float heat = mix(0.42, 0.50 + 0.36 * facing, spot.shelter * spot.shelter);
  float soul = carved_is(spot, k_carved_soul_flame) ? 1.0 : 0.0;
  return fire_ramp(heat + 0.26 * (licks - 0.5), soul) * smoothstep(0.03, 0.30, awake) *
         breath;
}

// The light of the open sky. Marble in the shade stays stone-coloured; the full tint
// turned every statue the blue of a legionary's shield, and iron bluer still.
vec3 carved_ambient(vec3 normal) {
  vec3 ambient = environment_ambient_light(normal);
  vec3 grey = vec3(dot(ambient, vec3(0.2126, 0.7152, 0.0722))) * vec3(1.03, 1.0, 0.95);
  return mix(grey, ambient, 0.35);
}

// Old gilding is bright where it is handled, brown in the hollows and green where
// the rain drips. A bronze statue was never gilded, and iron goes dark and rusts.
vec3 carved_metal(CarvedSpot spot, vec3 key, vec3 V, vec3 H, out vec3 albedo) {
  bool iron = carved_is(spot, k_carved_iron);
  bool patinated = carved_is(spot, k_carved_cast);
  float drips =
      soi_noise21_b0e82b(vec2((spot.quarry.x + spot.quarry.z) * 21.0, spot.at.y * 2.6));
  float patina =
      smoothstep(0.42, 1.0, spot.crevice * 0.74 + smoothstep(0.50, 0.95, drips) * 0.50);
  patina *= 1.0 - spot.worn * 0.85 * (1.0 - 0.55 * spot.age);
  patina = max(patina, spot.age * (0.30 + 0.40 * smoothstep(0.35, 0.75, drips)));
  albedo = iron ? mix(vec3(0.205, 0.205, 0.210), vec3(0.40, 0.40, 0.405), spot.worn)
                : mix(vec3(0.60, 0.415, 0.180), vec3(0.88, 0.67, 0.33), spot.worn);
  if (patinated) {
    float sky_side = smoothstep(0.10, 0.90, spot.normal.y);
    albedo = mix(vec3(0.250, 0.158, 0.082), vec3(0.560, 0.372, 0.190), spot.worn);
    patina =
        max(patina, 0.16 + 0.44 * smoothstep(0.42, 0.78, drips) + 0.20 * sky_side) *
        (1.0 - 0.60 * spot.worn);
  }
  albedo = mix(albedo, albedo * vec3(0.34, 0.30, 0.27), spot.crevice * 0.80);
  albedo *= spot.grain;
  albedo = mix(albedo,
               iron ? vec3(0.235, 0.130, 0.070) : vec3(0.245, 0.330, 0.245),
               patina * (iron ? 0.80 : 0.62));
  vec3 sky = environment_sky_color();
  vec3 sun = environment_primary_color() * environment_primary_intensity();
  vec3 R = reflect(-V, spot.normal);
  vec3 grey_sky = vec3(dot(sky, vec3(0.2126, 0.7152, 0.0722)));
  vec3 surroundings = mix(environment_ground_bounce_color() * 0.55,
                          mix(sky, grey_sky, 0.75) * 1.15,
                          smoothstep(-0.25, 0.55, R.y));
  float shine =
      (1.0 - patina * 0.8) * mix(0.30, 1.0, spot.shelter) * (iron ? 0.62 : 1.0);
  vec3 color = albedo * mix(0.42, 1.0, spot.shelter) *
               (carved_ambient(spot.normal) * 0.85 + key * 0.72);
  color += albedo * surroundings * shine * 0.85;
  color *= environment_exposure();
  return color + sun * albedo * pow(max(dot(spot.normal, H), 0.0), 34.0) * shine * 1.15;
}

// The lit colour of a spot, before shadows and lamps. `key` is soi_key_light().
vec3 carved_light(CarvedSpot spot, vec3 key, vec3 L, vec3 V, out vec3 albedo) {
  vec3 N = spot.normal;
  vec3 H = soi_specular_half(L, V);
  if (carved_is(spot, k_carved_bronze) || carved_is(spot, k_carved_iron) ||
      carved_is(spot, k_carved_cast)) {
    return carved_metal(spot, key, V, H, albedo);
  }
  albedo = carved_surface_albedo(spot) * spot.grain;
  vec3 sky = environment_sky_color();
  vec3 sun = environment_primary_color() * environment_primary_intensity();
  vec3 ambient = carved_ambient(N);
  // Light that has soaked into the surface softens the edge of the shadow.
  float soaked = pow(clamp(dot(N, L) * 0.35 + 0.65, 0.0, 1.0), 2.2);
  vec3 illumination =
      ambient * 1.10 * mix(0.34, 1.0, spot.shelter) * environment_exposure() +
      key * 0.90 * mix(0.62, 1.0, spot.shelter) * environment_exposure() +
      sun * vec3(1.0, 0.93, 0.84) * soaked * 0.20 * spot.shelter;
  vec3 color = albedo * illumination;
  float polish = 0.040 * (1.0 - 0.7 * spot.age) * (1.0 + environment_wetness() * 2.2);
  color += sun * pow(max(dot(N, H), 0.0), 38.0) * polish * spot.shelter;
  color += sky * pow(1.0 - clamp(dot(N, V), 0.0, 1.0), 3.4) * 0.060 * spot.shelter;
  // White marble in full sun would burn out and lose every fold; hold it back.
  float glare = max(dot(color, vec3(0.2126, 0.7152, 0.0722)) - 0.46, 0.0);
  return color / (1.0 + glare * 0.70);
}
