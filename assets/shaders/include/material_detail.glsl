#include "cloth_frame.glsl"
#include "ground_readability.glsl"
#include "surface_detail.glsl"
uniform sampler2D u_material_detail;
uniform bool u_has_material_detail;
uniform vec3 u_camera_pos;

const int k_material_mineral = 5;
const int k_material_plant = 6;
const int k_material_metal = 1;
const int k_material_wood = 2;
const int k_material_cloth = 3;
const int k_material_leather = 4;
const int k_material_ceramic = 9;
const int k_material_water = 8;    // drawn by basin_water.glsl
const int k_material_limewash = 7; // mineral that also wears, see basic_instanced.frag

const float k_detail_cells_coarse = 4.0;
const float k_detail_cells_mid = 16.0;
const float k_detail_cells_fine = 64.0;
const float k_detail_cells_micro = 128.0;

float soi_detail_coarse(vec2 lattice) {
  return texture(u_material_detail, lattice / k_detail_cells_coarse).r;
}

float soi_detail_mid(vec2 lattice) {
  return texture(u_material_detail, lattice / k_detail_cells_mid).g;
}

float soi_detail_fine(vec2 lattice) {
  return texture(u_material_detail, lattice / k_detail_cells_fine).b;
}

float soi_detail_micro(vec2 lattice) {
  return texture(u_material_detail, lattice / k_detail_cells_micro).a;
}

vec2 soi_surface_lattice(vec3 world_pos, vec3 normal) {
  vec3 axis = abs(normal);
  if (axis.x > axis.y && axis.x > axis.z) {
    return world_pos.zy;
  }
  if (axis.y > axis.z) {
    return world_pos.xz;
  }
  return world_pos.xy;
}

vec3 soi_mineral_variation(vec3 base_color, vec2 uv, vec3 normal) {
  float broad = soi_detail_coarse(uv * 0.70) - 0.5;
  float mottle = soi_detail_mid(uv * 2.3) - 0.5;
  float grain = soi_detail_fine(uv * 8.5) - 0.5;
  float upness = max(normal.y, 0.0);
  float wallness = 1.0 - abs(normal.y);

  vec3 cool_lime = base_color * vec3(0.965, 0.985, 1.005);
  vec3 sun_worn = base_color * vec3(1.045, 0.995, 0.91);
  vec3 variation = mix(cool_lime, sun_worn, smoothstep(-0.35, 0.35, broad));
  variation *= 0.98 + broad * 0.14 + mottle * 0.11 + grain * 0.035;

  float vertical_streak =
      smoothstep(0.58, 0.86, soi_detail_mid(vec2(uv.x * 2.4, uv.y * 0.18)));
  vertical_streak *= wallness * (0.35 + 0.65 * soi_detail_coarse(uv * 0.28));
  variation =
      mix(variation, variation * vec3(0.72, 0.75, 0.71), vertical_streak * 0.24);

  float dust = upness * smoothstep(0.62, 0.92, soi_detail_coarse(uv * 0.46));
  variation = mix(variation, variation * vec3(1.04, 0.995, 0.90), dust * 0.16);
  return variation;
}

// Timber out of doors loses its yellow to rain and sun. Paint on it does not.
vec3 soi_weathered_timber(vec3 base_color) {
  float bare = smoothstep(0.02, 0.10, base_color.r - base_color.g) *
               smoothstep(0.03, 0.12, base_color.g - base_color.b);
  float luma = dot(base_color, vec3(0.2126, 0.7152, 0.0722));
  return mix(base_color, luma * vec3(1.10, 0.99, 0.84), bare * 0.42);
}

vec3 soi_wood_variation(
    vec3 base_color, vec2 uv, vec3 normal, vec3 view_dir, float height) {
  float grain_field = soi_detail_mid(uv * 4.5);
  float grain = sin(height * 22.0 + grain_field * 3.5);
  grain *= 1.0 - smoothstep(1.0, 3.14, fwidth(height) * 22.0);
  float fine = soi_detail_micro(uv * 48.0) * 0.10;
  float knot = smoothstep(0.90, 0.96, soi_detail_mid(uv * 2.2)) * 0.16;
  float wood_noise = grain * 0.09 + (fine - 0.05) - knot;
  float view_angle = min(abs(dot(normal, view_dir)), 1.0);
  float sheen = pow(1.0 - view_angle, 4.0) * 0.085;
  return base_color * (1.0 + wood_noise + sheen);
}

