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
  vec2 p = (uv - vec2(0.5, 0.46)) * vec2(1.12, 1.0);
  float sdf = 1e9;

  for (int i = 0; i < 7; i++) {
    float fi = float(i);
    float ang = fi * 0.897597901 + seed * 3.7;
    float spread = 0.20 + h11(seed * 7.9 + fi) * 0.11;
    vec2 c = vec2(cos(ang), sin(ang) * 0.84) * spread + vec2(0.0, 0.05);
    float r = 0.145 + h11(seed * 5.7 + fi) * 0.085;
    sdf = min(sdf, length(p - c) - r);
  }

  float stem_lean = (h11(seed * 4.1) - 0.5) * 0.10;
  sdf = min(sdf, segment_sdf(p, vec2(stem_lean, -0.46), vec2(0.0, -0.04), 0.028));

  return sdf - 0.007;
}

float rosette_sdf(vec2 uv, float seed) {
  vec2 p = uv - 0.5;
  float a = dot(p, p) > 1e-10 ? atan(p.y, p.x) : 0.0;
  float r = length(p);

  float petals = round(mix(10.0, 16.0, h11(seed * 2.7)));
  float wave = 0.20 + 0.06 * sin(a * petals + seed * 5.1);

  return r - wave - 0.006;
}

float blade_sdf(vec2 p, vec2 a, vec2 b, float r_base, float r_tip) {
  vec2 pa = p - a;
  vec2 ba = b - a;
  float h = clamp(dot(pa, ba) / max(dot(ba, ba), 1e-5), 0.0, 1.0);
  return length(pa - ba * h) - mix(r_base, r_tip, h);
}

