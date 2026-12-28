#version 330 core
#include "biome_palette.glsl"
#include "environment_lighting.glsl"
#include "farmland.glsl"
#include "ground_readability.glsl"
#include "ground_shade.glsl"
#include "shrine_corruption.glsl"

layout(location = 0) in vec3 a_position;
layout(location = 1) in vec4 a_uv;
layout(location = 2) in vec4 a_pos_height;
layout(location = 3) in vec4 a_color_width;
layout(location = 4) in vec4 a_sway_params;

#include "frame_data.glsl"
uniform float u_time;
uniform float u_wind_strength;
uniform float u_wind_speed;
uniform vec3 u_soil_color;
uniform vec2 u_viewport_size;
uniform vec3 u_camera_pos;
uniform float u_ambient_boost;
uniform int u_has_cover_tex;
uniform sampler2D u_cover_tex;
uniform vec2 u_cover_uv_scale;
uniform vec2 u_cover_uv_offset;

out vec3 v_color;
out vec3 v_world_pos;
out float v_alpha;
out float v_edge;
out float v_edge_softness;

float hash11(float x) {
  return fract(sin(x * 78.233) * 43758.5453123);
}

const float k_kind_stride = 4.0;
const float k_built_ground_clear_start = 0.06;
const float k_built_ground_clear_end = 0.40;
const float k_flower_stem_top = 0.40;
const float k_flower_petal_mid = 0.74;
const vec3 k_flower_stem_color = vec3(0.21, 0.34, 0.13);
const vec3 k_flower_dark_eye = vec3(0.09, 0.06, 0.08);
const vec3 k_flower_gold_eye = vec3(0.96, 0.74, 0.16);
const vec3 k_blade_tip_gain = vec3(1.11, 1.14, 0.98);
const vec3 k_blade_body_gain = vec3(0.94, 1.07, 1.03);
const float k_blade_root_shade = 0.66;

