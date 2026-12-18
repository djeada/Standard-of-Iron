// Lamplight: after dark a town is lit from its doorways. Lamps stand on a
// loose grid over the whole world; only ground that is street or the foot of
// a building, and the walls above it, take their light, so the open country
// stays dark. Ground and buildings read the same lamps from here.

const float k_lamp_cell = 10.0;
const float k_lamp_reach = 5.0;
const float k_lamp_height = 1.15;
const float k_lamp_share = 0.72;
const vec3 k_lamp_color = vec3(1.00, 0.61, 0.27);
const float k_lamp_ground_gain = 2.6;

// How much lamplight a patch of ground takes, 0..1, from the ground cover
// mask: town paving, trodden yards and the foot of walls.
float soi_lamp_ground(vec4 ground_cover) {
  float yard = clamp(ground_cover.g - 1.0, 0.0, 1.0);
  float town = clamp(ground_cover.g - 2.0, 0.0, 1.0);
  float wall_foot = clamp(ground_cover.a - 1.0, 0.0, 1.0);
  return clamp(wall_foot + town * 0.80 + yard * 0.55, 0.0, 1.0);
}

float soi_lamp_hash(vec2 p) {
  return fract(sin(dot(p, vec2(269.5, 183.3))) * 43758.5453);
}

// How far into the evening lamps have been lit, 0..1.
float soi_lamp_hour() {
  return smoothstep(0.22, 0.90, environment_darkness_amount());
}

// Light arriving at a surface from the lamps round it. `ground_height` is the
// height of the street under the surface.
vec3 soi_lamplight(vec3 world, vec3 normal, float ground_height) {
  float evening = soi_lamp_hour();
  if (evening <= 0.002) {
    return vec3(0.0);
  }
  vec2 grid = world.xz / k_lamp_cell;
  vec2 home = floor(grid - 0.5);
  vec3 light = vec3(0.0);
  for (int j = 0; j < 2; ++j) {
    for (int i = 0; i < 2; ++i) {
      vec2 cell = home + vec2(float(i), float(j));
      float pick = soi_lamp_hash(cell);
      if (pick > k_lamp_share) {
        continue;
      }
      // Each household lights its lamp at its own moment of the dusk.
      float lit = smoothstep(0.0, 0.18, evening - 0.55 * soi_lamp_hash(cell + 17.0));
      if (lit <= 0.0) {
        continue;
      }
      vec2 jitter = vec2(soi_lamp_hash(cell + 3.1), soi_lamp_hash(cell + 7.7));
      vec2 at = (cell + 0.5 + (jitter - 0.5)) * k_lamp_cell;
      vec3 lamp = vec3(at.x, ground_height + k_lamp_height, at.y);
      vec3 delta = lamp - world;
      float distance_to_lamp = length(delta);
      float reach = k_lamp_reach * mix(0.72, 1.0, fract(pick * 31.0));
      float near = clamp(distance_to_lamp / reach, 0.0, 1.0);
      float falloff = 1.0 - near * near;
      falloff = falloff * falloff / (1.0 + 2.0 * near * near);
      float facing = clamp(
          (dot(normal, delta / max(distance_to_lamp, 1e-3)) + 0.45) / 1.45, 0.0, 1.0);
      float flame = 0.86 + 0.14 * sin(environment_cloud_time() * (5.0 + 4.0 * pick) +
                                      pick * 60.0);
      vec3 tone =
          mix(k_lamp_color, k_lamp_color * vec3(1.0, 0.86, 0.70), fract(pick * 7.0));
      light += tone * (falloff * facing * lit * flame);
    }
  }
  return light;
}