const float k_grain_frame_offset = 4096.0;
const float k_grain_member_stride = 64.0;
const float k_board_width = 0.21;

bool soi_has_grain_frame(vec2 frame) {
  return frame.y > k_grain_frame_offset * 0.5;
}

bool soi_is_end_grain(vec2 frame) {
  return frame.x < -2.5 && frame.x >= -4.5;
}

float soi_wood_hash(float n) {
  return fract(sin(n * 91.3458 + 17.17) * 47453.5453);
}

float soi_line_fade(float width) {
  return 1.0 - smoothstep(0.25, 0.75, width);
}

// Column::shaft and Column::echinus store the turn in U and the height
// within each piece in V. Neither is laid up in rectangular wall blocks.
const float k_shaft_v = -16.0;
const float k_moulding_v = -32.0;

bool soi_is_shaft(vec2 frame) {
  return abs(frame.y - k_shaft_v - 0.5) < 0.6;
}

bool soi_is_column(vec2 frame) {
  return soi_is_shaft(frame) || abs(frame.y - k_moulding_v - 0.5) < 0.6;
}

SoiSurface soi_carved_stone(SoiPlace at, vec3 normal, vec2 frame) {
  SoiSurface stone = soi_lay_surface(at, normal, k_surface_plaster, 1.25, 0.38);
  stone.tone = mix(1.0, stone.tone, 0.32);
  stone.height = mix(1.0, stone.height, 0.32);
  if (soi_is_shaft(frame)) {
    float height = frame.y - k_shaft_v;
    float seat = min(height, 1.0 - height);
    // Fade the grooves as their pitch becomes subpixel. Take the footprint
    // on the unwrapped turn, before evaluating the periodic profile.
    float flute = frame.x * 20.0;
    float visible = 1.0 - smoothstep(0.18, 0.50, fwidth(flute));
    float run = visible * smoothstep(0.008, 0.045, seat);
    float phase = flute * 6.2831853;
    vec3 tangent = cross(normal, vec3(0.0, 1.0, 0.0));
    stone.normal = normalize(stone.normal - tangent * (0.25 * sin(phase) * run));
    stone.tone *= 0.965 + 0.065 * cos(phase) * run;
    stone.tone *= mix(0.81, 1.0, smoothstep(0.0, 0.065, seat));
  }
  return stone;
}

// Slanted mineral veins continue through the turned stone. Project them
// independently of the face normal so the colour meets around the shaft.
vec3 soi_column_colour(vec3 base, vec3 p) {
  vec2 bed = vec2(p.x - 0.58 * p.z, p.y + 0.35 * p.x + 0.21 * p.z);
  float cloud = soi_detail_mid(bed * vec2(2.4, 4.5)) - 0.5;
  float grain = soi_detail_fine(bed * vec2(9.0, 19.0)) - 0.5;
  float vein = soi_detail_mid(bed * vec2(1.7, 7.5) + cloud * 0.85 + grain * 0.14);
  float trace = smoothstep(0.63, 0.9, vein);
  return base * mix(vec3(1.0), vec3(0.83, 0.87, 0.92), trace) *
         (1.0 + cloud * 0.11 + grain * 0.04);
}

// Where a place lies on its own timber: along the grain, then across it.
vec2 soi_timber_coord(vec2 frame) {
  float encoded = frame.y - k_grain_frame_offset;
  float timber = floor(encoded / k_grain_member_stride + 0.5);
  float across = frame.x;
  if (frame.x < -0.5) {
    across = frame.x < -4.5   ? (-5.0 - frame.x) * 0.60
             : frame.x < -2.5 ? (-3.0 - frame.x) * 0.12
                              : (-1.0 - frame.x) * 0.75;
  }
  return vec2(encoded - timber * k_grain_member_stride,
              across + soi_wood_hash(timber * 7.13) * 5.0);
}

