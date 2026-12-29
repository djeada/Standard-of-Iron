#version 330 core
#include "directional_shadows.glsl"
#include "environment_lighting.glsl"
#include "foliage_surface.glsl"
#include "frame_data.glsl"
#include "lens_line.glsl"
#include "visibility_mask.glsl"

in vec3 v_normal;
in vec3 v_world_pos;
in vec3 v_color;
in vec3 v_spray;
in vec3 v_local_pos;
flat in float v_own;
flat in float v_leaf_seed;
flat in float v_bark_seed;
flat in float v_corruption;
flat in float v_lens_inside;

uniform vec3 u_camera_pos;

out vec4 frag_color;

vec3 bark() {
  vec3 wood = mix(vec3(0.322, 0.216, 0.140), vec3(0.424, 0.300, 0.196), v_bark_seed);
  // Every frond that fell has left its foot on the stem, in rows that cross.
  float up = v_local_pos.y * 13.0;
  float around = atan(v_normal.z, v_normal.x) * 0.955; // six on the way round
  vec2 across = abs(fract(vec2(up + around, up - around)) - 0.5) * 2.0;
  float groove = smoothstep(0.70, 0.98, max(across.x, across.y));
  float footprint = fwidth(v_local_pos.y) * 13.0;
  wood *= mix(mix(1.10, 0.60, groove), 0.98, smoothstep(0.25, 0.70, footprint));
  return wood * mix(1.0, 0.55, smoothstep(0.92, 1.16, v_local_pos.y));
}

vec3 fronds(float open, float kind) {
  vec3 color = mix(vec3(0.072, 0.114, 0.056),
                   vec3(0.200, 0.290, 0.126),
                   smoothstep(0.0, 0.75, open));
  color =
      mix(color, vec3(0.420, 0.440, 0.176), smoothstep(0.55, 1.05, v_spray.y) * 0.55);
  color = mix(color, v_color, 0.12);
  vec3 dry = mix(vec3(0.215, 0.146, 0.078), vec3(0.430, 0.318, 0.172), v_spray.y);
  vec3 dates = mix(vec3(0.290, 0.128, 0.040), vec3(0.620, 0.330, 0.090), v_spray.y);
  color = kind == k_leaf_dry ? dry : kind == k_leaf_bloom ? dates : color;
  color *= mix(vec3(0.92, 1.00, 1.06), vec3(1.08, 1.01, 0.88), v_leaf_seed);
  return color * mix(0.84, 1.14, v_own);
}

void main() {
  bool leafy = v_spray.z >= 0.0;
  if (leafy && foliage_has_fallen(v_own, v_spray.y, v_corruption)) {
    discard;
  }
  if (soi_depth_only_pass()) {
    return;
  }
  if (soi_lens_hides(v_world_pos) || soi_dithered_away(1.0 - v_lens_inside)) {
    discard;
  }

  float kind = foliage_kind(v_spray.z);
  float open = clamp(v_spray.z - kind, 0.0, 1.0);
  vec3 n = normalize(v_normal);
  SoiPlace at = soi_place(v_world_pos);
  SoiPlace modelled = soi_place(v_local_pos);
  vec3 color =
      foliage_blighted(leafy ? fronds(open, kind) : bark(), v_own, v_corruption);
  FoliageSpot spot =
      leafy ? foliage_leaf(color, open, v_spray.y, v_corruption, n, at, modelled, 0.30)
            : foliage_wood(color, n, at, modelled);
  color = foliage_light(
      spot, soi_key_light(spot.normal), normalize(u_camera_pos - v_world_pos));
  color = apply_visibility_world_shading(color, v_world_pos.xz);
  frag_color = vec4(color, 1.0);
}
