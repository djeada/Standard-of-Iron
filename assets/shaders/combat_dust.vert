#version 330 core
#include "frame_data.glsl"
#include "noise.glsl"

layout(location = 0) in vec3 a_position;
layout(location = 1) in vec3 a_normal;
layout(location = 2) in vec2 a_texcoord;

layout(location = 3) in mat4 a_mvp;
layout(location = 7) in mat4 a_model;
layout(location = 11) in vec4 a_center_radius;
layout(location = 12) in vec4 a_color_time;
layout(location = 13) in vec2 a_intensity_span;

flat out vec4 v_center_radius;
flat out vec4 v_color_time;
uniform int u_effect_type;
uniform vec3 u_camera_pos;

out vec3 v_world_pos;
out vec3 v_normal;
out vec2 v_texcoord;
out vec3 v_local_pos;
out float v_intensity;
out float v_alpha;
out float v_lick;
out vec2 v_smoke_data;

float inv_smoothstep(float edge0, float edge1, float x) {
  float lower_edge = min(edge0, edge1);
  float upper_edge = max(max(edge0, edge1), lower_edge + 0.00001);
  return 1.0 - smoothstep(lower_edge, upper_edge, x);
}

float soi_fbm3_fireball(vec3 p) {
  float value = 0.0;
  float amplitude = 0.5;
  for (int octave = 0; octave < 3; ++octave) {
    value += amplitude * soi_noise3(p);
    p *= 2.07;
    amplitude *= 0.5;
  }
  return value;
}

// The path of a bolt at height t: straight legs between random corners, bent
// again at three finer scales, and pinned to the point it strikes.
vec3 soi_bolt_point(float t, float seed) {
  vec2 bend = vec2(0.0);
  float reach = 0.062;
  float corners = 6.0;
  for (int scale = 0; scale < 4; ++scale) {
    float at = t * corners;
    float corner = floor(at);
    vec2 here = vec2(soi_hash12_dbdbc1(vec2(corner, seed)),
                     soi_hash12_dbdbc1(vec2(corner, seed + 31.7)));
    vec2 next = vec2(soi_hash12_dbdbc1(vec2(corner + 1.0, seed)),
                     soi_hash12_dbdbc1(vec2(corner + 1.0, seed + 31.7)));
    bend += (mix(here, next, fract(at)) - 0.5) * 2.0 * reach;
    reach *= 0.46;
    corners *= 2.35;
    seed += 5.3;
  }
  bend *= smoothstep(0.0, 0.16, t);
  return vec3(bend.x, t, bend.y);
}

