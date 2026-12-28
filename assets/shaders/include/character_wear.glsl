#include "character_roles.glsl"
#include "noise.glsl"

#ifndef SOI_CHARACTER_VARIANT
#define SOI_CHARACTER_VARIANT 0
#endif

#define SOI_CHARACTER_ANY 0
#define SOI_CHARACTER_HUMANOID 1
#define SOI_CHARACTER_HORSE 2
#define SOI_CHARACTER_WILDLIFE 3
#define SOI_CHARACTER_ELEPHANT 4

#define SOI_CHARACTER_WANTS(v) SOI_CHARACTER_VARIANT == 0 || SOI_CHARACTER_VARIANT == v

uniform sampler3D u_wear_volume;
uniform bool u_has_wear_volume;

const float k_wear_volume_cells = 32.0;

const int k_wildlife_material = 7;
const float k_wildlife_belly_y = 0.26;
const float k_wildlife_back_span = 0.40;
const float k_wildlife_rim = 0.030;
const float k_wildlife_shadow_floor = 0.42;
const float k_wildlife_coat_saturation = 0.58;

const float k_elephant_height_local = 1.75;
const float k_elephant_rim_cancel = 0.78;
const float k_elephant_shadow_floor = 0.50;
const float k_elephant_sun_rim_scale = 0.30;
const float k_elephant_diffuse_wrap = 0.32;
const float k_elephant_belly_shade = 0.22;
const float k_elephant_highlight_knee = 0.72;
const float k_elephant_hide_saturation = 0.70;

vec4 soi_wear_bands(vec3 lattice) {
  return texture(u_wear_volume, lattice / k_wear_volume_cells);
}

float soi_wear_hash(vec3 lattice, float salt) {
  return soi_hash13_a1b3c9(floor(lattice) + salt);
}

vec4 soi_wear_fetch(vec3 lattice, vec4 salts) {
  if (u_has_wear_volume) {
    return soi_wear_bands(lattice);
  }
  return vec4(soi_wear_hash(lattice, salts.x),
              soi_wear_hash(lattice, salts.y),
              soi_wear_hash(lattice, salts.z),
              soi_wear_hash(lattice, salts.w));
}

#if SOI_CHARACTER_WANTS(SOI_CHARACTER_WILDLIFE)

float wildlife_white_coat_weight(vec3 base) {
  float chroma = max(max(base.r, base.g), base.b) - min(min(base.r, base.g), base.b);

  return 1.0 - smoothstep(0.025, 0.09, chroma);
}

vec3 apply_wildlife_coat(vec3 base, vec3 pos_local) {
  vec3 coat_pos = abs(pos_local);
  vec4 bands =
      soi_wear_fetch(coat_pos * vec3(7.0, 11.0, 9.0), vec4(3.0, 11.0, 5.0, 7.0));
  float macro = bands.x;
  float micro =
      soi_wear_fetch(coat_pos.zxy * vec3(23.0, 19.0, 29.0), vec4(11.0, 3.0, 5.0, 7.0))
          .y;
  float back =
      clamp((pos_local.y - k_wildlife_belly_y) / k_wildlife_back_span, 0.0, 1.0);
  vec3 coat = base * (0.94 + macro * 0.09);
  vec3 belly_tint =
      mix(vec3(0.68, 0.64, 0.60), vec3(0.64), wildlife_white_coat_weight(base));
  coat = mix(coat * belly_tint, coat, back);
  coat = mix(coat, min(coat * 1.10, vec3(1.0)), back * back * 0.55 + micro * 0.06);
  return clamp(coat, 0.0, 1.0);
}

#endif

#if SOI_CHARACTER_WANTS(SOI_CHARACTER_ELEPHANT)
// A narrow crease between two rounded folds. Fade it before it aliases.
float elephant_fold(float phase, float pixel) {
  float fold = abs(fract(phase) - 0.5);
  float groove = 1.0 - smoothstep(0.02, 0.16, fold);
  float roll = 1.0 - smoothstep(0.12, 0.32, fold);
  return (0.12 * roll - 0.40 * groove) * (1.0 - smoothstep(0.18, 0.52, pixel));
}