float frond_sdf(vec2 uv, float seed) {
  vec2 p = (uv - vec2(0.5, 0.05)) * vec2(0.92, 1.0);
  vec2 root = vec2((h11(seed * 4.1) - 0.5) * 0.05, 0.0);
  float sdf = 1e9;

  for (int i = 0; i < 5; i++) {
    float fi = float(i);
    float lean = (fi - 2.0) * 0.52 + (h11(seed * 6.3 + fi) - 0.5) * 0.26;
    float len = 0.46 + h11(seed * 8.7 + fi) * 0.26;
    vec2 tip = root + vec2(sin(lean), cos(lean)) * len;
    vec2 mid = mix(root, tip, 0.50) + vec2(sin(lean) * 0.06, 0.05);
    sdf = min(sdf, blade_sdf(p, root, mid, 0.125, 0.108));
    sdf = min(sdf, blade_sdf(p, mid, tip, 0.108, 0.030));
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
  if (!depth_only && soi_lens_hides(v_world_pos)) {
    discard;
  }

  float type_val = v_type;
  float sdf = plant_sdf(v_tex_coord, type_val, v_seed);

  vec2 uv_span = fwidth(v_tex_coord);
  float grad_step = pixel_width_uv(v_tex_coord) * 1.5;
  float sdf_aa = clamp(fwidth(sdf) * 0.85, 0.0015, 0.025);
  float coverage = 1.0 - smoothstep(-sdf_aa, sdf_aa, sdf);
  coverage *= v_alpha;

  if (coverage <= 0.003)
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
  vec3 leaf = type_val < 0.5   ? vec3(0.103, 0.282, 0.063)  // scrub
              : type_val < 1.5 ? vec3(0.065, 0.249, 0.144)  // rosette
              : type_val < 2.5 ? vec3(0.066, 0.310, 0.096)  // frond
                               : vec3(0.186, 0.349, 0.069); // reeds
  vec3 local = mix(leaf, vec3(0.373, 0.243, 0.066), dry);
  vec3 base = mix(local, v_color * vec3(0.81, 0.92, 0.60), 0.46);
  float new_growth = smoothstep(0.25, 0.97, v_height);
  base *= mix(vec3(0.70, 0.78, 0.82), vec3(1.26, 1.16, 0.85), new_growth);
  base *= mix(0.89, 1.08, h11(v_seed * 2.7 + v_type * 0.73));

  vec2 uv2 = (v_tex_coord - 0.5) * 2.0;
  float r2 = clamp(dot(uv2, uv2), 0.0, 1.0);
  float z = sqrt(max(1.0 - r2, 0.0));

  // The same silhouette is visible from both sides. Only turn the
  // lighting normal, keeping the pattern anchored to the plant.
  vec3 facing = normalize(gl_FrontFacing ? v_normal : -v_normal);
  vec3 Nbulge = normalize(v_tangent * uv2.x + v_bitangent * uv2.y + facing * (z * 1.8));

  vec3 N = normalize(mix(facing, Nbulge, 0.85));

  grad_step = max(grad_step, sdf_aa);
  vec2 g = sdf_grad(v_tex_coord, type_val, v_seed, grad_step);

  vec3 Nshape = normalize(v_tangent * (-g.x) + v_bitangent * (-g.y) + facing * 3.0);

  float rim = 1.0 - smoothstep(0.0, 0.14, -sdf);

  vec3 Ntemp = normalize(mix(N, Nshape, 0.65 * rim));
  N = normalize(mix(Ntemp, facing, 0.25 * rim));

  float edge_atten = mix(1.0, 0.72, rim);

  vec3 L = environment_primary_direction();

  float nl = max(dot(N, L), 0.0);
  float half_lambert = nl * 0.5 + 0.5;
  float wrap = clamp((dot(N, L) + 0.20) / 1.20, 0.0, 1.0);

  float diffuse = mix(half_lambert, wrap, 0.30) * edge_atten;
  float sss = pow(clamp(dot(-N, L), 0.0, 1.0), 2.2) * 0.22 * edge_atten;

  float ao_stem = mix(0.50, 1.0, smoothstep(0.0, 0.55, v_height));

  float tip = smoothstep(0.25, 1.0, r2);
  float inner = smoothstep(-2.0 * sdf_aa, -0.2 * sdf_aa, sdf);

  vec3 albedo = base;
  albedo = soi_leaf_pigment(albedo, tip);
  albedo *= mix(0.95, 1.0, inner);
  if (shrine_corruption > 0.02) {
    float luma = dot(albedo, vec3(0.299, 0.587, 0.114));
    vec3 dead_shrub = mix(
        vec3(0.18, 0.16, 0.15), vec3(0.28, 0.25, 0.22), clamp(luma * 1.6, 0.0, 1.0));
    albedo = mix(albedo, dead_shrub, smoothstep(0.05, 0.75, shrine_corruption));
    sss *= (1.0 - 0.90 * shrine_corruption);
  }

  float leaf_angle = r2 > 1e-10 ? atan(uv2.y, uv2.x) : 0.0;
  float vein_count = floor(mix(5.0, 9.999, h11(v_seed * 8.1)));
  float leaf_wave = sin(leaf_angle * vein_count + v_seed * 6.0);
  float radial = smoothstep(0.08, 0.80, sqrt(r2));
  float lobe_shade = (0.5 - 0.5 * cos(leaf_angle * vein_count + v_seed * 6.0)) * radial;
  // The veins crowd together at the centre, even on a nearby rosette.
  float phase_span = 2.0 * length(uv_span) * vein_count / max(sqrt(r2), 0.01);
  float crease =
      mix(pow(abs(leaf_wave), 24.0), 0.161, smoothstep(0.15, 0.80, phase_span)) *
      radial;
  lobe_shade = mix(lobe_shade, 0.5 * radial, smoothstep(1.0, 3.0, phase_span));
  albedo *= mix(1.0, 0.88, lobe_shade);
  albedo *= mix(1.0, 0.66, crease * 0.55);

  vec2 spot_cell = floor(v_tex_coord * vec2(13.0, 17.0));
  float blemish = h11(dot(spot_cell, vec2(23.0, 37.0)) + v_seed * 31.0);
  float leaf_spot = smoothstep(0.965, 0.995, blemish) * (1.0 - rim);
  leaf_spot *= 1.0 - smoothstep(0.25, 0.75, max(uv_span.x * 13.0, uv_span.y * 17.0));
  albedo = mix(albedo, albedo * vec3(0.48, 0.42, 0.30), leaf_spot * 0.55);

  vec3 sun = environment_primary_color() * environment_primary_intensity();
  vec3 illumination = environment_ambient_light(N) + sun * diffuse * ao_stem;
  vec3 color = (albedo * illumination + albedo * soi_leaf_transmission(sss) * sun) *
               environment_exposure();

  color = apply_directional_shadow(color, v_world_pos, facing);
  color += albedo * local_lighting(v_world_pos, facing);
  color = apply_visibility_world_shading(color, v_world_pos.xz);
  frag_color = vec4(color, coverage);
}
