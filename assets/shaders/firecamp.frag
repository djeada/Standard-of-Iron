#version 330 core
#include "environment_lighting.glsl"
#include "fire_surface.glsl"
#include "noise.glsl"
out vec4 frag_color;
in vec2 tex_coord;
in float intensity_val;
in float flame_phase;
in float flame_height;
flat in int v_part;
flat in vec3 v_ground_normal;

uniform sampler2D fire_texture;
uniform float u_time;
uniform float u_glow_strength;

float fbm(vec2 p) {
  float value = 0.0;
  float amplitude = 0.5;
  for (int octave = 0; octave < 3; ++octave) {
    value += amplitude * soi_noise_95f501(p);
    p = p * 2.03 + vec2(17.13, 9.37);
    amplitude *= 0.5;
  }
  return value / 0.875;
}

vec4 shade_hearth() {
  vec2 uv = tex_coord;
  float r = length(uv);
  float edge_noise = fbm(uv * 2.6 + vec2(flame_phase * 1.7, 3.1));
  float ash_mask = 1.0 - smoothstep(0.70, 1.0, r + (edge_noise - 0.5) * 0.34);

  vec3 lit = environment_lighting(v_ground_normal, 0.2);
  vec3 ash_albedo =
      mix(vec3(0.04, 0.034, 0.03), vec3(0.11, 0.10, 0.092), smoothstep(0.35, 0.95, r));
  ash_albedo *= mix(0.8, 1.15, fbm(uv * 7.0 + flame_phase));
  vec3 colour = ash_albedo * lit;

  float bed_noise = fbm(uv * 3.4 + vec2(flame_phase * 2.3, 0.0));
  float bed = 1.0 - smoothstep(0.5, 0.72, r + (bed_noise - 0.5) * 0.28);
  float coal_cells = fbm(uv * 7.5 + vec2(flame_phase, u_time * 0.05));
  float cracks = smoothstep(0.50, 0.70, coal_cells);
  float pulse = 0.72 + 0.28 * sin(u_time * 2.3 + coal_cells * 9.0 + flame_phase * 3.0);
  float heat = bed * (0.35 + 0.65 * cracks) * pulse * u_glow_strength;
  vec3 charcoal = vec3(0.025, 0.017, 0.013) * lit;
  vec3 ember = fire_ramp(mix(0.40, 0.70, cracks * pulse), 0.0);
  colour = mix(colour, charcoal, bed);
  colour += ember * heat * clamp(intensity_val, 0.7, 1.4);

  return vec4(colour, ash_mask * 0.94);
}

vec4 shade_smoke() {
  float h = clamp(flame_height, 0.0, 1.0);
  float x = tex_coord.x * 2.0 - 1.0;
  float drift = fbm(vec2(x * 0.9 + flame_phase, h * 1.6 - u_time * 0.18));
  float column = 1.0 - smoothstep(0.18, 0.9, abs(x + (drift - 0.5) * 0.9));
  float puffs = smoothstep(
      0.30, 0.78, fbm(vec2(x * 1.7 + flame_phase * 2.0, h * 2.6 - u_time * 0.42)));
  float fade = smoothstep(0.0, 0.25, h) * (1.0 - smoothstep(0.45, 1.0, h));
  float alpha = column * puffs * fade * 0.26;

  vec3 lit = environment_lighting(vec3(0.0, 0.6, 0.8), 0.6);
  vec3 smoke = vec3(0.50, 0.48, 0.46) * lit;
  smoke += vec3(0.55, 0.24, 0.07) * pow(1.0 - h, 3.0) * 0.55 * u_glow_strength;
  return vec4(smoke, alpha);
}

vec4 shade_flame() {
  float h = clamp(flame_height, 0.0, 1.0);
  vec4 tongue = fire_tongue(tex_coord.x * 2.0 - 1.0,
                            h,
                            u_time * 1.35 + flame_phase * 5.0,
                            fract(flame_phase * 0.159),
                            0.0);
  float flicker = 0.9 + 0.1 * sin(u_time * 9.0 + flame_phase * 3.0 + h * 6.0);
  tongue.rgb *=
      flicker * mix(0.85, 1.0, u_glow_strength / 1.16) * clamp(intensity_val, 0.7, 1.4);
  return tongue;
}

void main() {
  vec4 result;
  if (v_part == 3) {
    float grain = soi_noise_95f501(tex_coord * 8.0 + flame_phase);
    vec3 stone = mix(vec3(0.19, 0.17, 0.15), vec3(0.38, 0.34, 0.28), grain);
    result = vec4(stone * environment_lighting(v_ground_normal, 0.2), 1.0);
  } else if (v_part == 1) {
    result = shade_hearth();
  } else if (v_part == 2) {
    result = shade_smoke();
  } else {
    result = shade_flame();
  }
  result.rgb = clamp(result.rgb, 0.0, 3.0);
  if (result.a < 0.004) {
    discard;
  }
  frag_color = vec4(result.rgb, clamp(result.a, 0.0, 1.0));
}