vec3 apply_elephant_hide(vec3 base, int color_role, vec3 pos_local) {
  if (color_role == k_elephant_role_tusk) {
    float grain =
        soi_wear_fetch(pos_local * vec3(65.0, 54.0, 8.0), vec4(71.0, 5.0, 19.0, 29.0))
            .x;
    float tip = smoothstep(0.62, 1.08, pos_local.z);
    vec3 ivory = mix(vec3(0.77, 0.68, 0.56), vec3(1.08, 1.10, 1.16), tip);
    return base * ivory * (0.96 + 0.08 * grain);
  }
  if (color_role != k_elephant_role_skin) {
    return base;
  }

  // Coordinates in the exported resting pose, centred as in shape_eyes().
  vec3 p = pos_local;
  p.x = abs(p.x - 0.0095);
  float height = clamp(p.y / k_elephant_height_local, 0.0, 1.0);
  float trunk = smoothstep(0.62, 0.78, p.z) * (1.0 - smoothstep(0.12, 0.22, p.x));
  float ear = smoothstep(0.30, 0.48, p.x) * smoothstep(0.90, 1.16, p.y);
  float legs = 1.0 - smoothstep(0.65, 0.93, p.y);
  vec4 dust = soi_wear_fetch(pos_local * 4.0, vec4(29.0, 5.0, 19.0, 43.0));
  vec4 grain = soi_wear_fetch(pos_local * 17.0, vec4(5.0, 29.0, 19.0, 43.0));

  // Narrow transverse folds on the trunk, wider ones around knees and ankles.
  float span = length(fwidth(pos_local));
  float bend = dust.x * 1.7 + grain.x * 0.48;
  float rings = elephant_fold(p.y * 32.0 - p.z * 4.0 + bend, 32.0 * span);
  float rolls = elephant_fold(p.y * 18.0 + p.z * 2.4 + bend, 18.0 * span);
  float joints = 1.0 - smoothstep(0.035, 0.19, min(abs(p.y - 0.63), abs(p.y - 0.17)));
  vec3 hide = base * (0.99 + 0.16 * (dust.y - 0.5) + 0.12 * (grain.y - 0.5));
  hide *= 1.0 + mix(rolls * legs * joints * 0.56, rings, trunk) * (0.5 + grain.z);

  // Fine, broken creases run across the broader folds. The volume follows the
  // hide continuously across the shoulder, flanks and tops of the ears.
  vec3 lattice = pos_local * vec3(69.0, 47.0, 86.0) + grain.xyz;
  vec4 fine = soi_wear_fetch(lattice, vec4(19.0, 43.0, 5.0, 29.0));
  float pore = 1.0 - smoothstep(0.0, 0.14, abs(fine.x - 0.5) + 0.2 * (fine.z - 0.5));
  float detail = 1.0 - smoothstep(0.28, 1.2, span * 54.0);
  hide *= 1.0 + detail * (0.025 - 0.09 * pore + (fine.y - 0.5) * 0.29);

  // The eye sits under a raised brow. Thin ear edges show warmer skin.
  vec3 eye = (p - vec3(0.24, 1.217, 0.64)) / vec3(0.095, 0.066, 0.09);
  float socket = length(eye);
  hide *= 0.63 + 0.37 * smoothstep(0.42, 1.36, socket);
  float brow = 1.0 - smoothstep(0.1, 0.58, abs(socket - 1.14));
  hide *= 1.0 + 0.13 * smoothstep(0.0, 0.8, eye.y) * brow;
  hide *= mix(vec3(1.0), vec3(1.12, 0.89, 0.84), ear * (0.42 + 0.58 * dust.z));
  float back = smoothstep(0.62, 1.0, height);
  float feet = 1.0 - smoothstep(0.03, 0.26, height + 0.08 * (dust.z - 0.5));
  float earth = (back * 0.52 + feet) * (0.42 + 0.58 * dust.y);
  hide *= mix(vec3(1.0), vec3(1.22, 1.04, 0.84), earth);
  hide *= 1.0 - (1.0 - smoothstep(0.24, 0.62, height)) * k_elephant_belly_shade;
  if (p.y < 0.10) {
    // Three rounded nail plates around the front of each foot.
    vec2 heel = p.z > 0.0 ? vec2(0.14, 0.13) : vec2(0.16, -0.73);
    vec2 offset = p.xz - heel;
    vec2 dir = vec2(abs(offset.x), offset.y) / max(length(offset), 0.001);
    float center = length(dir - vec2(0.0, 1.0));
    float side = length(dir - vec2(0.72, 0.69));
    float across = min(center, side) / 0.35;
    float edge = length(vec2(across, (p.y - 0.012) / 0.048));
    float nail = 1.0 - smoothstep(0.78, 1.04, edge);
    hide *= mix(vec3(1.0), vec3(1.58, 1.48, 1.32), nail);
  }
  return clamp(hide, 0.0, 1.0);
}

