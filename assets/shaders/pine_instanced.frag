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
flat in float v_needle_seed;
flat in float v_bark_seed;
flat in float v_corruption;
flat in float v_lens_inside;

uniform vec3 u_camera_pos;

out vec4 frag_color;

#ifdef SOI_CYPRESS
const vec3 k_needle_old = vec3(0.050, 0.098, 0.062);
const vec3 k_needle_grown = vec3(0.094, 0.148, 0.094);
const vec3 k_needle_young = vec3(0.166, 0.226, 0.126);
const float k_needles = 10.0;
#else
const vec3 k_needle_old = vec3(0.062, 0.118, 0.080);
const vec3 k_needle_grown = vec3(0.150, 0.262, 0.148);
const vec3 k_needle_young = vec3(0.338, 0.462, 0.216);
const float k_needles = 18.0;
#endif

vec3 bark() {
  vec3 wood = mix(vec3(0.150, 0.108, 0.086), vec3(0.290, 0.186, 0.122), v_bark_seed);
  float moss = 1.0 - smoothstep(0.02, 0.20, v_local_pos.y);
  wood = mix(wood, vec3(0.17, 0.22, 0.12), moss * 0.35);
  // Little light comes in under the boughs. The youngest wood has needles of its own.
  wood *= mix(1.0, 0.45, smoothstep(0.24, 0.50, v_local_pos.y));
  return mix(wood, k_needle_grown, smoothstep(0.66, 0.96, v_local_pos.y));
}

vec3 needles(float open, float leaflet) {
  vec3 color = mix(k_needle_old, k_needle_grown, smoothstep(0.0, 0.55, open));
  color = mix(color, k_needle_young, smoothstep(0.55, 1.05, v_spray.y) * open * 0.75);
  color = mix(color, v_color, 0.22);
  // No two trees are the same green, and neither are two boughs of one.
  color *= mix(vec3(0.88, 0.98, 1.10), vec3(1.10, 1.01, 0.86), v_needle_seed);
  return color * mix(0.76, 1.22, v_own) * mix(0.72, 1.28, leaflet);
}

void main() {
  bool leafy = v_spray.z >= 0.0;
  float leaflet = foliage_leaflet(v_spray, k_needles);
  if (leafy && foliage_has_fallen(v_own, v_spray.y, v_corruption)) {
    discard;
  }
  if (soi_depth_only_pass()) {
    return;
  }
  bool gap = leafy && leaflet <= 0.0;
  if (gap || soi_lens_hides(v_world_pos) || soi_dithered_away(1.0 - v_lens_inside)) {
    discard;
  }

  float open = clamp(v_spray.z, 0.0, 1.0);
  vec3 n = normalize(v_normal);
  SoiPlace at = soi_place(v_world_pos);
  SoiPlace modelled = soi_place(v_local_pos);
  vec3 color =
      foliage_blighted(leafy ? needles(open, leaflet) : bark(), v_own, v_corruption);
  FoliageSpot spot =
      leafy ? foliage_leaf(color, open, v_spray.y, v_corruption, n, at, modelled, 0.24)
            : foliage_wood(color, n, at, modelled);
  color = foliage_light(
      spot, soi_key_light(spot.normal), normalize(u_camera_pos - v_world_pos));
  color = apply_visibility_world_shading(color, v_world_pos.xz);
  frag_color = vec4(color, 1.0);
}