// What a building is made of, up close.
SoiSurface soi_material_surface(SoiPlace at, vec3 normal, int material_id, vec2 frame) {
#if SOI_SURFACE_DETAIL
  if (material_id == k_material_limewash) {
    // Pores in a skim coat catch light but do not occlude it like mortar.
    SoiSurface coat = soi_lay_surface(at, normal, k_surface_plaster, 2.4, 0.80);
    coat.height = mix(1.0, coat.height, 0.48);
    coat.tone = mix(1.0, coat.tone, 0.76);
    return coat;
  }
  if (material_id == k_material_mineral) {
    if (soi_is_column(frame)) {
      return soi_carved_stone(at, normal, frame);
    }
    // Walls are laid in courses. What one walks on is worn smooth.
    float top = smoothstep(0.42, 0.58, abs(normal.y));
    if (top >= 1.0) {
      return soi_lay_surface(at, normal, k_surface_plaster, 1.3, 1.2);
    }
    SoiSurface wall = soi_lay_surface(at, normal, k_surface_ashlar, 1.9, 0.95);
    wall.height = mix(1.0, wall.height, 0.70);
    wall.tone = mix(1.0, wall.tone, 0.85);
    if (top <= 0.0) {
      return wall;
    }
    SoiSurface cap = soi_lay_surface(at, normal, k_surface_plaster, 1.3, 1.2);
    return soi_blend_surface(wall, cap, top);
  }
  if (material_id == k_material_ceramic) {
    return soi_lay_surface(at, normal, k_surface_clay, 0.8, 1.05);
  }
  if (material_id == k_material_metal) {
    return soi_lay_surface(at, normal, k_surface_bronze, 0.55, 0.9);
  }
  if (material_id == k_material_leather) {
    return soi_lay_surface(at, normal, k_surface_leather, 0.55, 1.2);
  }
  if (material_id == k_material_wood) {
    if (!soi_has_grain_frame(frame)) {
      return soi_lay_surface(at, normal, k_surface_timber, 1.0, 1.6);
    }
    // A cut carries only a radius, sometimes the same one at every vertex.
    // The rings below supply its grain. There is no lengthwise tangent here.
    if (soi_is_end_grain(frame)) {
      return soi_plain_surface(normal);
    }
    const float k_tile = 0.9;
    vec2 coord = soi_timber_coord(frame) / k_tile;
    return soi_wrap_surface(
        at, normal, coord, dFdx(coord), dFdy(coord), k_surface_timber, 1.8);
  }
  if (material_id == k_material_cloth) {
    if (!soi_is_hung_cloth(frame)) {
      return soi_lay_surface(at, normal, k_surface_wool, 0.32, 0.60);
    }
    vec2 coord = frame / 0.32;
    return soi_wrap_surface(
        at, normal, coord, dFdx(coord), dFdy(coord), k_surface_wool, 0.72);
  }
#endif
  return soi_plain_surface(normal);
}

// The share of a pixel covered by a narrow groove. Widening the groove alone
// makes the whole gate go dark as the camera backs away.
float soi_groove_coverage(float distance_to_line, float half_width, float pixel) {
  float soft = max(pixel, 0.35 * half_width);
  return smoothstep(-soft, soft, half_width - distance_to_line) -
         smoothstep(-soft, soft, -half_width - distance_to_line);
}

vec2 soi_board_seeds(float timber, float board) {
  return vec2(soi_wood_hash(timber * 7.13 + board * 3.71 + 0.5),
              soi_wood_hash(timber * 1.37 + board * 11.3 + 9.1));
}

