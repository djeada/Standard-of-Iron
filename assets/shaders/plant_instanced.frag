#version 330 core
#include "directional_shadows.glsl"
#include "environment_lighting.glsl"
#include "frame_data.glsl"
#include "lens_line.glsl"
#include "local_lighting.glsl"
#include "shrine_corruption.glsl"
#include "visibility_mask.glsl"

in vec3 v_normal;
in vec3 v_color;
in vec2 v_tex_coord;
in float v_alpha;
in float v_height;
flat in float v_seed;
flat in float v_card_seed;
flat in float v_type;
in vec3 v_tangent;
in vec3 v_bitangent;
in vec3 v_world_pos;

out vec4 frag_color;

float h11(float n) {
  return fract(sin(n) * 43758.5453123);
}

float pixel_width_uv(vec2 uv) {
  vec2 dx = dFdx(uv);
  vec2 dy = dFdy(uv);
  float w = 0.5 * (length(dx) + length(dy));
  return clamp(w, 0.00125, 0.012);
}

float segment_sdf(vec2 p, vec2 a, vec2 b, float r) {
  vec2 pa = p - a;
  vec2 ba = b - a;
  float h = clamp(dot(pa, ba) / max(dot(ba, ba), 1e-5), 0.0, 1.0);
  return length(pa - ba * h) - r;
}

float shrub_sdf(vec2 uv, float seed) {
  // Seven overlapping shoots share a woody stem. Each ellipse starts
  // on the stem, reaching upward as the stem narrows towards the crown.
  vec2 p = uv - vec2(0.5, 0.0);
  vec2 stem = vec2((h11(seed * 4.1) - 0.5) * 0.08, 0.57);
  float sdf = segment_sdf(p, vec2(0.0), stem, 0.022);
  for (int i = 0; i < 7; ++i) {
    float shoot = float(i);
    float t = shoot / 6.0;
    float side = (i % 2 == 0) ? 1.0 : -1.0;
    float rise = mix(0.17, 0.31, t);
    float spread = (0.25 + 0.12 * h11(seed * 5.7 + shoot)) * (1.0 - t * t);
    vec2 axis = vec2(spread * side, rise);
    vec2 start = stem * (0.20 + 0.80 * t);
    vec2 along = normalize(axis);
    vec2 q = p - start - 0.5 * axis;
    vec2 local = vec2(dot(q, vec2(-along.y, along.x)), dot(q, along) * 0.46);
    sdf = min(sdf, length(local) - length(axis) * 0.28);
  }
  return sdf;
}

// Keep one leaf rooted at the soil. On each card the silhouette and
// the folded veins share a centre and the same petal spacing.
vec2 rosette_point(vec2 uv) {
  return (uv - vec2(0.5, 0.30)) * vec2(0.72, 0.90);
}

float rosette_phase(vec2 p, float seed) {
  float angle = dot(p, p) > 1e-10 ? atan(p.x, -p.y) : 0.0;
  return angle * round(mix(8.0, 12.0, h11(seed * 2.7)));
}

float rosette_sdf(vec2 uv, float seed) {
  vec2 p = rosette_point(uv);
  return length(p) - (0.201 + 0.080 * cos(rosette_phase(p, seed)));
}

float blade_sdf(vec2 p, vec2 a, vec2 b, float r_base, float r_tip) {
  vec2 pa = p - a;
  vec2 ba = b - a;
  float h = clamp(dot(pa, ba) / max(dot(ba, ba), 1e-5), 0.0, 1.0);
  return length(pa - ba * h) - mix(r_base, r_tip, h);
}

float frond_sdf(vec2 uv, float seed) {
  vec2 p = (uv - vec2(0.5, 0.05)) * vec2(1.16, 1.0);
  vec2 root = vec2((h11(seed * 4.1) - 0.5) * 0.05, 0.0);
  float sdf = 1e9;

  for (int i = 0; i < 5; i++) {
    float fi = float(i);
    float lean = (fi - 2.0) * 0.38 + (h11(seed * 6.3 + fi) - 0.5) * 0.26;
    float len = 0.46 + h11(seed * 8.7 + fi) * 0.26;
    vec2 tip = root + vec2(sin(lean), cos(lean)) * len;
    vec2 mid = mix(root, tip, 0.50) + vec2(sin(lean) * 0.06, 0.05);
    sdf = min(sdf, blade_sdf(p, root, mid, 0.080, 0.086));
    sdf = min(sdf, blade_sdf(p, mid, tip, 0.086, 0.010));
  }

  return sdf;
}

