#include "environment_lighting.glsl"

// The fitted sheet stores its horizontal UV in [16,17] for woven cloth
// and [-16,-15] for pelts. Clasps and other attachments keep their own UVs.
vec3 cloak_position(
    vec3 position, vec2 uv, vec2 root, float motion, inout vec3 normal) {
  bool pelt = uv.x >= -16.0 && uv.x <= -15.0;
  if (!pelt && (uv.x < 16.0 || uv.x > 17.0)) {
    return position;
  }

  float across = uv.x - (pelt ? -16.0 : 16.0) - 0.5;
  float drop = clamp((uv.y - 0.30) / 0.70, 0.0, 1.0);
  float flex = drop * drop * (pelt ? 0.45 : 1.0);
  float time = environment_cloud_time();
  float gust = wind_gust(root, 1.4 * time);
  float phase = time * 3.2 - drop * 3.6 + across * 4.0 + dot(root, vec2(0.17, 0.09));
  float wave = sin(phase);
  // Cloth catches up progressively from the pinned shoulders to the hem.
  // Match each footfall, including when a replay changes speed or direction.
  float travel = float((int(motion) >> 10) & 63) / 63.0;
  float step_phase = float(int(motion) >> 16) * (6.2831853 / 255.0);
  float trail = step_phase - 2.45 * drop;
  float fold = 2.0 * trail + 2.6 * across;
  float lift =
      0.025 + 0.064 * gust + 0.023 * wave + travel * (0.167 + 0.035 * sin(fold));
  // The collar stays fixed. As the hem lifts behind the body it also
  // rises slightly, keeping the drape from stretching through the legs.
  position.z -= flex * lift;
  position.x +=
      flex * (0.024 * sin(phase * 0.57) + 0.014 * gust + travel * 0.072 * sin(trail));
  position.y += flex * (lift * (0.18 + 0.14 * travel) + 0.009 * across * wave);
  // Follow the slope of the sheet on both faces.
  normal.x += normal.z * flex * (0.12 * cos(phase) + travel * 0.119 * cos(fold));
  normal.y -= normal.z * drop * (pelt ? 0.45 : 1.0) *
              (2.0 * lift - drop * (0.083 * cos(phase) + travel * 0.1715 * cos(fold))) /
              0.62;
  return position;
}

vec3 cloak_position(vec3 position, vec2 uv, vec2 root, float motion) {
  vec3 unused = vec3(0.0);
  return cloak_position(position, uv, root, motion, unused);
}
