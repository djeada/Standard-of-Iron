// The water of a town: still in a trough, a well or a pool, falling from a spout, and
// broken into rings where it falls. basin.h draws the surfaces and says which is which.
#include "water_surface.glsl"

const float k_basin_grid = 1.55;
const float k_basin_drift = 0.055;
const float k_basin_slope = 0.15;
const float k_basin_calm = 0.55;
const float k_ring_count = 15.0;
const float k_ring_speed = 7.5;
const float k_fall_speed = 8.5;

vec2 basin_way_along(vec3 world_pos, float value) {
  vec2 px = dFdx(world_pos.xz);
  vec2 py = dFdy(world_pos.xz);
  float vx = dFdx(value);
  float vy = dFdy(value);
  float determinant = px.x * py.y - px.y * py.x;
  if (abs(determinant) < 1e-10) {
    return vec2(0.0);
  }
  vec2 way = vec2(py.y * vx - px.y * vy, px.x * vy - py.x * vx) / determinant;
  float size = length(way);
  return size > 1e-6 && size < 1e6 ? way / size : vec2(0.0);
}

vec4 basin_fall(vec3 world_pos, vec3 normal, vec3 view_dir) {
  // Threads of air run down it, faster than the eye can follow one of them.
  // Project onto two planes so the spray has no angular seam or pole.
  vec2 around = normal.xz * 2.2;
  float down = world_pos.y * 7.0 + environment_cloud_time() * k_fall_speed;
  float threads = water_noise(vec2(around.x, down * 0.45)) * 0.6 +
                  water_noise(vec2(around.y * 2.3 + 5.0, down * 1.3)) * 0.4;
  float blur =
      smoothstep(0.25, 1.0, length(fwidth(around)) + fwidth(world_pos.y) * 7.0);
  float air = smoothstep(0.28, 0.66, mix(threads, 0.5, blur));
  vec3 color = water_surface_color(
      water_shallow_color(0.0) * 1.7, normal, view_dir, 0.6, 0.0, k_basin_calm);
  return vec4(mix(color, k_water_foam * water_lighting(normal), 0.22 + 0.62 * air),
              0.0);
}

// `frame.x` is 0 for standing water, 1 where a stream strikes it and 2 for the stream.
// `frame.y` is 0 at the wall and 1 in the middle, or 0 where the stream lands and 1
// where its rings have died away. The fourth value marks what mirrors the scene.
vec4 basin_water(vec3 world_pos, vec3 normal, vec3 view_dir, vec2 frame, vec3 bed) {
  if (frame.x > 1.5) {
    return basin_fall(world_pos, normal, view_dir);
  }
  float time = environment_cloud_time();
  vec2 point = water_turn(0.31) * world_pos.xz * k_basin_grid;
  float height;
  float lap;
  vec2 gradient;
  water_waves(point, k_wind_direction, time * k_basin_drift, height, gradient, lap);
  float unresolved = water_unresolved(point);
  vec2 slope =
      water_turn(-0.31) * gradient * (k_basin_slope * mix(1.0, 0.35, unresolved));

  bool struck = frame.x > 0.5;
  float foam = 0.0;
  if (struck) {
    float dying = (1.0 - frame.y) * (1.0 - frame.y);
    float phase = frame.y * k_ring_count - time * k_ring_speed;
    float drawn = 1.0 - smoothstep(0.8, 2.6, fwidth(phase));
    slope -= basin_way_along(world_pos, frame.y) * (cos(phase) * dying * drawn * 0.42);
    float bubbles = water_noise(world_pos.xz * 26.0 + vec2(time * 1.9, -time * 2.3));
    bubbles =
        mix(bubbles, 0.5, smoothstep(0.24, 0.85, length(fwidth(world_pos.xz)) * 26.0));
    foam = (1.0 - smoothstep(0.10, 0.52, frame.y + bubbles * 0.34)) * 0.75;
    foam += smoothstep(0.55, 1.0, sin(phase)) * dying * drawn * 0.16;
  }
  vec3 surface = normalize(vec3(-slope.x, 1.0, -slope.y));

  // The floor shows through, and the sun draws its net on it.
  vec3 depth = mix(water_shallow_color(0.0), water_deep_color(0.0), 0.35);
  vec3 floor_color = bed * vec3(0.50, 0.74, 0.70);
  float net = (1.0 - smoothstep(0.0, 0.055, abs(height + 0.02))) * (1.0 - unresolved);
  vec3 body = mix(floor_color, depth, 0.46) + vec3(0.026, 0.040, 0.030) * net;
  // The walls keep the light off the edge of it.
  float edge = struck ? 1.0 : smoothstep(0.0, 0.13, frame.y);
  body *= mix(0.55, 1.0, edge);

  vec3 color = water_surface_color(
      body, surface, view_dir, length(slope), unresolved, k_basin_calm);
  color = mix(color, k_water_foam * water_lighting(surface), min(foam, 0.85));
  return vec4(color, 1.0 - min(foam, 1.0));
}