vec3 soi_wood_grain(
    vec3 base_color, vec2 frame, vec3 normal, vec3 view_dir, float tactical) {
  float encoded = frame.y - k_grain_frame_offset;
  float timber = floor(encoded / k_grain_member_stride + 0.5);
  float along = encoded - timber * k_grain_member_stride;
  bool sawn = frame.x >= 0.0;
  bool round_side = frame.x < -0.5 && frame.x >= -2.5;
  bool end_grain = soi_is_end_grain(frame);
  bool hewn = frame.x < -4.5;

  float across = frame.x;
  if (round_side) {
    across = (-1.0 - frame.x) * 0.75;
  } else if (end_grain) {
    across = (-3.0 - frame.x) * 0.12;
  } else if (hewn) {
    across = (-5.0 - frame.x) * 0.60;
  }

  float across_width = fwidth(across);
  float radius_width = fwidth(-3.0 - frame.x);

  float board = sawn ? floor(across / k_board_width) : 0.0;
  vec2 seeds = soi_board_seeds(timber, board);
  float phase = seeds.x * 37.0;
  float micro = 1.0 - tactical * 0.6;
  float seam = 0.0;
  if (sawn) {
    // At a joint the pixel sees both planks. Blend their tones, keeping the
    // grain fixed on each one. Once a pixel spans a board use the mean tone.
    float width = max(across_width, 1e-5);
    float joint = max(1.0, floor(across / k_board_width + 0.5));
    float gap = abs(across - joint * k_board_width);
    float other = max(0.0, 0.5 - gap / width);
    float visible = 1.0 - smoothstep(0.35, 1.0, width / k_board_width);
    float neighbour = joint == board ? board - 1.0 : board + 1.0;
    seeds = mix(seeds, soi_board_seeds(timber, neighbour), other);
    seeds = mix(vec2(0.5), seeds, visible);
    micro *= soi_line_fade(width * 7.0);

    const float k_half_gap = 0.007;
    seam = mix(2.0 * k_half_gap / k_board_width,
               soi_groove_coverage(gap, k_half_gap, width),
               visible);
  }

  float luma = dot(base_color, vec3(0.299, 0.587, 0.114));
  // The sun bleaches the tops of boards to straw. Keep the end grain and
  // shaded faces close to the timber chosen by the building artist.
  vec3 weathered = vec3(luma) * vec3(1.23, 0.95, 0.68);
  vec3 warm = base_color * vec3(1.045, 0.98, 0.90);

  float chroma = max(base_color.r, max(base_color.g, base_color.b)) -
                 min(base_color.r, min(base_color.g, base_color.b));
  float weathering = (0.04 + 0.11 * seeds.y + 0.14 * max(normal.y, 0.0)) *
                     (1.0 - smoothstep(0.25, 0.36, chroma));
  vec3 tone = mix(warm, weathered, weathering) * (0.80 + 0.33 * seeds.x);

  float streak = soi_detail_mid(vec2(across * 7.0 + phase, along * 0.45)) - 0.5;
  float fibre = soi_detail_fine(vec2(across * 34.0 + phase, along * 1.6)) - 0.5;
  vec3 color = tone * (1.0 + (streak * 0.28 + fibre * 0.14) * micro);

  float grain_field =
      soi_detail_fine(vec2(across * 46.0 + streak * 5.0 + phase, along * 0.7));
  float grain_line =
      smoothstep(0.60, 0.78, grain_field) * soi_line_fade(across_width * 46.0);
  color *= 1.0 - grain_line * 0.22 * micro;

  if (sawn) {
    float figure = sin((across + streak * 0.05) * 160.0 + phase);
    float latewood =
        smoothstep(0.55, 0.95, figure) * soi_line_fade(across_width * 26.0);
    color *= 1.0 - latewood * 0.10 * micro;
  }

  if (round_side) {
    float bark_field =
        soi_detail_coarse(vec2(across * 1.6 + phase, along * 0.30 + phase)) +
        clamp(-along * 0.18, -0.15, 0.20);
    float bark = smoothstep(0.52, 0.60, bark_field);
    float furrow = soi_detail_fine(vec2(across * 22.0 + phase, along * 0.9)) - 0.5;
    vec3 bark_color =
        base_color * vec3(0.50, 0.44, 0.40) * (1.0 + furrow * 0.55 * micro);
    color = mix(color, bark_color, bark * 0.85);
  }

  float check_line = abs(fract(across * 5.5 + streak * 0.6 + seeds.x) - 0.5);
  float check_run =
      smoothstep(0.62, 0.72, soi_detail_mid(vec2(across * 3.0 + phase, along * 0.35)));
  float check = soi_groove_coverage(check_line, 0.0275, across_width * 5.5) *
                check_run * soi_line_fade(across_width * 12.0);
  color *= 1.0 - check * 0.45 * micro;

  float knot_field = soi_detail_mid(vec2(across * 2.6 + phase, along * 1.1 + phase));
  float knot = smoothstep(0.88, 0.94, knot_field);
  color = mix(color, tone * vec3(0.46, 0.36, 0.28), knot * 0.70 * micro);
  color *= 1.0 - seam * 0.55;

  if (end_grain) {
    float radius = -3.0 - frame.x;
    float ring_width = radius_width * 14.0;
    float rings = sin(radius * 44.0 + streak * 3.0) * soi_line_fade(ring_width);
    color = tone * vec3(1.16, 1.06, 0.92) * (1.0 + rings * 0.06 * micro);
    color *= 1.0 - smoothstep(0.82, 1.0, radius) * 0.25;
    color *= 1.0 - (1.0 - smoothstep(0.0, 0.10, radius)) * 0.30;
  }

  if (hewn) {
    float facet = soi_wood_hash(floor((-5.0 - frame.x) * 7.0) + timber * 5.0);
    facet = mix(0.5, facet, soi_line_fade(radius_width * 7.0));
    color = tone * vec3(1.12, 1.04, 0.92) * (0.90 + facet * 0.18) *
            (1.0 + fibre * 0.10 * micro);
  }

  float view_angle = min(abs(dot(normal, view_dir)), 1.0);
  return color * (1.0 + pow(1.0 - view_angle, 4.0) * 0.085);
}

