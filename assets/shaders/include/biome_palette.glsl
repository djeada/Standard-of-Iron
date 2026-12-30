

const int k_forest_mud = 0;
const int k_grass_dry = 1;
const int k_soil_rocky = 2;
const int k_alpine_mix = 3;
const int k_soil_fertile = 4;
const int k_arena_sand = 5;

struct BiomeGrassPalette {
  vec3 fresh;
  vec3 cured;
};

// Cool forest and alpine growth, blue-green shoots over stone, and
// straw-gold dry grass. The cured and fresh colours converge gradually
// across a patch so mixed meadows keep their local changes in moisture.
BiomeGrassPalette biome_grass_palette(int ground_type) {
  if (ground_type == k_forest_mud)
    return BiomeGrassPalette(vec3(0.74, 0.96, 1.16), vec3(0.98, 0.92, 0.82));
  if (ground_type == k_grass_dry)
    return BiomeGrassPalette(vec3(0.98, 1.02, 0.86), vec3(1.10, 1.00, 0.75));
  if (ground_type == k_soil_rocky)
    return BiomeGrassPalette(vec3(0.93, 1.005, 1.065), vec3(1.14, 0.995, 0.82));
  if (ground_type == k_alpine_mix)
    return BiomeGrassPalette(vec3(0.86, 0.99, 1.155), vec3(1.03, 1.025, 1.08));
  if (ground_type == k_soil_fertile)
    return BiomeGrassPalette(vec3(0.84, 1.075, 0.92), vec3(1.14, 1.04, 0.73));

  return BiomeGrassPalette(vec3(1.0), vec3(1.0));
}

const float k_sward_red_share = 0.67;
const float k_sward_blue_share = 0.60;
const float k_sward_natural_amount = 0.88;
const float k_sward_value_gain = 0.99;
const vec3 k_sward_luma = vec3(0.2126, 0.7152, 0.0722);

vec3 biome_natural_sward(vec3 color) {
  float leafy = smoothstep(0.0, 0.05, color.g - max(color.r, color.b));
  vec3 natural = vec3(max(color.r, color.g * k_sward_red_share),
                      color.g,
                      min(color.b, color.g * k_sward_blue_share));
  natural *= dot(color, k_sward_luma) / max(dot(natural, k_sward_luma), 1e-4);
  return mix(color, natural * k_sward_value_gain, leafy * k_sward_natural_amount);
}

vec3 biome_grass_color(vec3 albedo, int ground_type, float dryness, float cover) {
  BiomeGrassPalette palette = biome_grass_palette(ground_type);
  vec3 tone = mix(palette.fresh, palette.cured, clamp(dryness, 0.0, 1.0));
  float weight = clamp(cover, 0.0, 1.0);
  return mix(albedo, biome_natural_sward(albedo) * tone, weight);
}

vec3 biome_surface_saturation(vec3 albedo, float authored_saturation, float tactical) {
  float luma = dot(albedo, vec3(0.299, 0.587, 0.114));
  float saturation = clamp(authored_saturation * 1.10, 0.0, 1.08);
  return mix(vec3(luma), albedo, saturation * mix(1.0, 0.90, tactical));
}

// Use the same pigments on the baked terrain and on the detailed surface.
// Preserve local value changes from the map, the ground wear and the grain.
vec3 biome_earth(vec3 soil, float clay) {
  const vec3 ochre = vec3(1.10, 0.992, 0.785);
  const vec3 terracotta = vec3(1.14, 0.852, 0.675);
  return soil * mix(ochre, terracotta, smoothstep(0.30, 0.79, clay));
}

vec3 biome_slate(vec3 rock) {
  float value = dot(rock, k_sward_luma);
  return mix(rock, value * vec3(0.79, 0.94, 1.10), 0.58);
}
