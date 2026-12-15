// The prevailing current carries cloud shadows without jumping as local
// weather turns. Near the ground the rain or snow sets the direction.
const vec2 k_wind_direction = vec2(0.8, 0.6);

vec2 surface_wind_direction() {
  float influence = smoothstep(0.0, 0.12, u_env_surface_wind.z);
  return mix(k_wind_direction, u_env_surface_wind.xy, influence);
}

vec2 surface_wind_cross() {
  vec2 heading = surface_wind_direction();
  return vec2(-heading.y, heading.x);
}

// Sample at the root, before local mesh rotation. The broad gust travels
// through foliage and cloth. Each material adds its own smaller motions.
float wind_gust(vec2 root, float time) {
  float along = dot(root, surface_wind_direction());
  float across = dot(root, surface_wind_cross());
  float front = sin(0.36 * along - time + 0.8 * sin(0.23 * across + 0.31 * time));
  float ripple = sin(0.87 * along + 0.32 * across - 2.17 * time);
  return (0.50 + 0.34 * front + 0.16 * ripple) * (1.0 + 0.48 * u_env_surface_wind.z);
}