vec3 soi_metal_variation(vec3 base_color, vec2 uv, vec3 normal, vec3 view_dir) {
  // Bronze darkens unevenly outdoors. Leave bright gilding and cool iron alone.
  float bronze = smoothstep(0.12, 0.30, base_color.r - base_color.b) *
                 (1.0 - smoothstep(0.66, 0.92, base_color.r));
  float age = smoothstep(0.44, 0.90, soi_detail_mid(uv * 0.85));
  vec3 patina =
      mix(base_color * vec3(0.84, 0.76, 0.74), vec3(0.15, 0.25, 0.21), age * 0.34);
  base_color = mix(base_color, patina, bronze);
  float metal_noise = (soi_detail_fine(uv * 9.0) - 0.5) * 0.018;
  float view_angle = min(abs(dot(normal, view_dir)), 1.0);
  float fresnel = pow(1.0 - view_angle, 2.0) * 0.10;
  vec3 metal_tint = mix(base_color, sqrt(max(base_color, vec3(0.0))), 0.35);
  return base_color + metal_tint * (metal_noise + fresnel);
}

vec3 soi_cloth_variation(
    vec3 base_color, vec2 uv, vec3 normal, vec3 view_dir, vec3 world_pos) {
  float weave_visibility =
      1.0 -
      smoothstep(0.25, 0.75, max(fwidth(world_pos.x), fwidth(world_pos.z)) * 55.0);
  float weave_pattern =
      sin(world_pos.x * 55.0) * sin(world_pos.z * 55.0) * 0.018 * weave_visibility;
  float cloth_noise = soi_detail_mid(uv * 2.5) * 0.10 - 0.05;
  float view_angle = min(abs(dot(normal, view_dir)), 1.0);
  float sheen = pow(1.0 - view_angle, 3.0) * 0.045;
  return base_color * (1.0 + cloth_noise + weave_pattern + sheen);
}

float soi_cloth_band(float at, float from, float to, float width) {
  // Once both edges share a pixel their coverages cancel at a distance.
  return smoothstep(from - width, from + width, at) -
         smoothstep(to - width, to + width, at);
}

