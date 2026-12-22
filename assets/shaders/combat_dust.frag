#version 330 core
#include "noise.glsl"

in vec3 v_world_pos;
in vec3 v_normal;
in vec2 v_texcoord;
in vec3 v_local_pos;
in float v_intensity;
in float v_alpha;
in float v_lick;
in vec2 v_smoke_data;

out vec4 frag_color;

flat in vec4 v_center_radius;
flat in vec4 v_color_time;
flat in float v_span;
uniform int u_effect_type;
uniform vec3 u_camera_pos;

float inv_smoothstep(float edge0, float edge1, float x) {
  float lower_edge = min(edge0, edge1);
  float upper_edge = max(max(edge0, edge1), lower_edge + 0.00001);
  return 1.0 - smoothstep(lower_edge, upper_edge, x);
}

float soi_fireball_turbulence(vec3 p) {
  float value = 0.0;
  float amplitude = 0.5;
  for (int octave = 0; octave < 4; ++octave) {
    value += amplitude * soi_noise3(p);
    p *= 2.03;
    amplitude *= 0.5;
  }
  return value;
}

vec3 soi_fire_ramp(float temperature) {
  float t = clamp(temperature, 0.0, 1.0);
  vec3 soot = vec3(0.045, 0.030, 0.026);
  vec3 ember = vec3(0.62, 0.075, 0.012);
  vec3 orange = vec3(1.45, 0.42, 0.045);
  vec3 amber = vec3(2.30, 1.15, 0.18);
  vec3 white_hot = vec3(3.10, 2.45, 1.65);

  vec3 color = mix(soot, ember, smoothstep(0.02, 0.28, t));
  color = mix(color, orange, smoothstep(0.24, 0.56, t));
  color = mix(color, amber, smoothstep(0.54, 0.80, t));
  color = mix(color, white_hot, smoothstep(0.80, 1.0, t));
  return color;
}