// One piece of what a weapon struck loose: chips, large and small, under a breath of
// dust. They fly on, fall and stay where they land. Worked out in metres of the world
// and handed back in the axes of the model.
vec3 soi_spatter_corner(
    vec3 from, vec3 color, float size, float time, float force, float height) {
  const int k_large = 12;
  const int k_puffs = 3;
  const float k_pieces = 32.0;
  const float k_drag = 1.5;
  int piece = int(a_normal.x * k_pieces + 0.5);
  vec2 cell = floor(from.xz * 37.0) + floor(from.y * 53.0);
  vec4 roll = vec4(soi_hash12_dbdbc1(cell + vec2(piece * 3, 1.7)),
                   soi_hash12_dbdbc1(cell + vec2(piece * 5, 5.3)),
                   soi_hash12_dbdbc1(cell + vec2(piece * 7, 9.1)),
                   soi_hash12_dbdbc1(cell + vec2(piece * 11, 3.9)));
  mat3 axes = mat3(a_model) / size;
  float grown = size / 0.30;
  vec3 aside = axes[1] * (roll.y - 0.5) + axes[2] * (roll.x - 0.5);

  vec3 at;
  vec3 along;
  vec2 half_size;
  float age;
  float kind;
  if (piece >= k_large && piece < k_large + k_puffs) {
    kind = 0.0;
    age = time / mix(0.18, 0.30, roll.z);
    along = normalize(axes[0] + aside * 1.4);
    at = along * (0.02 + (1.0 - exp(-10.0 * time)) * mix(0.08, 0.22, roll.w));
    half_size = vec2(mix(0.04, 0.15, sqrt(min(age, 1.0))));
    v_alpha = 0.55 * smoothstep(0.0, 0.08, age) * pow(max(1.0 - age, 0.0), 1.5);
  } else {
    kind = 1.0;
    age = time / mix(0.42, 0.85, roll.z);
    vec3 thrown = normalize(axes[0] + aside * 1.7) * mix(0.8, 3.4, roll.w * roll.w) +
                  vec3(0.0, mix(0.2, 1.2, roll.y), 0.0);
    float falls = max(height - 0.008, 0.0) / grown;
    float lands = (thrown.y + sqrt(thrown.y * thrown.y + 19.62 * falls)) / 9.81;
    float flown = min(time, lands);
    float left = exp(-k_drag * flown);
    vec3 level = vec3(thrown.x, 0.0, thrown.z);
    at = level * (1.0 - left) / k_drag;
    at.y = thrown.y * flown - 4.905 * flown * flown;
    // It turns over as it goes.
    float turned = roll.z * 6.28 + mix(9.0, 26.0, roll.x) * flown;
    along = axes[2] * cos(turned) + axes[1] * sin(turned);
    half_size.x =
        piece < k_large ? mix(0.016, 0.040, roll.x) : mix(0.004, 0.013, roll.x);
    half_size.y = half_size.x * mix(0.35, 0.90, abs(sin(turned * 0.7 + roll.y * 6.0)));
    // A light blow throws fewer of them.
    bool thrown_at_all = roll.y < 0.35 + 0.65 * force;
    v_alpha = thrown_at_all ? 1.0 - smoothstep(0.72, 1.0, age) : 0.0;
    // What flies past the lens would lie over the whole fight.
    v_alpha *= smoothstep(0.45, 1.0, length(u_camera_pos - (from + at * grown)));
  }
  if (age >= 1.0 || v_alpha <= 0.0) {
    v_alpha = 0.0;
    half_size = vec2(0.0);
  }
  v_alpha *= min(force, 1.0);
  v_smoke_data = vec2(kind + min(age, 0.999), roll.x);

  vec3 across = cross(along, u_camera_pos - from);
  across *= inversesqrt(max(dot(across, across), 1.0e-8));
  vec3 corner =
      along * a_position.x * half_size.x + across * a_position.y * half_size.y;
  return (at + corner) * grown * axes / size;
}