// Wool and linen off an upright loom: breadths sewn side by side, a border of narrow
// bands above the hem, threads of uneven thickness, faded where the sun lies on it,
// soiled below and mended.
vec3 soi_woven_cloth(vec3 dye, vec2 frame) {
  bool dyed = frame.y > 0.5 * (k_cloth_undyed + k_cloth_dyed);
  float along = frame.y - (dyed ? k_cloth_dyed : k_cloth_undyed);
  float across = frame.x;
  float pixel = max(fwidth(across), fwidth(along));

  // Madder, woad and weld are never as bright as paint.
  float luma = dot(dye, vec3(0.299, 0.587, 0.114));
  dye = mix(vec3(luma), dye, 0.76) * vec3(0.86, 0.79, 0.70);
  const vec3 k_wool = vec3(0.57, 0.445, 0.295);
  vec3 ground = dyed ? dye : k_wool;
  vec3 border = dyed ? vec3(0.74, 0.62, 0.44) : dye;

  const float k_breadth = 0.42;
  float breadth = floor(across / k_breadth + 0.5);
  float tone = soi_wood_hash(breadth * 3.7 + 1.3);
  ground *= 0.91 + 0.18 * tone;

  float hand = (soi_detail_mid(vec2(across * 1.1, along * 0.6 + tone)) - 0.5) * 0.014;
  float at = along + hand;
  float soft = max(pixel * 0.7, 0.0025);
  float bands = soi_cloth_band(at, 0.040, 0.078, soft);
  bands = max(bands, soi_cloth_band(at, 0.092, 0.101, soft));
  bands = max(bands, soi_cloth_band(at, 0.114, 0.123, soft));
  bands = max(bands, 0.85 * soi_cloth_band(at, 0.330, 0.345, soft));
  bands = max(bands, 0.85 * soi_cloth_band(at, 0.360, 0.375, soft));
  // Two lozenges to a breadth, woven between the existing pairs of stripes.
  // Keep the pattern on the moving fabric and lose it before the thin lines alias.
  float repeat_width = 0.5 * k_breadth;
  float fold = abs(fract(across / repeat_width + 0.5) - 0.5) * repeat_width;
  float diamond = abs(at - 0.225) + 0.60 * fold;
  float thread = soi_cloth_band(diamond, 0.049, 0.063, soft);
  float resolved = 1.0 - smoothstep(0.012, 0.044, pixel);
  bands = max(bands, 0.50 * thread * resolved);
  vec3 color = mix(ground, border, bands * 0.88);

  // Slubs run along the weft.
  float near = 1.0 - smoothstep(0.004, 0.030, pixel);
  float slub = soi_detail_mid(vec2(across * 1.7 + tone, along * 17.0)) - 0.5;
  color *= 1.0 + slub * 0.30 * near;
  float weave = sin(across * 520.0) * sin(along * 520.0);
  color *= 1.0 + weave * 0.07 * (1.0 - smoothstep(0.0010, 0.0035, pixel));

  float broad = soi_detail_coarse(vec2(across, along) * 0.9 + tone * 5.0) - 0.5;
  color =
      mix(color, color * vec3(1.20, 1.16, 1.08) + 0.02, smoothstep(-0.12, 0.35, broad));
  color =
      mix(color, color * vec3(0.74, 0.70, 0.64), smoothstep(0.05, 0.42, -broad) * 0.7);
  color *= mix(0.80, 1.0, smoothstep(0.0, 0.10, along + broad * 0.06));

  // A mend here and there, in whatever cloth was at hand.
  vec2 cell = vec2(across / 0.37 + 0.31, along / 0.33 + 0.17);
  vec2 id = floor(cell);
  float mend = soi_wood_hash(id.x * 7.1 + id.y * 13.3 + 2.0);
  if (mend > 0.84) {
    vec2 in_cell = abs(fract(cell) - 0.5 + (mend - 0.92) * 1.4);
    float inside = max(in_cell.x - 0.26, in_cell.y - 0.21);
    float edge = max(pixel * 2.0, 0.012);
    float patch_cover = 1.0 - smoothstep(-edge, edge, inside);
    vec3 other =
        mend > 0.92 ? color * vec3(0.76, 0.72, 0.68) : color * vec3(1.13, 1.08, 0.98);
    color = mix(color, other, patch_cover);
    float stitch = 1.0 - smoothstep(0.0, 0.030, abs(inside + 0.02));
    color *= 1.0 - 0.34 * stitch * near;
  }

  // The seam between two breadths.
  float seam = abs(fract(across / k_breadth) - 0.5) * k_breadth;
  float join = 1.0 - smoothstep(0.003, 0.009 + pixel, seam);
  float lip = soi_cloth_band(seam, 0.008, 0.016, soft);
  color *= 1.0 + near * (0.12 * lip - 0.30 * join);
  return color;
}

vec3 soi_leather_variation(vec3 base_color, vec2 uv) {
  float leather_noise = soi_detail_fine(uv * 5.5);
  float blotches = soi_detail_coarse(uv * 1.8) * 0.12 - 0.06;
  return base_color * (1.0 + leather_noise * 0.14 - 0.07 + blotches);
}

