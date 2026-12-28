#version 330 core
#include "directional_shadows.glsl"
#include "ground_readability.glsl"
#include "visibility_mask.glsl"

uniform vec3 u_camera_pos;

in vec3 v_color;
in vec3 v_world_pos;
in float v_alpha;
in float v_edge;
in float v_edge_softness;

out vec4 frag_color;

void main() {

  float edge = 1.0 - smoothstep(1.0 - v_edge_softness, 1.0, abs(v_edge));
  // v_edge spans two units across a blade. Attenuate subpixel tips
  // instead of flashing a full-strength highlight on a single sample.
  float resolved = 2.0 / max(fwidth(v_edge), 2.0);
  float alpha = v_alpha * edge * resolved;
  if (alpha <= 0.02)
    discard;

  float across = clamp(abs(v_edge), 0.0, 1.0);
  float fold = 1.0 - across * across;
  float tactical = ground_tactical_distance(length(u_camera_pos - v_world_pos));
  float detail_weight = mix(1.0, 0.30, tactical);
  vec3 color = ground_vegetation_chroma(v_color) *
               mix(1.0, mix(0.82, 1.12, fold), detail_weight);

  color = apply_directional_shadow(color, v_world_pos, vec3(0.0, 1.0, 0.0));
#if SOI_ULTRA_EFFECTS

  vec3 sun_dir = environment_primary_direction();
  vec3 view_dir = normalize(u_camera_pos - v_world_pos);
  float backlit =
      pow(max(dot(view_dir, -sun_dir), 0.0), 3.0) * clamp(sun_dir.y * 2.0, 0.0, 1.0);
  vec3 sun = environment_primary_color() * environment_primary_intensity();
  // Keep the transmitted light in cast shadow and retain the blade fold.
  color += color * sun * soi_leaf_transmission(backlit) * 0.62 * fold * detail_weight;
#endif

  color = apply_visibility_world_shading(color, v_world_pos.xz);
  frag_color = vec4(color, alpha);
}
