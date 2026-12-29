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
flat in float v_seed;
flat in float v_kind; // as in render/geom/props/plant_mesh.h
flat in float v_corruption;

uniform vec3 u_camera_pos;

out vec4 frag_color;

const float k_shrub = 0.0;
const float k_acanthus = 1.0;
const float k_fern = 2.0;

vec3 green() {
  if (v_kind == k_shrub) {
    // From grey sage to dark myrtle.
    return mix(vec3(0.214, 0.312, 0.176), vec3(0.112, 0.240, 0.096), v_seed);
  }
  return v_kind == k_acanthus ? vec3(0.112, 0.212, 0.098)
         : v_kind == k_fern   ? vec3(0.138, 0.232, 0.082)
                              : vec3(0.212, 0.282, 0.116);
}

// Broom, rock rose, lavender and myrtle.
vec3 shrub_blossom() {
  float which = fract(v_seed * 9.7);
  return which < 0.30   ? vec3(0.780, 0.580, 0.070)
         : which < 0.55 ? vec3(0.620, 0.260, 0.400)
         : which < 0.80 ? vec3(0.360, 0.270, 0.580)
                        : vec3(0.760, 0.740, 0.650);
}

void main() {
  float kind = foliage_kind(v_spray.z);
  // Not all of them flower at the same time.
  bool blooms = fract(v_seed * 5.3) < (v_kind == k_shrub ? 0.55 : 0.40);
  if (foliage_has_fallen(v_own, v_spray.y, v_corruption) ||
      (kind == k_leaf_bloom && v_kind == k_acanthus && !blooms)) {
    discard;
  }
  if (soi_depth_only_pass()) {
    return;
  }
  if (soi_lens_hides(v_world_pos)) {
    discard;
  }

  float open = clamp(v_spray.z - kind, 0.0, 1.0);
  vec3 leaf = mix(green(), v_color, 0.30);
  vec3 color = leaf * mix(0.62, 1.0, smoothstep(0.0, 0.8, open));
  color = soi_leaf_pigment(color, v_spray.y) * mix(1.0, 1.28, v_spray.y * open);
  if (kind == k_leaf_dry) {
    color = mix(vec3(0.300, 0.220, 0.130), vec3(0.560, 0.460, 0.310), v_spray.y);
  } else if (kind == k_leaf_bloom && blooms) {
    vec3 petal = v_kind == k_shrub ? shrub_blossom() : vec3(0.640, 0.540, 0.600);
    color = mix(leaf, petal, smoothstep(0.10, 0.45, v_spray.y));
  }
  color *= mix(0.86, 1.14, v_own);

  vec3 n = normalize(v_normal);
  color = foliage_blighted(color, v_own, v_corruption);
  FoliageSpot spot = foliage_leaf(color,
                                  open,
                                  v_spray.y,
                                  v_corruption,
                                  n,
                                  soi_place(v_world_pos),
                                  soi_place(v_local_pos),
                                  0.48);
  color = foliage_light(
      spot, soi_key_light(spot.normal), normalize(u_camera_pos - v_world_pos));
  color = apply_visibility_world_shading(color, v_world_pos.xz);
  frag_color = vec4(color, 1.0);
}