vec3 soi_ceramic_variation(
    vec3 base_color, vec2 uv, vec3 normal, vec3 view_dir, vec3 world_pos) {
  float firing = soi_detail_coarse(uv * 0.9) - 0.5;
  float mottle = soi_detail_mid(uv * 3.1) - 0.5;
  float grit = soi_detail_fine(uv * 11.0) - 0.5;
  vec3 kiln_warm = base_color * vec3(1.08, 0.97, 0.86);
  vec3 kiln_smoke = base_color * vec3(0.76, 0.73, 0.71);
  vec3 variation = mix(kiln_warm, kiln_smoke, smoothstep(0.08, 0.42, firing));
  variation *= 0.97 + mottle * 0.09 + grit * 0.05;

  float side = 1.0 - abs(normal.y);
  float ring_visibility = 1.0 - smoothstep(0.2, 0.8, fwidth(world_pos.y) * 90.0);
  float throwing_rings = sin(world_pos.y * 260.0 + mottle * 2.0);
  variation *= 1.0 + throwing_rings * 0.028 * ring_visibility * side;

  float upness = max(normal.y, 0.0);
  float dust = upness * smoothstep(0.45, 0.85, soi_detail_coarse(uv * 0.5));
  variation = mix(variation, vec3(0.70, 0.62, 0.50), dust * 0.20);

  float chip = smoothstep(0.92, 0.99, soi_detail_mid(uv * 5.3)) * side;
  variation = mix(variation, base_color * vec3(1.18, 1.05, 0.92), chip * 0.35);

  float view_angle = min(abs(dot(normal, view_dir)), 1.0);
  float burnish = pow(1.0 - view_angle, 3.0) * 0.06;
  return variation + base_color * burnish;
}

vec3 soi_material_variation(
    vec3 base_color, vec3 world_pos, vec3 normal, int material_id, vec2 grain_frame) {
  float tactical = ground_tactical_distance(length(u_camera_pos - world_pos));

  if (material_id == k_material_mineral || material_id == 0 ||
      material_id == k_material_wood || material_id == k_material_ceramic) {
    float luma = dot(base_color, vec3(0.299, 0.587, 0.114));
    float saturation = material_id == k_material_wood ? 1.18 : 1.08;
    base_color = mix(vec3(luma), base_color, mix(1.0, saturation, tactical));
  }
  if (!u_has_material_detail) {
    return base_color;
  }
  if (material_id == k_material_mineral && soi_is_column(grain_frame)) {
    return soi_column_colour(base_color, world_pos);
  }
  vec3 view_dir = normalize(u_camera_pos - world_pos);

  if (material_id == k_material_wood) {
    base_color = soi_weathered_timber(base_color);
  }

  // A grain frame identifies a timber member even on dark cedar. Inferring
  // the material from its tint used to drop the grain with distance.
  if (material_id == k_material_wood && soi_has_grain_frame(grain_frame)) {
    return clamp(
        soi_wood_grain(base_color, grain_frame, normal, view_dir, tactical), 0.0, 1.0);
  }
  if (material_id == k_material_cloth && soi_is_hung_cloth(grain_frame)) {
    return clamp(soi_woven_cloth(base_color, grain_frame), 0.0, 1.0);
  }
  vec2 uv = soi_surface_lattice(world_pos, normal) * 4.0;
  vec3 variation = base_color;
  if (material_id == k_material_mineral || material_id == 0) {
    variation = soi_mineral_variation(base_color, uv, normal);
  } else if (material_id == k_material_wood) {
    variation = soi_wood_variation(base_color, uv, normal, view_dir, world_pos.y);
  } else if (material_id == k_material_metal) {
    variation = soi_metal_variation(base_color, uv, normal, view_dir);
  } else if (material_id == k_material_cloth) {
    variation = soi_cloth_variation(base_color, uv, normal, view_dir, world_pos);
  } else if (material_id == k_material_leather) {
    variation = soi_leather_variation(base_color, uv);
  } else if (material_id == k_material_ceramic) {
    variation = soi_ceramic_variation(base_color, uv, normal, view_dir, world_pos);
  }

  variation = mix(base_color, variation, mix(1.0, 0.55, tactical));
  return clamp(variation, 0.0, 1.0);
}

struct SoiSurfaceResponse {
  float gloss;
  float strength;
  float metallic;
  float sky_reflect;
  float wet_gain;
};