void main() {
  vec3 effect_center = v_center_radius.xyz;
  float effect_radius = v_center_radius.w;
  vec3 dust_color = v_color_time.xyz;
  float effect_time = v_color_time.w;
  float effect_span = v_span;

  float noise1 = fract(sin(dot(v_texcoord * 10.0, vec2(12.9898, 78.233))) * 43758.5453);
  float noise2 =
      fract(sin(dot(v_texcoord * 15.0 + effect_time * 0.1, vec2(93.9898, 67.345))) *
            23421.631);
  float combined_noise = (noise1 + noise2) * 0.5;

  vec2 centered_uv = v_texcoord * 2.0 - 1.0;
  float dist_from_center = length(centered_uv);
  float particle_alpha = inv_smoothstep(0.3, 1.0, dist_from_center);

  float final_alpha = v_alpha * particle_alpha * (0.5 + 0.5 * combined_noise);

  vec3 color = dust_color;

  if (u_effect_type == 0) {
    float height_t = clamp(v_texcoord.y, 0.0, 1.0);

    float axis_radius = length(v_local_pos.xz);
    vec2 plan = v_local_pos.xz * 3.1;
    float grain = soi_fbm_23e5ab(
        plan + vec2(effect_time * 0.17, height_t * 2.2 - effect_time * 0.2));
    float fine = soi_fbm_23e5ab(plan * 2.3 +
                                vec2(11.0 - effect_time * 0.11, height_t * 6.0 + 5.0));
    float puff = clamp(((grain * 0.68 + fine * 0.32) - 0.22) * 2.4, 0.0, 1.0);
    float soft_edge = inv_smoothstep(0.46, 1.02, axis_radius);
    float ground_kiss = smoothstep(0.0, 0.10, height_t);
    float carve = 0.18 + 0.82 * puff;

    vec3 lit = dust_color * 1.16 + vec3(0.05, 0.04, 0.02);
    vec3 shade = dust_color * 0.42;
    color = mix(shade, lit, smoothstep(0.10, 0.90, height_t) * (0.50 + 0.50 * puff));
    color *= 0.86 + 0.28 * fine;

    float top_fade = 1.0 - smoothstep(0.45, 0.98, height_t);
    float dust_alpha = v_alpha * soft_edge * ground_kiss * carve * top_fade;
    frag_color = vec4(color, clamp(dust_alpha, 0.0, 0.52));
  } else if (u_effect_type == 1) {
    float seed = v_smoke_data.y;
    float across = v_texcoord.x * 2.0 - 1.0;
    float up = clamp(v_texcoord.y, 0.0, 1.0);
    float clock = effect_time * 1.35 + seed * 23.0;

    // Broad licks carry the tongue sideways, small ones tear its edge.
    float licks = soi_fbm_23e5ab(vec2(across * 1.1 + seed * 17.0, up * 1.8 - clock));
    float tears =
        soi_fbm_23e5ab(vec2(across * 3.0 - seed * 9.0, up * 3.6 - clock * 1.9));
    float bent = across + ((licks - 0.5) * 1.05 + (tears - 0.5) * 0.40) * up;
    float girth = 0.70 * pow(max(1.0 - up, 0.0), 0.72) * smoothstep(-0.05, 0.20, up);
    float depth = 1.0 - abs(bent) / max(girth, 0.02);
    depth += (tears - 0.5) * (0.35 + 1.25 * up) - 0.10 * up;

    float shape = smoothstep(0.02, 0.24, depth) * smoothstep(0.0, 0.07, up) *
                  (1.0 - smoothstep(0.84, 1.0, up)) *
                  (1.0 - smoothstep(0.86, 1.0, abs(across)));
    float heat =
        clamp(0.40 + 0.62 * depth - 0.34 * up + 0.16 * (licks - 0.5), 0.26, 0.92);
    color = soi_fire_ramp(heat);
    frag_color = vec4(color, clamp(shape * v_alpha * mix(0.92, 0.70, up), 0.0, 1.0));
  } else if (u_effect_type == 4) {
    float flame_height = clamp(v_texcoord.y, 0.0, 1.0);
    float axis_radius = length(v_local_pos.xz);
    float radius_factor = smoothstep(0.18, 2.8, effect_radius);

    float body_noise = soi_fbm_23e5ab(
        vec2(v_texcoord.x * 4.6 + 3.0,
             flame_height * 4.4 - effect_time * (1.5 + radius_factor * 0.18)));
    float curl_noise = soi_fbm_23e5ab(vec2(v_texcoord.x * 9.8 - effect_time * 0.75,
                                           flame_height * 7.6 - effect_time * 2.6));
    float ember_noise = soi_fbm_23e5ab(vec2(v_texcoord.x * 18.0 + effect_time * 0.55,
                                            flame_height * 18.0 - effect_time * 5.2));
    float soot_noise = soi_fbm_23e5ab(
        vec2(v_texcoord.x * 11.0 - effect_time * 0.25, flame_height * 13.0 + 6.0));

    vec3 white_hot = vec3(2.05, 1.62, 0.92);
    vec3 hot_core = vec3(1.78, 0.74, 0.11);

    vec3 orange_body = vec3(1.18, 0.38, 0.05);
    vec3 ember_red = vec3(0.62, 0.09, 0.02);
    vec3 smoke_tip = vec3(0.10, 0.085, 0.075);

    float heat = pow(max(0.0, 1.0 - flame_height), 1.7);
    float core_mask = inv_smoothstep(0.12, 0.82, axis_radius);
    color = mix(orange_body, ember_red, smoothstep(0.38, 1.0, flame_height));
    color = mix(color, hot_core, heat * (0.55 + 0.25 * body_noise));
    color = mix(
        color, white_hot, core_mask * pow(max(0.0, 1.0 - flame_height), 2.6) * 0.45);

    color = mix(color,
                smoke_tip,
                smoothstep(0.76, 1.0, flame_height) * (0.10 + 0.34 * soot_noise));

    float ember_band = smoothstep(0.05, 0.24, flame_height) *
                       (1.0 - smoothstep(0.22, 0.65, flame_height));
    float ember_sparks = pow(max(ember_noise - 0.73, 0.0) * 4.2, 2.8) * ember_band;
    color += vec3(2.0, 1.1, 0.28) * ember_sparks;
    color *= (0.82 + 0.22 * body_noise + 0.14 * curl_noise) * v_intensity *
             ((0.96 + 0.06 * radius_factor));

    float edge_soften = inv_smoothstep(0.03, 0.42, axis_radius);
    float height_fade = 1.0 - smoothstep(0.58, 0.97, flame_height);

    float tongues = smoothstep(0.18, 0.72, body_noise * 0.55 + curl_noise * 0.45);

    float solidity = 1.0 - smoothstep(0.04, 0.40, flame_height);
    float cut = mix(tongues * tongues * (tongues), 1.0, solidity * 0.80);

    float lick_fade =
        1.0 -
        smoothstep(mix(0.34, 0.86, v_lick), mix(0.62, 1.05, v_lick), flame_height);

    float flame_alpha = v_alpha * edge_soften * height_fade * cut * lick_fade *
                        (0.86 + 0.14 * curl_noise) * 0.66;

    color = clamp(color, 0.0, 2.8);
    frag_color = vec4(color, clamp(flame_alpha, 0.0, 1.0));
  } else if (u_effect_type == 2) {

    float height = v_texcoord.y;
    float angle_t = v_texcoord.x;
    float t = effect_time * 0.5;

    float chunk_count = 24.0;
    float chunk_id = floor(angle_t * chunk_count);
    float chunk_local = fract(angle_t * chunk_count);
    float chunk_hash = fract(sin(chunk_id * 127.1 + 311.7) * 43758.5453);

    float noise1 = fract(sin(dot(v_texcoord * 20.0 + t * 0.3, vec2(12.9898, 78.233))) *
                         43758.5453);
    float noise2 =
        fract(sin(dot(v_texcoord * 45.0 + chunk_id, vec2(93.989, 67.345))) * 23421.6);
    float combined_noise = mix(noise1, noise2, 0.5);

    vec3 dust_dark = vec3(0.35, 0.30, 0.22);
    vec3 dust_mid = vec3(0.55, 0.48, 0.38);
    vec3 dust_light = vec3(0.75, 0.68, 0.55);
    vec3 rock_dark = vec3(0.25, 0.22, 0.18);
    vec3 rock_mid = vec3(0.40, 0.36, 0.30);

    float is_rock = step(0.6, chunk_hash) * step(height, 0.5);

    if (is_rock > 0.5) {
      color = mix(rock_dark, rock_mid, combined_noise);
      color *= 0.85 + 0.15 * sin(t * 5.0 + chunk_id);
    } else {
      if (height < 0.25) {
        color = mix(dust_dark, dust_mid, height / 0.25);
      } else if (height < 0.6) {
        color = mix(dust_mid, dust_light, (height - 0.25) / 0.35);
      } else {
        color = mix(dust_light, vec3(0.9, 0.85, 0.75), (height - 0.6) / 0.4);
      }

      float billow = 0.9 + 0.1 * sin(t * 2.0 + chunk_id * 1.5 + height * 4.0);
      color *= billow;
    }

    color *= 0.9 + 0.2 * combined_noise;

    vec3 debris_tint = max(dust_color, vec3(0.03));
    float debris_luma = dot(debris_tint, vec3(0.30, 0.59, 0.11));
    color *=
        mix(vec3(1.0), clamp(debris_tint / max(debris_luma, 0.05), 0.35, 1.9), 0.75);

    float phase = smoothstep(0.0, 0.15, t);
    float decay = 1.0 - smoothstep(2.5, 5.0, t);

    float core_glow = (1.0 - height) * (1.0 - smoothstep(0.0, 0.4, t)) * 0.5;
    color += vec3(1.0, 0.8, 0.4) * core_glow;

    color *= v_intensity * 1.1;

    float chunk_fade =
        smoothstep(0.0, 0.15, chunk_local) * inv_smoothstep(0.85, 1.0, chunk_local);
    float density = 0.5 + 0.5 * (1.0 - height);

    float radial = length(v_world_pos.xz - effect_center.xz) / max(effect_radius, 0.01);
    float radial_fade = 1.0 - smoothstep(0.8, 2.0, radial);

    float impact_alpha =
        v_alpha * chunk_fade * density * radial_fade * (0.8 + 0.2 * combined_noise);

    impact_alpha = clamp(impact_alpha * 1.3, 0.0, 0.95);

    color = clamp(color, 0.0, 1.5);
    frag_color = vec4(color, impact_alpha);
  } else if (u_effect_type == 3) {

    vec3 shell_dir = normalize(v_local_pos);
    vec3 view_dir = normalize(u_camera_pos - v_world_pos);

    float facing = clamp(dot(normalize(v_normal), view_dir), 0.0, 1.0);
    float core = pow(facing, 1.55);

    float detail_scale = mix(1.0, 2.3, smoothstep(0.12, 1.10, effect_radius));
    vec3 roll = shell_dir * 2.7 * detail_scale - vec3(0.0, effect_time * 1.15, 0.0);
    float body = soi_fireball_turbulence(roll);
    float detail =
        soi_fireball_turbulence(shell_dir * 6.9 * detail_scale +
                                vec3(effect_time * 0.7, -effect_time * 2.1, 0.0));
    float soot_noise =
        soi_fireball_turbulence(shell_dir * 1.9 * detail_scale +
                                vec3(-effect_time * 0.3, effect_time * 0.2, 4.0));

    float caller_heat = dot(dust_color, vec3(0.30, 0.55, 0.15)) + 0.35 * dust_color.b;
    float feed = 1.0 - smoothstep(-0.75, 0.55, shell_dir.y);
    float temperature = clamp(core * (0.52 + 0.48 * body) + 0.24 * detail - 0.16 +
                                  (caller_heat - 0.52) * 0.58 + 0.14 * feed,
                              0.0,
                              1.0);
    color = soi_fire_ramp(temperature);

    color *= mix(1.0, 0.74 + 0.48 * detail, smoothstep(0.32, 0.88, temperature));

    float crown = smoothstep(-0.10, 0.95, shell_dir.y);
    float soot_mask = (1.0 - core * 0.75) * smoothstep(0.22, 0.78, soot_noise) *
                      mix(0.35, 1.35, crown) *
                      (1.0 - 0.55 * smoothstep(0.55, 0.95, temperature));
    soot_mask = clamp(soot_mask, 0.0, 1.0);
    color = mix(color, vec3(0.045, 0.035, 0.032), soot_mask * 0.92);

    float sparks = pow(max(detail - 0.68, 0.0) * 3.4, 2.4);
    color += vec3(2.9, 1.35, 0.34) * sparks * (0.30 + 0.70 * core);

    color *= mix(
        vec3(1.0), clamp(dust_color * 1.5 + vec3(0.30, 0.24, 0.18), 0.45, 1.55), 0.32);
    color *= v_intensity * (0.94 + 0.06 * sin(effect_time * 17.0 + body * 6.0));

    float thickness = pow(facing, 1.9);
    float dissolve = smoothstep(0.16, 0.62, body * 0.62 + detail * 0.38);
    float fireball_alpha =
        clamp(v_alpha * thickness * mix(0.22, 1.0, dissolve) *
                  (0.24 + 0.76 * smoothstep(0.04, 0.72, temperature) + sparks * 0.30) *
                  (1.0 - soot_mask * 0.30),
              0.0,
              0.86);
    color = clamp(color, 0.0, 4.0) * fireball_alpha;
    frag_color = vec4(color, fireball_alpha);
  } else if (u_effect_type == 7) {
    float age = v_smoke_data.x;
    float seed = v_smoke_data.y;
    vec2 uv = v_texcoord * 2.0 - 1.0;

    vec2 flow = vec2(seed * 19.0, seed * 31.0 - age * 1.8);
    float body = soi_fbm_23e5ab(uv * 2.1 + flow);
    float detail = soi_fbm_23e5ab(uv * 4.3 + flow + vec2(age * 0.6, 7.0));
    vec2 warped = uv + vec2(body - 0.5, detail - 0.5) * 0.32;
    float envelope = 1.0 - smoothstep(0.12, 1.0, length(warped));

    float edge = 1.0 - smoothstep(0.72, 1.0, max(abs(uv.x), abs(uv.y)));
    float wisps = smoothstep(0.18, 0.72, body * 0.7 + detail * 0.3);
    float alpha = v_alpha * envelope * edge * (0.35 + 0.65 * wisps);

    color = dust_color * mix(0.88, 1.08, age);
    frag_color = vec4(color, alpha);
  } else if (u_effect_type == 5) {
    float along = v_texcoord.x;
    float across = abs(v_texcoord.y * 2.0 - 1.0);
    float hot = 1.0 - smoothstep(0.0, 0.115, effect_time);
    vec3 core = mix(dust_color * 2.30, vec3(3.2, 2.95, 2.44), hot * 0.52);
    vec3 radiance = mix(dust_color, core, smoothstep(0.05, 0.82, along));
    float edge = 1.0 - smoothstep(0.34, 1.0, across);
    float energy = v_alpha * edge * mix(0.35 + hot * 0.45, 1.0, along);
    // This pass uses GL_ONE for the source, so RGB must fade with coverage.
    frag_color = vec4(radiance * energy, clamp(energy * 0.45, 0.0, 0.8));
  } else if (u_effect_type == 6) {
    float t = clamp(effect_time, 0.0, 1.0);
    float across = clamp(v_texcoord.y, 0.0, 1.0);
    float along = effect_span < 0.0 ? 1.0 - v_texcoord.x : v_texcoord.x;
    bool ring = abs(effect_span) >= 0.999;
    vec3 accent = max(dust_color, vec3(0.03));

    float head = smoothstep(0.0, 0.36, t);
    float tail = smoothstep(0.22, 1.0, t) * 0.96;
    float aa = max(fwidth(along), 0.002);
    float wipe = smoothstep(tail - aa, tail + 0.12 + aa, along) *
                 (1.0 - smoothstep(head - 0.018 - aa, head + aa, along));
    float ends = smoothstep(0.0, 0.045, along) * (1.0 - smoothstep(0.965, 1.0, along));
    float edge_aa = max(fwidth(across), 0.004);
    float cutting_edge = exp(-pow((across - 0.87) / (0.035 + edge_aa), 2.0));
    float halo = exp(-pow((across - 0.78) / 0.22, 2.0));
    float inner_fade = smoothstep(0.02, 0.38, across);
    float outer_fade = 1.0 - smoothstep(0.94, 1.0, across);
    float wake_noise = soi_noise_3d41e6(vec2(along * 19.0 - t * 6.0, across * 5.0));
    float dissolve = smoothstep(t * 0.44, 0.48 + t * 0.30, wake_noise);
    float filaments =
        pow(0.5 + 0.5 * sin(across * 74.0 + along * 13.0 - t * 8.0), 10.0);
    float wake = inner_fade * outer_fade * dissolve * (0.10 + filaments * 0.24);
    float head_glint = exp(-pow((along - head + 0.045) / 0.07, 2.0));

    vec3 edge_color = mix(accent * 2.6, vec3(3.8, 3.9, 4.1), 0.72);
    vec3 wake_color = mix(accent, vec3(0.38, 0.62, 1.0), 0.23);
    vec3 radiance = edge_color * cutting_edge * (0.70 + head_glint * 0.75) +
                    accent * halo * 0.48 + wake_color * wake;
    float coverage = wipe * ends;
    float opacity = cutting_edge * 0.85 + halo * 0.20 + wake * 0.22;
    if (ring) {
      float fracture = 0.72 + 0.28 * sin(v_texcoord.x * 75.3982237 + t * 9.0);
      radiance = accent * (cutting_edge * 2.5 + halo * 0.40) * fracture;
      coverage = smoothstep(0.0, 0.05, t);
      opacity = cutting_edge * 0.65 + halo * 0.12;
    }
    float energy = coverage * v_alpha;
    frag_color = vec4(min(radiance, vec3(5.0)) * energy,
                      clamp(opacity * energy * 0.24, 0.0, 0.40));

  } else if (u_effect_type == 8) {
    float across = abs(v_texcoord.x * 2.0 - 1.0);
    float core = exp(-pow(across / 0.13, 2.0));
    float sheath = exp(-pow(across / 0.34, 2.0));
    float glow = pow(max(1.0 - across, 0.0), 2.2);
    vec3 radiance = vec3(4.4, 4.6, 5.0) * core + dust_color * 2.4 * sheath +
                    dust_color * 0.55 * glow;
    frag_color = vec4(radiance * v_alpha,
                      clamp((core * 0.9 + sheath * 0.35) * v_alpha, 0.0, 0.92));
  } else {

    color = dust_color;
    frag_color = vec4(color, final_alpha * 0.6);
  }
}
