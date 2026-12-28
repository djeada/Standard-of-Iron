#version 330 core
#include "environment_lighting.glsl"
#include "noise.glsl"
in vec2 v_uv;
out vec4 frag_color;

flat in float v_radius;
flat in float v_alpha_scale;
flat in float v_seed;

float noise(vec2 p) {
  vec2 i = floor(p);
  vec2 f = fract(p);
  f = f * f * (3.0 - 2.0 * f);
  return mix(mix(soi_hash_82bbee(i), soi_hash_82bbee(i + vec2(1, 0)), f.x),
             mix(soi_hash_82bbee(i + vec2(0, 1)), soi_hash_82bbee(i + vec2(1, 1)), f.x),
             f.y);
}

float filtered_noise(vec2 position, float scale, float footprint) {
  float resolved = 1.0 - smoothstep(0.3, 0.85, footprint * scale);
  return mix(0.5, noise(position * scale), resolved);
}

void main() {
  vec2 c = v_uv * 2.0 - 1.0;
  float dist = length(c);

#if SOI_QUALITY_TIER == SOI_TIER_LOW
  float alpha = (1.0 - smoothstep(0.42, 1.0, dist)) * v_alpha_scale;
  vec3 color = mix(vec3(0.088, 0.009, 0.008), vec3(0.046, 0.013, 0.010), dist);
#else
  float footprint = max(length(dFdx(c)), length(dFdy(c)));
  vec2 seeded = c + vec2(v_seed * 8.31, v_seed * 3.77);
  float edge_noise = (filtered_noise(seeded, 4.4, footprint) - 0.5) * 0.52 +
                     (filtered_noise(seeded, 9.5, footprint) - 0.5) * 0.24;
  float alpha = 1.0 - smoothstep(0.42 + edge_noise * 0.45, 1.0 + edge_noise, dist);

  float droplet_1 = 1.0 - smoothstep(0.045, 0.12, length(c - vec2(0.47, -0.28)));
  float droplet_2 = 1.0 - smoothstep(0.035, 0.09, length(c - vec2(-0.56, 0.18)));
  float droplet_3 = 1.0 - smoothstep(0.025, 0.07, length(c - vec2(0.18, 0.61)));
  float droplets = max(max(droplet_1, droplet_2), droplet_3);
  droplets *= smoothstep(0.45, 1.25, v_radius);
  alpha = max(alpha, droplets * 0.72);
  float mottle = 0.68 + filtered_noise(seeded, 6.2, footprint) * 0.30 +
                 filtered_noise(seeded, 15.5, footprint) * 0.14;
  alpha *= mix(1.0, mottle, smoothstep(0.15, 0.55, dist));
  alpha *= v_alpha_scale;

  vec3 wet = vec3(0.088, 0.009, 0.008);
  vec3 dry = vec3(0.046, 0.013, 0.010);
  float grain = filtered_noise(seeded, 13.0, footprint) * 0.16 +
                filtered_noise(seeded, 27.0, footprint) * 0.05;
  float dry_ring = smoothstep(0.52, 0.98, dist);
  vec3 color = mix(wet, dry, dry_ring * 0.75);
  color += vec3(grain * 0.18, grain * 0.05, grain * 0.04);
  color *= 1.0 - smoothstep(0.72, 1.0, dist) * 0.22;

#endif
  float scene_light =
      dot(soi_surface_lighting(vec3(0.0, 1.0, 0.0)), vec3(0.2126, 0.7152, 0.0722));
  color *= clamp(scene_light, 0.10, 1.0);

  if (alpha < 0.01)
    discard;
  frag_color = vec4(clamp(color, 0.0, 1.0), alpha * 0.86);
}