SoiSurfaceResponse soi_surface_response(int material_id) {
  if (material_id == k_material_metal) {
    return SoiSurfaceResponse(52.0, 0.55, 1.0, 0.30, 0.25);
  }
  if (material_id == k_material_ceramic) {
    return SoiSurfaceResponse(30.0, 0.075, 0.0, 0.06, 1.0);
  }
  if (material_id == k_material_mineral) {
    return SoiSurfaceResponse(9.0, 0.030, 0.0, 0.02, 1.0);
  }
  if (material_id == k_material_leather) {
    return SoiSurfaceResponse(18.0, 0.065, 0.0, 0.03, 0.6);
  }
  if (material_id == k_material_wood) {
    return SoiSurfaceResponse(12.0, 0.022, 0.0, 0.015, 0.8);
  }
  return SoiSurfaceResponse(1.0, 0.0, 0.0, 0.0, 0.0);
}

// Average a narrow specular lobe over the normals covered by a pixel.
// The matching normalization below lowers the peak as the lobe broadens.
float soi_filtered_gloss(float gloss, float variance) {
  return max(1.0, gloss / (1.0 + gloss * min(variance, 0.25)));
}

vec3 soi_material_response(vec3 albedo, vec3 normal, vec3 world_pos, int material_id) {
  vec3 dx = dFdx(normal);
  vec3 dy = dFdy(normal);
  float variance = 0.25 * (dot(dx, dx) + dot(dy, dy));
  SoiSurfaceResponse response = soi_surface_response(material_id);
  float wet = environment_wetness();
  float strength = response.strength + wet * response.wet_gain * 0.10;
  if (strength <= 0.0) {
    return vec3(0.0);
  }
  vec3 view_dir = normalize(u_camera_pos - world_pos);
  vec3 light_dir = environment_primary_direction();
  vec3 half_dir = soi_specular_half(light_dir, view_dir);
  float n_dot_l = max(dot(normal, light_dir), 0.0);
  float n_dot_h = clamp(dot(normal, half_dir), 0.0, 1.0);
  float n_dot_v = clamp(dot(normal, view_dir), 0.0, 1.0);
  float fresnel = pow(1.0 - n_dot_v, 5.0);
  float gloss = mix(response.gloss, max(response.gloss, 48.0), wet * response.wet_gain);
  vec3 tint = mix(
      vec3(1.0), mix(albedo, sqrt(max(albedo, vec3(0.0))), 0.35), response.metallic);
  gloss = soi_filtered_gloss(gloss, variance);
  float normalisation = (gloss + 8.0) / 64.0;
  vec3 sun = environment_primary_color() * environment_primary_intensity();
  vec3 highlight =
      sun * tint * (pow(n_dot_h, gloss) * n_dot_l * normalisation * strength);
  vec3 reflected = reflect(-view_dir, normal);
  float sky_view = smoothstep(-0.30, 0.70, reflected.y);
  vec3 environment =
      mix(environment_ground_bounce_color() * 0.45, environment_sky_color(), sky_view) *
      environment_ambient_intensity();
  float sky_weight = response.sky_reflect * (0.25 + 0.75 * fresnel) *
                     (1.0 + wet * response.wet_gain * 0.8);
  vec3 reflection = environment * tint * sky_weight * 2.0;
  return (highlight + reflection) * environment_exposure();
}

vec3 soi_apply_damage_soot(vec3 color, vec3 world_pos, int damage_tier) {
  if (damage_tier <= 0 || !u_has_material_detail) {
    return color;
  }
  float soot_amt = float(damage_tier) * 0.32;
  vec2 soot_uv = world_pos.xz * 1.7 + world_pos.y * vec2(0.9, -0.7);
  float soot_patch = soi_detail_coarse(soot_uv) * 0.55 +
                     soi_detail_mid(soot_uv * 3.1) * 0.30 +
                     soi_detail_mid(soot_uv * 9.3) * 0.15;
  float soot_mask = smoothstep(0.30, 0.80, soot_patch) * soot_amt;
  vec3 char_color = mix(color * 0.42, vec3(0.10, 0.09, 0.08), 0.35);
  return mix(color, char_color, clamp(soot_mask, 0.0, 0.70));
}