void main() {
  vec3 base_pos = a_pos_height.xyz;
  float blade_height = a_pos_height.w;

  vec3 blade_color = a_color_width.xyz;
  float blade_width = a_color_width.w;
  // 0 wild sward, 1 ripe corn, 2 green corn, 3 vine, 4 garden plant.
  float crop = 0.0;
  float crop_sway = 1.0;

  if (u_has_cover_tex == 1) {
    vec4 cover = textureLod(
        u_cover_tex, base_pos.xz * u_cover_uv_scale + u_cover_uv_offset, 0.0);
    float built_ground =
        max(clamp(cover.g - 1.0, 0.0, 1.0), clamp(cover.a - 1.0, 0.0, 1.0));
    float keep =
        1.0 -
        smoothstep(k_built_ground_clear_start, k_built_ground_clear_end, built_ground);
    if (keep <= 0.02) {
      gl_Position = vec4(0.0, 0.0, 2.0, 1.0);
      v_color = vec3(0.0);
      v_world_pos = base_pos;
      v_alpha = 0.0;
      v_edge = 0.0;
      v_edge_softness = 1.0;
      return;
    }
    blade_height *= keep;
    blade_width *= mix(0.55, 1.0, keep);

    float tilled = smoothstep(0.25, 0.75, max(-cover.b, 0.0));
    if (tilled > 0.5) {
      FarmPlot plot = soi_farm_plot(base_pos.xz);
      bool track = plot.track < k_farm_track_half_width + 0.3;
      bool standing = plot.edge > k_farm_baulk + 0.2;
      bool corn = plot.kind == k_farm_wheat || plot.kind == k_farm_green_corn;
      bool planted = plot.kind == k_farm_vines || plot.kind == k_farm_garden;
      bool bare =
          track || (standing && !corn && !planted && plot.kind != k_farm_pasture);
      if (standing && planted) {
        // Every tuft that falls in a bed is gathered onto the nearest plant of
        // its row, so a handful of them make one bush where the ground paints it.
        vec2 across_rows = vec2(-plot.along.y, plot.along.x);
        FarmPlant plant = soi_farm_plant(plot, base_pos.xz);
        vec2 rooted =
            base_pos.xz - plot.along * plant.offset.x - across_rows * plant.offset.y;
        FarmPlot there = soi_farm_plot(rooted);
        FarmPlant settled = soi_farm_plant(there, rooted);
        rooted -= plot.along * settled.offset.x + across_rows * settled.offset.y;
        bool vine = plot.kind == k_farm_vines;
        float spot = hash11(a_sway_params.z * 4.1 + 1.9);
        float turn = a_sway_params.w + spot * 6.2832;
        float spread = plant.reach * (vine ? 0.50 : 0.42) * sqrt(spot);
        if (there.kind != plot.kind || there.edge < k_farm_baulk) {
          bare = true;
        } else {
          base_pos.xz = rooted + vec2(cos(turn), sin(turn)) * spread;
          crop = vine ? 3.0 : 4.0;
          blade_height = vine ? mix(0.30, 0.46, spot) * mix(0.85, 1.15, plant.seed)
                              : mix(0.13, 0.22, spot) * mix(0.85, 1.20, plant.seed);
          blade_width *= vine ? 2.9 : 2.5;
          blade_color =
              vine
                  ? mix(vec3(0.17, 0.31, 0.10), vec3(0.30, 0.44, 0.14), plant.seed)
                  : mix(mix(vec3(0.24, 0.45, 0.24), vec3(0.42, 0.58, 0.18), plot.grain),
                        vec3(0.30, 0.50, 0.30),
                        plant.seed * 0.5);
          crop_sway = 0.45;
        }
      }
      if (bare) {
        gl_Position = vec4(0.0, 0.0, 2.0, 1.0);
        v_color = vec3(0.0);
        v_world_pos = base_pos;
        v_alpha = 0.0;
        v_edge = 0.0;
        v_edge_softness = 1.0;
        return;
      }
      if (standing && corn) {
        float stalk = hash11(a_sway_params.z * 2.3 + 0.7);
        bool ripe = plot.kind == k_farm_wheat;
        crop = ripe ? 1.0 : 2.0;
        blade_height = ripe ? mix(0.40, 0.52, stalk) : mix(0.20, 0.28, stalk);
        blade_width *= ripe ? 1.75 : 1.35;
        blade_color =
            ripe ? mix(vec3(0.74, 0.56, 0.22), vec3(0.86, 0.69, 0.31), plot.tone)
                 : mix(vec3(0.33, 0.48, 0.16), vec3(0.45, 0.58, 0.20), plot.tone);
        crop_sway = ripe ? 1.7 : 1.3;
      }
    }
  }

  float kind = floor(a_sway_params.x / k_kind_stride + 0.01);
  bool is_flower = kind > 0.5;
  if (crop > 0.5 && is_flower) {
    // Weeds do not stand in the corn: the flower becomes one more stalk.
    is_flower = false;
  }
  float sway_strength =
      (a_sway_params.x - kind * k_kind_stride) * u_wind_strength * crop_sway;
  float sway_speed = a_sway_params.y * u_wind_speed;
  float sway_phase = a_sway_params.z;
  float orientation = a_sway_params.w;

  float shrine_corruption = sample_shrine_corruption(base_pos.xz);
  if (shrine_corruption > 0.02) {
    if (is_flower) {
      float flower_keep = 1.0 - smoothstep(0.06, 0.26, shrine_corruption);
      if (flower_keep <= 0.02) {
        gl_Position = vec4(0.0, 0.0, 2.0, 1.0);
        v_color = vec3(0.0);
        v_world_pos = base_pos;
        v_alpha = 0.0;
        v_edge = 0.0;
        v_edge_softness = 1.0;
        return;
      }
      blade_height *= flower_keep;
      blade_width *= flower_keep;
    } else {
      float wither_seed =
          hash11(sway_phase * 3.17 + base_pos.x * 0.73 + base_pos.z * 1.13);
      if (shrine_corruption > 0.18 && wither_seed < shrine_corruption * 0.64) {
        gl_Position = vec4(0.0, 0.0, 2.0, 1.0);
        v_color = vec3(0.0);
        v_world_pos = base_pos;
        v_alpha = 0.0;
        v_edge = 0.0;
        v_edge_softness = 1.0;
        return;
      }
      blade_height *= mix(1.0, 0.42, shrine_corruption);
      blade_width *= mix(1.0, 0.72, shrine_corruption);
      sway_strength *= mix(1.0, 0.22, shrine_corruption);
      blade_color = mix(blade_color,
                        vec3(0.22, 0.20, 0.18),
                        smoothstep(0.04, 0.68, shrine_corruption));
    }
  }

  if (!is_flower && crop < 0.5) {
    blade_height *= 1.55;
    blade_width *= 0.83;
  }
  float ring = clamp(a_uv.y, 0.0, 1.0);
  float tip = is_flower ? smoothstep(0.0, k_flower_stem_top, ring) : ring;
  float sin_o = sin(orientation);
  float cos_o = cos(orientation);

  vec3 width_axis = vec3(cos_o, 0.0, sin_o);
  vec3 lean_axis = vec3(-sin_o, 0.0, cos_o);

  float lean = mix(-0.10, 0.16, hash11(sway_phase * 1.7 + 3.1));
  float gust = wind_gust(base_pos.xz, u_time * u_wind_speed);
  float flutter = sin(u_time * sway_speed * 2.1 + sway_phase - tip * 0.65);
  vec2 drift = surface_wind_direction() * (1.2 * gust + 0.22 * flutter) +
               surface_wind_cross() * (0.28 * gust * flutter);
  vec2 bend = (lean_axis.xz * lean + drift * sway_strength) * tip * tip;

  // Seven blades fan out from one root. Measure each ribbon across its
  // own width, otherwise one edge-on blade inflates the entire tuft.
  vec2 blade_dir = a_uv.zw;
  vec2 blade_right = vec2(-blade_dir.y, blade_dir.x);
  vec2 across_world = width_axis.xz * blade_right.x + lean_axis.xz * blade_right.y;
  vec4 base_clip = u_view_proj * vec4(base_pos, 1.0);
  vec4 side_clip =
      base_clip +
      (u_view_proj[0] * across_world.x + u_view_proj[2] * across_world.y) * blade_width;
  vec4 top_clip = base_clip + u_view_proj[1] * blade_height;

  float safe_w = max(abs(base_clip.w), 1e-4);
  vec2 base_ndc = base_clip.xy / safe_w;
  float width_px = length((side_clip.xy / max(abs(side_clip.w), 1e-4) - base_ndc) *
                          u_viewport_size * 0.5);
  if (is_flower) {
    // All petals share a single stem. Keep one radius for the flower head.
    width_px = length(vec2(u_view_proj[0].x, u_view_proj[2].x)) * blade_width *
               u_viewport_size.x * 0.5 / safe_w;
  }
  float height_px = length((top_clip.xy / max(abs(top_clip.w), 1e-4) - base_ndc) *
                           u_viewport_size * 0.5);

  const float k_min_width_px = 0.85;
  const float k_min_height_px = 1.20;
  const float k_min_head_px = 1.55;
  float min_width = is_flower ? k_min_head_px : k_min_width_px;
  float widen = clamp(min_width / max(width_px, 1e-4), 1.0, is_flower ? 3.0 : 6.0);

  float heighten = clamp(k_min_height_px / max(height_px, 1e-4), 1.0, 4.0);
  blade_height *= heighten;

  float tactical = ground_tactical_distance(length(u_camera_pos - base_pos));
  float coverage_fade = smoothstep(0.35, 1.40, max(height_px, width_px * widen));
  coverage_fade *= mix(1.0, is_flower ? 0.80 : 0.45, tactical);
  if (coverage_fade <= 0.002) {
    gl_Position = vec4(0.0, 0.0, 2.0, 1.0);
    v_color = vec3(0.0);
    v_world_pos = base_pos;
    v_alpha = 0.0;
    v_edge = 0.0;
    v_edge_softness = 1.0;
    return;
  }

  float along = dot(a_position.xz, blade_dir);
  float across = dot(a_position.xz, blade_right);

  vec2 plane;
  float lift;
  float taper;
  vec3 surface_color;
  float root_occlusion;
  if (is_flower) {

    float head = smoothstep(k_flower_stem_top, k_flower_petal_mid, ring);
    float petal_tip = smoothstep(k_flower_petal_mid, 1.0, ring);
    float reach = (0.58 * head + 0.42 * petal_tip) * blade_width * widen;
    float petal_half_width =
        blade_width * widen * mix(0.07, mix(0.36, 0.13, petal_tip), head);
    plane = blade_dir * reach + blade_right * sign(across) * petal_half_width;
    lift = blade_height * mix(0.94 * tip, 1.0 + 0.10 * petal_tip, head);
    taper = mix(0.30, 1.0, head);
    vec3 eye = (blade_color.r > blade_color.g * 1.45 && blade_color.r > blade_color.b)
                   ? k_flower_dark_eye
                   : k_flower_gold_eye;
    vec3 petal = blade_color * mix(0.90, 1.08, petal_tip);
    surface_color = mix(k_flower_stem_color,
                        mix(eye, petal, smoothstep(0.0, 0.55, head)),
                        step(k_flower_stem_top - 0.01, ring));
    root_occlusion = mix(0.80, 1.0, tip);
  } else {
    plane = (blade_dir * along + blade_right * across * widen) * blade_width;
    lift = a_position.y * blade_height;
    taper = max(1.0 - 0.86 * pow(tip, 1.35), 0.06);
    if (crop > 2.5) {
      // A leaf is broadest past its middle, where a grass blade has thinned.
      taper = max(sin(3.1416 * pow(tip, 0.62)) * 1.15, 0.10);
    }
    float blade_variation =
        hash11(sway_phase * 5.3 + 11.7 + dot(blade_dir, vec2(3.1, 7.7)));
    vec3 varied_color = (crop > 0.5 ? blade_color : biome_natural_sward(blade_color)) *
                        k_blade_body_gain * mix(0.86, 1.10, blade_variation);
    vec3 root_color = mix(u_soil_color, varied_color, 0.62) * k_blade_root_shade;
    vec3 tip_color = varied_color * k_blade_tip_gain;
    if (crop < 0.5) {
      // The ground keeps its authored colour at the roots. Only exposed
      // ends of wild blades pick up the colour of young leaves.
      float green = smoothstep(0.0, 0.10, blade_color.g - blade_color.r);
      tip_color *= vec3(1.03, 0.97, 1.08);
      tip_color = soi_leaf_pigment(tip_color, 0.54 + 0.46 * blade_variation);
      // A few sun-cured blades among the new shoots. Keep the patch
      // colour, dry pasture and crop heads supplied by the biome.
      float cured = smoothstep(0.56, 1.0, blade_variation) * green;
      tip_color = mix(tip_color, vec3(0.72, 0.57, 0.23), cured * 0.56);
      varied_color *=
          mix(vec3(0.95, 1.0, 1.18), vec3(1.16, 0.92, 1.06), blade_variation);
    }
    if (crop > 0.5 && crop < 1.5) {
      // The ear: paler and heavier than the straw under it.
      tip_color = mix(tip_color, vec3(0.96, 0.84, 0.50), 0.55);
    }
    surface_color = mix(root_color, varied_color, smoothstep(0.0, 0.50, tip));
    surface_color = mix(surface_color, tip_color, smoothstep(0.45, 1.0, tip));
    root_occlusion = mix(crop < 0.5 ? 0.47 : 0.58, 1.0, smoothstep(0.0, 0.72, tip));
  }

  vec3 world_pos = base_pos + width_axis * plane.x + lean_axis * plane.y +
                   vec3(0.0, lift, 0.0) +
                   vec3(bend.x, -0.40 * dot(bend, bend), bend.y) * blade_height;

  // A coverage adjustment must not rotate the lighting as the camera moves.
  vec2 natural_plane = a_position.xz * blade_width;
  vec2 out_dir = natural_plane / max(length(natural_plane), 1e-4);
  vec3 splay_normal = width_axis * out_dir.x + lean_axis * out_dir.y;
  float dome = smoothstep(0.0, max(2.5 * blade_width, 1e-4), length(natural_plane));
  vec3 normal = is_flower ? vec3(0.0, 1.0, 0.0)
                          : normalize(vec3(0.0, 1.0, 0.0) + splay_normal * dome * 0.85);

  vec3 light_dir = environment_primary_direction();
  vec3 view_dir = normalize(u_camera_pos - world_pos);

  float diffuse = clamp(dot(normal, light_dir), 0.0, 1.0);

  float transmission =
      pow(clamp(dot(-view_dir, light_dir), 0.0, 1.0), 3.0) * mix(0.25, 0.75, tip);

  vec3 lit = surface_color *
             (environment_ambient_light(normal) +
              environment_primary_color() * environment_primary_intensity() * diffuse) *
             root_occlusion;
  lit += surface_color * environment_primary_color() * environment_primary_intensity() *
         soi_leaf_transmission(transmission) * 0.28;

  float exposure = environment_exposure() *
                   (u_ambient_boost > 0.001 ? u_ambient_boost : 1.0) *
                   ground_daylight_gain(ground_open_light());
  v_color = lit * exposure;
  v_alpha = coverage_fade;
  v_edge = a_uv.x * 2.0 - 1.0;

  v_edge_softness = clamp(1.0 / max(width_px * widen * taper, 0.35), 0.04, 1.0);

  v_world_pos = world_pos;
  gl_Position = u_view_proj * vec4(world_pos, 1.0);
}