float plant_sdf(vec2 uv, float type_val, float seed) {
  if (type_val > 2.5) {
    float reeds = 1e9;
    for (int i = 0; i < 5; ++i) {
      float stalk = float(i);
      float spread = (stalk - 2.0) * 0.12;
      vec2 root = vec2(0.5 + spread * 0.35, 0.01);
      vec2 tip = vec2(0.5 + spread, 0.66 + 0.30 * h11(seed * 8.7 + stalk));
      reeds = min(reeds, blade_sdf(uv, root, tip, 0.034, 0.009));
    }
    return reeds;
  }
  if (type_val < 0.5)
    return shrub_sdf(uv, seed);
  if (type_val < 1.5)
    return rosette_sdf(uv, seed);
  return frond_sdf(uv, seed);
}

vec2 sdf_grad(vec2 uv, float type_val, float seed, float step_uv) {
  step_uv = clamp(step_uv, 0.0015, 0.008);

  vec2 ex = vec2(step_uv, 0.0);
  vec2 ey = vec2(0.0, step_uv);

  float sx1 = plant_sdf(uv + ex, type_val, seed);
  float sx2 = plant_sdf(uv - ex, type_val, seed);
  float sy1 = plant_sdf(uv + ey, type_val, seed);
  float sy2 = plant_sdf(uv - ey, type_val, seed);

  return vec2(sx1 - sx2, sy1 - sy2) * (0.5 / step_uv);
}