#endif

vec3 apply_wear(vec3 base, int material_id, int color_role, vec3 pos_local, vec4 wear) {
#if SOI_CHARACTER_WANTS(SOI_CHARACTER_WILDLIFE)
  if (material_id == k_wildlife_material) {
    return apply_wildlife_coat(base, pos_local);
  }
#endif
#if SOI_CHARACTER_WANTS(SOI_CHARACTER_ELEPHANT)
  if (material_id == k_elephant_material) {
    return apply_elephant_hide(base, color_role, pos_local);
  }
#endif
#if SOI_CHARACTER_WANTS(SOI_CHARACTER_HORSE)
  bool horse_material = material_id == 6;
  bool horse_hoof = color_role == 4;
  bool horse_hair = color_role == 5 || color_role == 6;
  bool horse_muzzle = color_role == 7;
  bool horse_eye = color_role == 8;
  if (horse_material && horse_eye) {
    return base;
  }
  if (horse_material && horse_hoof) {
    vec3 hoof_pos = abs(pos_local) * vec3(11.0, 6.0, 13.0);
    float horn = soi_wear_fetch(hoof_pos, vec4(5.0, 7.0, 13.0, 31.0)).x;
    float band = 0.5 + 0.5 * sin(pos_local.y * 24.0 + pos_local.z * 7.0);
    vec3 hoof = base * (0.92 + horn * 0.06);
    hoof += vec3(0.01) * band * 0.14;
    return clamp(hoof, 0.0, 1.0);
  }
  if (horse_material) {
    vec3 coat_pos = abs(pos_local);
    float macro =
        soi_wear_fetch(coat_pos * vec3(5.0, 9.0, 7.0), vec4(7.0, 13.0, 31.0, 5.0)).x;
    vec4 fine_bands = soi_wear_fetch(coat_pos.yzx * vec3(21.0, 17.0, 23.0),
                                     vec4(13.0, 31.0, 7.0, 5.0));
    float micro = fine_bands.y;
    float stray = fine_bands.z;
    float streak =
        0.5 + 0.5 * sin(pos_local.z * 34.0 + pos_local.y * 18.0 + macro * 6.2831);
    float dorsal = clamp(pos_local.y * 0.9 + 0.55, 0.0, 1.0);
    vec3 fur = base;
    if (horse_hair) {
      float strand = 0.70 + 0.30 * streak;
      fur *= 0.90 + strand * 0.16;
      fur = mix(fur, fur * vec3(0.80, 0.74, 0.68), stray * 0.10);
      fur = mix(fur, min(fur * 1.10, vec3(1.0)), dorsal * 0.10);
    } else if (horse_muzzle) {
      float soft = 0.88 + macro * 0.10;
      fur *= soft;
      fur = mix(fur, fur * vec3(0.72, 0.66, 0.62), (1.0 - dorsal) * 0.18);
    } else {
      float underside = clamp((-pos_local.y + 0.10) * 0.8, 0.0, 1.0);
      fur *= 0.92 + macro * 0.10 - underside * 0.06;
      fur = mix(fur, min(fur * 1.08, vec3(1.0)), dorsal * 0.12 + micro * 0.05);
      fur = mix(fur, fur * vec3(0.82, 0.80, 0.78), streak * 0.04);
    }
    return clamp(fur, 0.0, 1.0);
  }
#endif

#if SOI_CHARACTER_WANTS(SOI_CHARACTER_HUMANOID)
  float wear_amount = clamp(wear.x * 1.35, 0.0, 1.0);
  float grime_amount = clamp(wear.y * 1.35, 0.0, 1.0);
  float blood_amount = clamp(wear.z * 1.75, 0.0, 1.0);
  float seed = wear.w + float(material_id) * 0.173;

  vec3 abs_pos = abs(pos_local);
  vec3 mask_p = abs_pos * (2.8 + float(material_id & 3)) + vec3(seed * 13.0);

  vec4 coarse_bands = soi_wear_fetch(mask_p * 2.0, vec4(3.0, 41.0, 17.0, 59.0));
  vec4 blotch_bands = soi_wear_fetch(mask_p * 4.5, vec4(0.0, 29.0, 23.0, 59.0));
  float macro = coarse_bands.x;
  float shade_variation = 0.78 + 0.42 * coarse_bands.y;
  float micro = soi_wear_fetch(mask_p * 9.0, vec4(17.0, 3.0, 41.0, 59.0)).x;
  float blotch = blotch_bands.x;
  float streak = 0.5 + 0.5 * sin(mask_p.y * 8.0 + seed * 19.0 + mask_p.z * 6.0);
  float edge_mask =
      smoothstep(0.18, 0.95, max(abs_pos.x, max(abs_pos.y * 0.75, abs_pos.z)));
  float grime_mask =
      smoothstep(0.18, 0.88, macro * 0.45 + blotch * 0.30 + streak * 0.25);
  float wear_mask =
      max(edge_mask * 0.75, smoothstep(0.34, 0.86, blotch * 0.55 + micro * 0.45));
  float fade_mask = smoothstep(0.28, 0.82, blotch_bands.y);
  float blood_mask = smoothstep(0.66, 0.94, blotch_bands.z);

  float max_component = max(base.r, max(base.g, base.b));
  float min_component = min(base.r, min(base.g, base.b));
  float saturation = max_component - min_component;
  float brightness = (base.r + base.g + base.b) / 3.0;
  float metal_like = max(float(material_id == 2 || material_id == 6),
                         smoothstep(0.18, 0.58, max_component) *
                             (1.0 - smoothstep(0.08, 0.30, saturation)));
  float leather_like =
      max(float(material_id == 1 || material_id == 3 || material_id == 4),
          (1.0 - metal_like) * smoothstep(0.08, 0.32, saturation) *
              smoothstep(0.18, 0.72, base.r));
  float cloth_like = clamp(1.0 - metal_like * 0.8, 0.0, 1.0);

  if (material_id == 0 && color_role > 0) {
    metal_like = float(color_role == 6);
    leather_like = float(color_role == 3 || color_role == 4);
    cloth_like = float(color_role == 1 || color_role == 7);
  }
  if (color_role == 2) {
    wear_amount *= 0.45;
    grime_amount *= 0.18;
    blood_amount *= 0.08;
  }

  vec3 worn = base;
  vec3 grayscale = vec3(brightness);
  worn *= mix(1.0, shade_variation, 0.20 * cloth_like + 0.12 * leather_like);
  worn = mix(worn,
             worn * vec3(0.62, 0.58, 0.52),
             wear_amount * fade_mask * (0.40 * cloth_like + 0.14 * leather_like));
  worn = mix(worn,
             grayscale * vec3(0.96, 0.92, 0.84),
             wear_amount * wear_mask * (0.14 + 0.32 * metal_like));
  worn *= 1.0 -
          grime_amount * grime_mask * (0.24 + 0.18 * cloth_like + 0.14 * leather_like);
  worn = mix(worn,
             worn * vec3(0.55, 0.72, 0.52),
             wear_amount * grime_mask * metal_like * 0.34);
  worn = mix(worn,
             worn * vec3(0.72, 0.56, 0.44),
             grime_amount * grime_mask * leather_like * 0.26);
  worn = mix(worn,
             min(worn * 1.22, vec3(1.0)),
             wear_amount * micro * edge_mask * metal_like * 0.14);
  if (color_role == 2) {
    float bruise_mask = smoothstep(0.74, 0.96, blotch_bands.w);
    worn = mix(worn, worn * vec3(0.82, 0.68, 0.68), wear_amount * bruise_mask * 0.22);
  }
  worn =
      mix(worn,
          vec3(0.42, 0.09, 0.07),
          blood_amount * blood_mask * (0.18 + 0.60 * cloth_like + 0.24 * leather_like));
  return clamp(worn, 0.0, 1.0);
#else
  return base;
#endif
}
