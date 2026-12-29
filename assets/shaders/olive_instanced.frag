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
flat in float v_silver;
flat in float v_leaf_seed;
flat in float v_bark_seed;
flat in float v_corruption;
flat in float v_lens_inside;

uniform vec3 u_camera_pos;

out vec4 frag_color;

vec3 bark() {
  vec3 wood = mix(vec3(0.196, 0.152, 0.112), vec3(0.306, 0.236, 0.164), v_bark_seed);
  float moss = 1.0 - smoothstep(0.02, 0.22, v_local_pos.y);
  wood = mix(wood, vec3(0.21, 0.23, 0.12), moss * 0.30);
  return wood * mix(1.0, 0.50, smoothstep(0.30, 0.66, v_local_pos.y));
}

vec3 leaves(float open, float leaflet) {
  vec3 color = mix(
      vec3(0.092, 0.128, 0.076), vec3(0.250, 0.330, 0.170), smoothstep(0.0, 0.7, open));
  color = mix(
      color, vec3(0.392, 0.482, 0.248), smoothstep(0.35, 1.0, v_spray.y) * open * 0.6);
  // The underside of a leaf is felted and pale.
  color = mix(color, vec3(0.500, 0.555, 0.440), clamp(v_silver, 0.0, 1.0) * open);
  color = mix(color, v_color, 0.14);
  color *= mix(vec3(0.94, 1.00, 1.08), vec3(1.08, 1.02, 0.88), v_leaf_seed);
  return color * mix(0.78, 1.20, v_own) * mix(0.74, 1.26, leaflet);
}

void main() {
  bool leafy = v_spray.z >= 0.0;
  float leaflet = foliage_leaflet(v_spray, 5.0);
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
      foliage_blighted(leafy ? leaves(open, leaflet) : bark(), v_own, v_corruption);
  FoliageSpot spot =
      leafy ? foliage_leaf(color, open, v_spray.y, v_corruption, n, at, modelled, 0.30)
            : foliage_wood(color, n, at, modelled);
  color = foliage_light(
      spot, soi_key_light(spot.normal), normalize(u_camera_pos - v_world_pos));
  color = apply_visibility_world_shading(color, v_world_pos.xz);
  frag_color = vec4(color, 1.0);
}
