#version 330 core

layout(location = 0) in vec3 a_position;
layout(location = 1) in vec3 a_normal;
layout(location = 2) in vec2 a_tex_coord;

layout(location = 3) in vec4 a_instance_model_col0;
layout(location = 4) in vec4 a_instance_model_col1;
layout(location = 5) in vec4 a_instance_model_col2;
layout(location = 6) in vec4 a_instance_palette0;
layout(location = 7) in vec4 a_instance_palette1;
layout(location = 8) in vec4 a_instance_state;
layout(location = 9) in vec4 a_instance_palette2;
layout(location = 10) in vec4 a_instance_palette3;

// The root of half the color, which leaves dark colors as exact as light ones.
layout(location = 11) in vec3 a_part_color;
layout(location = 12) in vec4 a_part_material;

#include "cloth_frame.glsl"
#include "environment_lighting.glsl"
#include "frame_data.glsl"

out vec3 v_normal;
out vec2 v_tex_coord;
out vec3 v_world_pos;
flat out vec3 v_instance_color;
flat out float v_instance_alpha;
flat out int v_material_id;
flat out float v_ground_height;
flat out vec4 v_instance_tint;

// FarmMesh tags flexible blades, stems and ears with U = -1.
const float k_flexible_plant_u = -1.0;
const int k_material_plant = 6;
const int k_material_cloth = 3;

vec3 soi_transform_normal(mat3 m, vec3 n) {
  mat3 cofactor = mat3(cross(m[1], m[2]), cross(m[2], m[0]), cross(m[0], m[1]));
  float handedness = dot(m[0], cross(m[1], m[2])) < 0.0 ? -1.0 : 1.0;
  return cofactor * n * handedness;
}

const vec3 k_plaster_tints[5] = vec3[5](vec3(1.000, 1.000, 1.000),
                                        vec3(1.020, 0.940, 0.780),
                                        vec3(1.030, 0.915, 0.860),
                                        vec3(1.015, 0.975, 0.840),
                                        vec3(0.955, 0.950, 0.925));

vec4 soi_building_instance_tint(vec2 origin) {
  float h = fract(sin(dot(floor(origin * 4.0), vec2(12.9898, 78.233))) * 43758.5453);
  float roof = fract(h * 7.31);
  return vec4(k_plaster_tints[int(h * 5.0) % 5], mix(0.74, 1.10, roof));
}

vec3 soi_unseen_surface_color(vec3 color) {
  float luminance = dot(color, vec3(0.2126, 0.7152, 0.0722));
  float grey = luminance * (1.0 - 0.80);
  return (vec3(grey) + color * 0.80) * vec3(0.56, 0.56, 0.58) +
         vec3(0.010, 0.010, 0.012);
}

void main() {
  mat4 model = mat4(vec4(a_instance_model_col0.xyz, 0.0),
                    vec4(a_instance_model_col1.xyz, 0.0),
                    vec4(a_instance_model_col2.xyz, 0.0),
                    vec4(a_instance_model_col0.w,
                         a_instance_model_col1.w,
                         a_instance_model_col2.w,
                         1.0));

  int slot = int(a_part_material.x);
  bool unseen = a_instance_state.y > 0.5;
  vec4 palette =
      slot <= 0 ? a_instance_palette0
                : (slot == 1 ? a_instance_palette1
                             : (slot == 2 ? a_instance_palette2 : a_instance_palette3));
  vec3 part_color = 2.0 * a_part_color * a_part_color;
  int base_material = int(a_part_material.w);
  int material;
  if (slot >= 0 && palette.w >= 0.0) {
    v_instance_color = palette.rgb;
    material = base_material;
    if (material % 10 == 0) {
      material += int(palette.w);
    }
  } else {
    v_instance_color = unseen ? soi_unseen_surface_color(part_color) : part_color;
    material = int(unseen ? a_part_material.z : a_part_material.y);
  }
  if (base_material < 10) {
    material += int(a_instance_state.x);
  }
  v_material_id = material;

  bool ghost = a_instance_state.z > 0.0 && a_instance_state.z < 1.0;
  v_instance_alpha = ghost ? 1.0 + clamp(a_instance_state.z, 0.05, 0.95) : 1.0;

  vec4 world_pos4 = model * vec4(a_position, 1.0);
  if (base_material == k_material_plant && a_tex_coord.x == k_flexible_plant_u &&
      !unseen && !ghost) {
    float time = environment_cloud_time() * 1.35;
    float gust = wind_gust(world_pos4.xz, time) - 0.40;
    float bend = smoothstep(0.072, 0.23, a_position.y);
    world_pos4.xz += surface_wind_direction() * (0.16 * gust * bend);
  }
  vec2 frame = a_tex_coord;
  if (base_material == k_material_cloth && soi_is_hung_cloth(frame)) {
    float loose = soi_cloth_looseness(frame);
    if (!unseen && !ghost) {
      // It lifts with the gust, and a slower wave runs through it towards the hem.
      float time = environment_cloud_time() * 1.35;
      float gust = wind_gust(world_pos4.xz, time);
      float wave = sin(4.1 * time + 3.4 * frame.y - 2.3 * frame.x + world_pos4.x);
      world_pos4.y += loose * (0.055 * (gust - 0.45) + 0.022 * gust * wave);
      world_pos4.xz += surface_wind_direction() * (loose * gust * 0.022 * (1.0 + wave));
    }
  }
  v_world_pos = world_pos4.xyz;
  v_normal = soi_transform_normal(mat3(model), a_normal);
  v_tex_coord = frame;
  v_ground_height = a_instance_model_col1.w;

  v_instance_tint = soi_building_instance_tint(
      a_instance_state.w > 0.5
          ? vec2(a_instance_state.w * 0.731, a_instance_state.w * 1.917)
          : vec2(a_instance_model_col0.w, a_instance_model_col2.w));
  gl_Position = soi_stable_depth(u_frame_view_proj * world_pos4);
}