void main() {
  v_center_radius = a_center_radius;
  v_color_time = a_color_time;
  vec3 effect_center = a_center_radius.xyz;
  float effect_radius = a_center_radius.w;
  float effect_time = a_color_time.w;
  float effect_intensity = a_intensity_span.x;
  float effect_span = a_intensity_span.y;

  vec3 pos = a_position;
  v_lick = 0.0;
  v_smoke_data = vec2(0.0);

  vec3 world_pos = (a_model * vec4(pos, 1.0)).xyz;
  vec3 to_center = world_pos - effect_center;
  float dist = length(to_center.xz);
  float normalized_dist = dist / max(effect_radius, 0.001);

  if (u_effect_type == 0) {
    float height_t = clamp(a_texcoord.y, 0.0, 1.0);
    float angle_t = a_texcoord.x;
    float angle = angle_t * 6.28318;

    vec2 ring = vec2(cos(angle), sin(angle));
    float body_noise = soi_fbm_23e5ab(
        ring * 1.9 + vec2(effect_time * 0.13, height_t * 2.4 - effect_time * 0.21));
    float curl_noise = soi_fbm_23e5ab(
        ring * 3.7 + vec2(7.0 - effect_time * 0.09, height_t * 4.6 + 3.0));

    float swirl = effect_time * 0.32 + height_t * 1.35;
    vec2 dir = vec2(cos(angle + swirl), sin(angle + swirl));

    float dome = 0.26 + 0.74 * sqrt(max(0.0, 1.0 - height_t * height_t));
    float lobe = 0.88 + 0.17 * body_noise + 0.08 * curl_noise;
    pos.xz = dir * dome * lobe;

    pos.y = height_t * 0.52 * (0.86 + 0.24 * body_noise);
    pos.y += 0.03 * sin(effect_time * 0.9 + angle * 2.0);

    float mound = smoothstep(0.0, 0.30, height_t) *
                  (1.0 - 0.62 * smoothstep(0.58, 1.0, height_t));
    float breathe = 0.86 + 0.14 * sin(effect_time * 0.8 + body_noise * 3.1);
    v_alpha = clamp(mound * breathe * effect_intensity * 0.92, 0.0, 1.05);
  } else if (u_effect_type == 1) {
    // A few upright tongues of flame round one foot, each turned to the eye.
    float slot = a_normal.x;
    vec2 cell = floor(effect_center.xz * 5.0);
    float seed = soi_hash12_dbdbc1(vec2(slot * 73.0, 1.7) + cell);
    float spread = soi_hash12_dbdbc1(vec2(slot * 41.0, 5.3) + cell);
    float stature = soi_hash12_dbdbc1(vec2(slot * 29.0, 9.1) + cell);
    float turn = seed * 6.2831853;
    vec3 foot = vec3(cos(turn), 0.0, sin(turn)) * 0.62 * sqrt(spread);
    vec3 to_eye = u_camera_pos - effect_center;
    to_eye.y = 0.0;
    vec3 ahead = normalize(to_eye + vec3(0.0001, 0.0, 0.0));
    vec3 right = vec3(ahead.z, 0.0, -ahead.x);
    float middle = 1.0 - spread;
    float width = mix(0.50, 0.86, stature);
    float tall = mix(1.05, 2.25, stature * 0.55 + middle * 0.45) *
                 (0.92 + 0.08 * sin(effect_time * 5.3 + turn * 3.0));
    pos = foot + right * a_position.x * width +
          vec3(0.0, (a_position.y * 0.5 + 0.5) * tall - 0.06, 0.0);
    if (slot > 0.36) {
      pos = vec3(0.0);
    }
    v_smoke_data = vec2(slot, seed);
    v_alpha = clamp(effect_intensity, 0.0, 1.0);
  } else if (u_effect_type == 4) {
    float height = clamp(a_texcoord.y, 0.0, 1.0);
    float angle_t = a_texcoord.x;
    float angle = angle_t * 6.28318;
    float radius_factor = smoothstep(0.18, 2.8, effect_radius);

    float flow_noise =
        soi_fbm_23e5ab(vec2(angle_t * 3.6 + 4.0,
                            height * 3.8 - effect_time * (1.2 + radius_factor * 0.15)));
    float curl_noise =
        soi_fbm_23e5ab(vec2(angle_t * 7.8 - effect_time * 0.65,
                            height * 6.3 - effect_time * (2.2 + radius_factor * 0.25)));
    float detail_noise = soi_fbm_23e5ab(
        vec2(angle_t * 14.5 + curl_noise * 0.6, height * 12.0 - effect_time * 3.2));

    float lobe = 0.78 + 0.27 * sin(angle * 3.0 + effect_time * 2.1 + flow_noise * 2.4) +
                 0.13 * sin(angle * 6.0 - effect_time * 3.2 + detail_noise * 3.14159);

    float lick_seed = soi_fbm_23e5ab(vec2(angle_t * 6.5 + 11.0, effect_time * 0.85));
    float lick_fast =
        soi_fbm_23e5ab(vec2(angle_t * 13.0 - 4.0, effect_time * 2.10 + 2.0));
    float lick = clamp(lick_seed * 0.62 + lick_fast * 0.38, 0.0, 1.0);
    float reach = mix(0.28, 1.75, lick);

    float base_pinch = mix(0.30, 1.0, smoothstep(0.0, 0.20, height));
    float taper = mix(0.40, 0.035, pow(height, 0.52)) * base_pinch;

    taper *= mix(0.42, 1.34, lick_fast);
    float smoke_expand = smoothstep(0.58, 1.0, height) * 0.02;
    float radial_scale =
        max(0.06, taper * (0.82 + 0.28 * flow_noise) * lobe + smoke_expand);
    pos.xz *= radial_scale;

    vec2 drift_dir = vec2(cos(angle + (curl_noise - 0.5) * 1.1),
                          sin(angle + (curl_noise - 0.5) * 1.1));
    float sway = (sin(effect_time * 3.1 + height * 4.8 + flow_noise * 2.5) * 0.11 +
                  (curl_noise - 0.5) * 0.28) *
                 (0.06 + height * height * 0.52) * (0.42 + 0.10 * radius_factor);
    pos.x += drift_dir.x * sway;
    pos.z += drift_dir.y * sway;

    float lift = mix(1.35, 1.95, radius_factor) + height * (0.12 + 0.14 * flow_noise);
    pos.y *= lift * reach;
    pos.y += (detail_noise - 0.5) * 0.04 * (0.2 + height * height) +
             smoothstep(0.58, 1.0, height) * (0.03 + 0.03 * curl_noise);

    v_lick = lick;

    float base_mask = smoothstep(0.0, 0.17, height);
    float tip_fade = 1.0 - smoothstep(0.70, 0.98, height + (detail_noise - 0.5) * 0.12);
    float radius_from_axis = length(pos.xz);
    float side_fade = 1.0 - smoothstep(0.18, 0.48, radius_from_axis);
    float flicker =
        0.90 + 0.10 * sin(effect_time * 10.5 + angle * 4.0 + detail_noise * 4.5);
    v_alpha = clamp(base_mask * tip_fade * side_fade * flicker * effect_intensity *
                        mix(1.05, 1.35, 1.0 - height),
                    0.0,
                    1.0);
  } else if (u_effect_type == 2) {

    float height = a_texcoord.y;
    float angle_t = a_texcoord.x;
    float angle = angle_t * 6.28318;
    float t = effect_time;

    float phase = smoothstep(0.0, 0.15, t);
    float decay = 1.0 - smoothstep(2.5, 5.0, t);
    float life = phase * decay;

    float chunk_id = floor(angle_t * 24.0);
    float chunk_hash = fract(sin(chunk_id * 127.1 + 311.7) * 43758.5453);
    float chunk_speed = 0.7 + chunk_hash * 0.6;
    float chunk_angle_offset = (chunk_hash - 0.5) * 0.4;

    float ejection_angle = angle + chunk_angle_offset;
    vec2 dir = vec2(cos(ejection_angle), sin(ejection_angle));

    float base_spread = mix(0.3, 2.2, height);
    float time_spread = t * chunk_speed * 1.8;
    float spread = base_spread + time_spread * (0.6 + 0.4 * chunk_hash);

    float turbulence = sin(t * 3.5 + chunk_id * 2.1) * 0.15 * (1.0 - height);
    vec2 perp = vec2(-dir.y, dir.x);
    pos.xz += dir * spread + perp * turbulence;

    float initial_velocity = 4.5 + 2.0 * chunk_hash;
    float gravity_accel = 9.8;
    float upward = height * initial_velocity * t - 0.5 * gravity_accel * t * t;
    upward = max(upward, -0.3);

    float dust_rise = (1.0 - height) * 0.8 * t * decay;
    pos.y += upward + dust_rise;

    float rotation = t * (2.0 + chunk_hash * 3.0);
    float wobble = sin(rotation) * 0.1 * height;
    pos.x += wobble * dir.y;
    pos.z -= wobble * dir.x;

    float radial = length(pos.xz);
    float radial_fade = 1.0 - smoothstep(1.5, 3.0, radial);

    float height_fade =
        smoothstep(0.0, 0.1, height) * (1.0 - smoothstep(0.7, 1.0, height));

    float dust_density = (1.0 - height) * 0.6 + 0.4;

    float flicker = 0.85 + 0.15 * sin(t * 8.0 + chunk_id * 4.0);

    v_alpha = clamp(life * radial_fade * height_fade * dust_density * flicker *
                        effect_intensity * 1.2,
                    0.0,
                    1.0);
  } else if (u_effect_type == 7) {

    vec2 hearth_cell = floor(effect_center.xz * 3.0);
    float hearth = soi_hash12_dbdbc1(hearth_cell + vec2(0.37, 0.91));
    float slot = a_normal.x;
    float clock = effect_time * mix(0.085, 0.115, hearth) + slot;
    float age = fract(clock);

    float seed = soi_hash12_dbdbc1(vec2(slot * 73.0, floor(clock)) + hearth_cell);
    float phase = seed * 6.2831853;
    float rise = age * mix(2.5, 3.2, hearth);
    float travel = age * age;
    vec2 wind = vec2(0.85, 0.38);
    vec2 curl = vec2(sin(age * 7.0 + phase), cos(age * 5.0 + phase));
    vec3 center = vec3(0.0, rise, 0.0);
    center.xz = wind * travel * mix(1.0, 1.7, hearth) + curl * (0.025 + 0.22 * travel);

    float width = mix(0.11, 0.62, pow(age, 0.85)) * mix(0.8, 1.2, seed);
    vec3 to_eye = normalize(u_camera_pos - effect_center + vec3(0.0, 0.0001, 0.0));
    vec3 reference = abs(to_eye.y) > 0.98 ? vec3(0.0, 0.0, 1.0) : vec3(0.0, 1.0, 0.0);
    vec3 right = normalize(cross(reference, to_eye));
    vec3 up = cross(to_eye, right);
    float turn = sin(phase + age * 2.0) * 0.65;
    vec2 corner = mat2(cos(turn), sin(turn), -sin(turn), cos(turn)) * a_position.xy;
    pos = center + right * corner.x * width + up * corner.y * width * 1.35;

    float birth = smoothstep(0.0, 0.10, age);
    float disperse = 1.0 - smoothstep(0.25, 1.0, age);
    v_alpha = birth * disperse * effect_intensity * mix(0.27, 0.36, seed);
    v_smoke_data = vec2(age, seed);
  } else if (u_effect_type == 5) {
    // Each ray is a hot fleck with a short, cooling tail. All four vertices
    // share a_normal, so their launch speed and lifetime agree.
    float seed = soi_hash12_dbdbc1(a_normal.xz * 61.7);
    float duration = mix(0.135, 0.24, seed);
    float age = clamp(effect_time / duration, 0.0, 1.0);
    float flight = age * (2.0 - age);
    float along = a_texcoord.x;
    float head = mix(0.32, 1.28, flight) * mix(0.74, 1.06, seed);
    float streak = min(head, mix(0.42, 0.055, flight));
    float distance_along = head - (1.0 - along) * streak;
    vec3 axis = a_normal;
    vec3 eye = transpose(mat3(a_model)) * (u_camera_pos - effect_center);
    vec3 side = cross(axis, eye);
    side *= inversesqrt(max(dot(side, side), 1.0e-8));
    float width = length(a_position - axis * dot(axis, a_position));
    width *= mix(1.38, 0.58, flight);
    pos = axis * distance_along + side * (a_texcoord.y * 2.0 - 1.0) * width;
    float seconds = max(0.0, effect_time - (1.0 - along) * 0.022);
    pos.y -= 4.905 * seconds * seconds / max(0.12, effect_radius);
    v_alpha = (1.0 - smoothstep(0.14, 1.0, age)) * effect_intensity;
  } else if (u_effect_type == 6) {
    // A ring running out over the ground.
    float t = clamp(effect_time, 0.0, 1.0);
    float angle = (a_texcoord.x - 0.5) * 6.28318530718;
    float radius = 1.0 - (1.0 - a_texcoord.y) * 0.28;
    float grow = mix(0.28, 1.12, 1.0 - pow(1.0 - t, 2.0));
    pos = vec3(sin(angle), 0.0, cos(angle)) * radius * grow;
    v_alpha = clamp((1.0 - smoothstep(0.12, 0.88, t)) * effect_intensity, 0.0, 1.0);
  } else if (u_effect_type == 8) {
    float ribbon = a_position.x;
    float t = a_position.y;
    float seed = soi_hash12_dbdbc1(effect_center.xz * 7.13) * 61.0 + effect_time * 17.9;
    vec3 here;
    vec3 ahead;
    float thickness = 1.0;
    if (ribbon < 0.5) {
      here = soi_bolt_point(t, seed);
      ahead = soi_bolt_point(t + 0.006, seed);
      thickness = mix(1.25, 0.75, t);
      // The bolt comes out of a dark sky rather than starting at a hard end.
      v_alpha = effect_intensity * (1.0 - smoothstep(0.70, 1.0, t));
    } else {
      float roll = soi_hash12_dbdbc1(vec2(ribbon * 3.7, seed));
      float turn = soi_hash12_dbdbc1(vec2(ribbon * 5.1, seed + 9.0)) * 6.28318;
      float fork = mix(0.16, 0.80, (ribbon - 1.0 + roll) / 6.0);
      vec3 reach = vec3(cos(turn) * mix(0.10, 0.26, roll),
                        -mix(0.05, 0.17, roll),
                        sin(turn) * mix(0.10, 0.26, roll));
      vec3 root = soi_bolt_point(fork, seed);
      vec3 bent = soi_bolt_point(t, seed + ribbon * 11.0);
      vec3 bent_ahead = soi_bolt_point(t + 0.02, seed + ribbon * 11.0);
      here = root + reach * t + vec3(bent.x, bent.z * 0.5, bent.z) * 0.42;
      ahead = root + reach * (t + 0.02) +
              vec3(bent_ahead.x, bent_ahead.z * 0.5, bent_ahead.z) * 0.42;
      thickness = mix(0.62, 0.16, t);
      v_alpha = effect_intensity * 0.62 * (1.0 - t * 0.85);
    }
    vec3 eye =
        transpose(mat3(a_model)) * (u_camera_pos - (a_model * vec4(here, 1.0)).xyz);
    vec3 edge = cross(ahead - here, eye);
    edge *= inversesqrt(max(dot(edge, edge), 1.0e-12));
    pos = here + edge * a_position.z * thickness * 2.6 * effect_span /
                     max(effect_radius, 0.01);
  } else if (u_effect_type == 9) {
    pos = soi_spatter_corner(effect_center,
                             a_color_time.xyz,
                             effect_radius,
                             effect_time,
                             effect_intensity,
                             effect_span);
  } else {
    vec3 normal_dir = normalize(a_normal);

    vec3 roll = normal_dir * 2.4 - vec3(0.0, effect_time * 1.05, 0.0);
    float body_noise = soi_fbm3_fireball(roll);
    float detail_noise = soi_fbm3_fireball(
        normal_dir * 5.6 + vec3(effect_time * 0.6, -effect_time * 1.9, 3.0));

    float lobe_noise =
        soi_fbm3_fireball(normal_dir * 1.15 + vec3(0.0, -effect_time * 0.42, 7.0));
    float pulse = 0.94 + 0.06 * sin(effect_time * 8.0 + body_noise * 3.14159);

    float shell_offset = (lobe_noise - 0.5) * 0.46 + (body_noise - 0.5) * 0.26 +
                         (detail_noise - 0.5) * 0.13 - 0.04;
    pos += normal_dir * shell_offset * pulse;

    // The top and bottom vertices have no horizontal tangent.
    vec3 tangent = vec3(-normal_dir.z, 0.0, normal_dir.x);
    if (dot(tangent, tangent) < 1.0e-6) {
      tangent = vec3(1.0, 0.0, 0.0);
    } else {
      tangent = normalize(tangent);
    }
    vec3 bitangent = normalize(cross(normal_dir, tangent));
    pos += tangent * (detail_noise - 0.5) * 0.07 * pulse;
    pos += bitangent * (body_noise - 0.5) * 0.06 * pulse;

    float rise = smoothstep(-0.85, 1.0, normal_dir.y);
    float crown = smoothstep(0.05, 1.0, normal_dir.y);
    float belly = 1.0 - smoothstep(-1.0, 0.15, normal_dir.y);

    pos.y += (0.16 + 0.13 * body_noise) * rise + 0.14 * crown;
    pos.y -= 0.10 * belly;
    pos.xz *= mix(0.72, 1.18, rise) * (1.0 + 0.10 * lobe_noise);

    pos.xz += normalize(pos.xz + vec2(1.0e-4)) * crown * (0.06 + 0.10 * lobe_noise);

    v_alpha = clamp((0.55 + 0.45 * body_noise) * effect_intensity, 0.0, 1.3);
  }

  v_local_pos = pos;
  v_world_pos = (a_model * vec4(pos, 1.0)).xyz;
  v_normal = normalize(mat3(a_model) * a_normal);
  v_texcoord = a_texcoord;
  v_intensity = effect_intensity;

  gl_Position = soi_stable_depth(a_mvp * vec4(pos, 1.0));
}
