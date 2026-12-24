#version 330 core
#include "carved_surface.glsl"
#include "directional_shadows.glsl"
#include "environment_lighting.glsl"
#include "frame_data.glsl"
#include "lens_line.glsl"
#include "local_lighting.glsl"
#include "noise.glsl"
#include "visibility_mask.glsl"

in vec3 v_world_pos;
in vec3 v_normal;
in vec3 v_color;
in vec3 v_local_pos;
in float v_openness;
flat in float v_material;
flat in vec2 v_quarry_offset;

uniform vec3 u_camera_pos;

out vec4 frag_color;

// Nobody has looked after these for a long time.
const float k_age = 1.0;

void main() {
  if (soi_depth_only_pass()) {
    return;
  }
  if (soi_lens_hides(v_world_pos)) {
    discard;
  }
  vec3 N = normalize(v_normal);
  vec3 L = environment_primary_direction();
  vec3 V = normalize(u_camera_pos - v_world_pos);
  CarvedSpot spot = carved_spot(v_local_pos,
                                v_world_pos,
                                N,
                                v_color,
                                v_material,
                                v_openness,
                                v_quarry_offset,
                                k_age);

  vec3 color;
  if (carved_is(spot, k_carved_flame)) {
    // Not every log has a lodger.
    bool taken = fract(v_quarry_offset.x * 1.7) < 0.40;
    color = carved_flame(spot, max(dot(N, V), 0.0));
    if (!taken || color.r < 0.02) {
      discard;
    }
  } else {
    vec3 albedo;
    color = carved_light(spot, soi_key_light(N), L, V, albedo);
    color = apply_directional_shadow(color, v_world_pos, v_normal);
    color += albedo * mix(0.5, 1.0, spot.shelter) * local_lighting(v_world_pos, N);
    color /= 1.0 + max(color - vec3(0.95), vec3(0.0)) * 0.50;
  }
  color = apply_visibility_world_shading(color, v_world_pos.xz);
  frag_color = vec4(color, 1.0);
}