void main() {
  bool depth_only = soi_depth_only_pass();
  float type_val = v_type;
  bool rosette = type_val >= 0.5 && type_val < 1.5;
  float sdf = plant_sdf(v_tex_coord, type_val, v_card_seed);

  vec2 uv_span = fwidth(v_tex_coord);
  float grad_step = pixel_width_uv(v_tex_coord) * 1.5;
  float sdf_aa = clamp(fwidth(sdf) * 0.85, 0.0015, 0.025);
  float coverage = 1.0 - smoothstep(-sdf_aa, sdf_aa, sdf);
  coverage *= v_alpha;

  if ((!depth_only && soi_lens_hides(v_world_pos)) || coverage <= 0.003)
    discard;
  float shrine_corruption = sample_shrine_corruption(v_world_pos.xz);
  if (shrine_corruption > 0.22 &&
      h11(v_seed * 13.7 + v_type * 3.1) < shrine_corruption * 0.55) {
    discard;
  }
  if (depth_only) {
    return;
  }

  // Scatter already encodes site moisture in the tint. A second random dry
  // wash made riverside reeds as dusty as shrubs in exposed scrubland.
  float dry = smoothstep(-0.035, 0.080, v_color.r - v_color.g);
  vec3 leaf = type_val < 0.5   ? vec3(0.194, 0.293, 0.146)  // scrub
              : type_val < 1.5 ? vec3(0.156, 0.297, 0.228)  // rosette
              : type_val < 2.5 ? vec3(0.174, 0.324, 0.142)  // frond
                               : vec3(0.213, 0.336, 0.143); // reeds
  vec3 local = mix(leaf, vec3(0.387, 0.273, 0.110), dry);
  vec3 base = mix(local, v_color, 0.40);
  float new_growth = smoothstep(0.14, 0.76, v_height);
  base *= mix(vec3(0.77, 0.84, 0.92), vec3(1.10, 1.06, 0.99), new_growth);
  base *= mix(0.92, 1.11, h11(v_seed * 2.7 + v_type * 0.73));

  vec2 uv2 = rosette ? rosette_point(v_tex_coord) * 3.55 : (v_tex_coord - 0.5) * 2.0;
  float r2 = clamp(dot(uv2, uv2), 0.0, 1.0);
  float z = sqrt(max(1.0 - r2, 0.0));

  // The same silhouette is visible from both sides. Only turn the
  // lighting normal, keeping the pattern anchored to the plant.
  vec3 facing = normalize(gl_FrontFacing ? v_normal : -v_normal);
  vec3 Nbulge = normalize(v_tangent * uv2.x + v_bitangent * uv2.y + facing * (z * 1.8));

  vec3 N = normalize(mix(facing, Nbulge, 0.85));

  grad_step = max(grad_step, sdf_aa);
  vec2 g = sdf_grad(v_tex_coord, type_val, v_card_seed, grad_step);

  // The distance increases outwards. Roll the edge towards the sun
  // on the sunward side, preserving the same folds on the reverse.
  vec3 Nshape = normalize(v_tangent * g.x + v_bitangent * g.y + facing * 2.6);

  float rim = 1.0 - smoothstep(0.0, 0.14, -sdf);

  vec3 Ntemp = normalize(mix(N, Nshape, 0.65 * rim));
  N = normalize(mix(Ntemp, facing, 0.25 * rim));

  vec3 L = environment_primary_direction();
  float stem = 1.0 - smoothstep(0.0, 0.24, v_height);
  float ao_stem = mix(0.38, 1.0, smoothstep(0.0, 0.48, v_height));
  float tip = rosette ? smoothstep(0.18, 0.94, r2) : new_growth;
  float margin = (1.0 - smoothstep(0.0, 0.032, -sdf)) *
                 (1.0 - smoothstep(0.024, 0.10, length(uv_span)));
  vec3 albedo = soi_leaf_pigment(base, tip);
  albedo = mix(albedo, vec3(0.395, 0.258, 0.111), stem * 0.64);
  albedo = mix(albedo, vec3(0.54, 0.49, 0.24), margin * tip * 0.19);
  float sss = (0.14 + 0.50 * tip + margin * 0.23) * max(dot(-N, L), 0.0);
  if (shrine_corruption > 0.02) {
    float luma = dot(albedo, vec3(0.299, 0.587, 0.114));
    vec3 dead_shrub = mix(
        vec3(0.18, 0.16, 0.15), vec3(0.28, 0.25, 0.22), clamp(luma * 1.6, 0.0, 1.0));
    albedo = mix(albedo, dead_shrub, smoothstep(0.05, 0.75, shrine_corruption));
    sss *= (1.0 - 0.90 * shrine_corruption);
  }

  float leaf_angle = r2 > 1e-10 ? atan(uv2.y, uv2.x) : 0.0;
  float vein_count = floor(mix(5.0, 9.999, h11(v_seed * 8.1)));
  float phase = rosette ? rosette_phase(uv2, v_card_seed)
                        : leaf_angle * vein_count + v_seed * 6.0;
  float radial = smoothstep(0.08, 0.80, sqrt(r2));
  float lobe_shade = (0.5 - 0.5 * cos(phase)) * radial;
  // The veins crowd together at the centre, even on a nearby rosette.
  float phase_span =
      (rosette ? 35.0 : 2.0 * vein_count) * length(uv_span) / max(sqrt(r2), 0.01);
  float crease =
      pow(abs(sin(phase)), 16.0) * (1.0 - smoothstep(0.15, 0.80, phase_span)) * radial;
  lobe_shade = mix(lobe_shade, 0.5 * radial, smoothstep(1.0, 3.0, phase_span));
  float veins = type_val > 2.5 ? 0.0 : 1.0;
  albedo *= 1.0 - (0.27 * lobe_shade + 0.16 * crease) * veins;

  vec3 sun = environment_primary_color() * environment_primary_intensity();
  vec3 illumination =
      environment_ambient_light(N) + soi_key_light(N) + soi_canopy_scatter(N) * 0.34;
  vec3 color = albedo * (illumination + soi_leaf_transmission(sss) * sun) *
               (ao_stem * environment_exposure());

  color = apply_directional_shadow(color, v_world_pos, facing);
  color += albedo * ao_stem * local_lighting(v_world_pos, N);
  color = apply_visibility_world_shading(color, v_world_pos.xz);
  frag_color = vec4(color, coverage);
}
