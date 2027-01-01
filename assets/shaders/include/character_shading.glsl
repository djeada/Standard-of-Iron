#include "character_roles.glsl"
#include "character_wear.glsl"
#include "environment_lighting.glsl"
#include "local_lighting.glsl"
#include "portrait_lighting.glsl"
#include "quality.glsl"

uniform vec3 u_camera_position;

const float k_readable_zoom_near = 18.0;
const float k_readable_zoom_far = 70.0;
const float k_readable_pivot = 0.42;
const float k_readable_contrast_gain = 0.26;
const float k_readable_saturation_gain = 0.24;
const float k_readable_fill_near = 0.135;
const float k_readable_fill_far = 0.22;
const float k_readable_rim_near = 0.032;
const float k_readable_rim_far = 0.055;
const float k_readable_wear_far = 0.30;
const float k_readable_grime_far = 0.20;
const float k_readable_bare_far = 0.75;
const float k_readable_shadow_floor = 0.49;
// From the height of command a soldier is a few pixels of cloth and skin. His colours
// carry over the ground he stands on and over the shade between the ranks.
const float k_readable_cloth_saturation = 1.80;
const float k_readable_kit_saturation = 1.05;
const float k_readable_far_gain = 1.16;
// A dye that is brightened fades: murex goes pink.
const float k_readable_cloth_gain = 1.02;
const float k_sun_rim_power = 2.4;
const float k_sun_rim_wrap = 0.35;
const float k_sun_rim_gain = 0.125;
const float k_sun_rim_backlight_gain = 0.32;
const float k_wet_sheen_gloss = 0.55;
const float k_wet_sheen_power = 14.0;
const vec3 k_wet_darken = vec3(0.78, 0.80, 0.82);
bool character_fade_discards(float alpha) {
  if (alpha >= 0.999) {
    return false;
  }
  float threshold =
      fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
  return threshold >= alpha;
}

float readable_zoom(vec3 world_position) {
  float view_distance = length(u_camera_position - world_position);
  return smoothstep(k_readable_zoom_near, k_readable_zoom_far, view_distance);
}

vec3 apply_zoom_readability(vec3 color, float zoom) {
  if (zoom <= 0.0) {
    return color;
  }

  vec3 contrasted =
      (color - k_readable_pivot) * (1.0 + k_readable_contrast_gain * zoom) +
      k_readable_pivot;
  contrasted = clamp(contrasted, 0.0, 1.0);
  float luma = dot(contrasted, vec3(0.299, 0.587, 0.114));
  vec3 saturated = mix(vec3(luma), contrasted, 1.0 + k_readable_saturation_gain * zoom);
  return clamp(saturated, 0.0, 1.0);
}

const float k_metal_diffuse_scale = 0.64;
const float k_metal_environment_gain = 0.65;
const float k_metal_sheen_gain = 0.24;
const float k_night_direct_keep = 0.84;
const float k_night_shadow_floor_keep = 0.66;
const float k_night_rim_boost = 3.2;
const float k_cloth_wet_darken = 0.32;

// What a metal does to the light it throws back: bronze stays golden under a blue sky.
vec3 metal_reflectance(vec3 base) {
  float high = max(max(base.r, base.g), max(base.b, 0.20));
  return base * mix(1.0, min(0.88 / high, 1.45), 0.65);
}

float humanoid_equipment_metal_weight(vec3 base) {
  float high = max(max(base.r, base.g), base.b);
  float low = min(min(base.r, base.g), base.b);
  float chroma = high - low;
  float warm_order = step(base.b, base.g) * step(base.g, base.r);
  float hue = (base.g - base.b) / max(base.r - base.b, 1e-4);
  float bronze = warm_order * smoothstep(0.42, 0.56, high) *
                 smoothstep(0.20, 0.30, chroma) * smoothstep(0.38, 0.48, hue) *
                 (1.0 - smoothstep(0.82, 0.92, hue));
  float iron = (1.0 - smoothstep(0.045, 0.085, chroma)) * smoothstep(0.24, 0.32, high) *
               (1.0 - smoothstep(0.58, 0.68, high));
  return max(bronze, iron);
}

float character_metal_weight(int material,
                             int color_role,
                             vec3 palette,
                             bool polished) {
  if (polished || material == 2 ||
      (material == 0 && color_role == k_humanoid_role_metal)) {
    return 1.0;
  }
  if (material == 0 && color_role > k_humanoid_last_body_role) {
    return humanoid_equipment_metal_weight(palette);
  }
  return 0.0;
}

// Broaden a glint that fits inside a pixel, reducing its peak in proportion
// to the area it covers. Wide plates retain their original sharp highlights.
float character_glint(float cosine, float power, float variance) {
  float scale = 1.0 / (1.0 + power * variance);
  return scale * pow(clamp(cosine, 0.0, 1.0), power * scale);
}

const float k_character_sky_chroma_day = 0.30;
const float k_skin_sky_chroma_day = 0.10;
const vec3 k_skin_fill_warmth = vec3(1.06, 0.99, 0.93);

vec3 character_sky_color(int material_id, int color_role) {
  vec3 sky = environment_sky_color();
  float luma = dot(sky, vec3(0.2126, 0.7152, 0.0722));
  bool skin = material_id == 0 && color_role == k_humanoid_role_skin;
  float night = environment_night_amount();
  float keep =
      mix(skin ? k_skin_sky_chroma_day : k_character_sky_chroma_day, 1.0, night);
  vec3 fill = mix(vec3(luma), sky, keep);
  return skin ? fill * mix(k_skin_fill_warmth, vec3(1.0), night) : fill;
}

vec3 shade_readable_character(vec3 base,
                              vec3 surface_normal,
                              vec3 world_position,
                              int material_id,
                              int color_role,
                              float zoom,
                              float metal_weight,
                              float variance) {
  vec3 light_dir = environment_primary_direction();
  vec3 view_dir = normalize(u_camera_position - world_position);
  float scene_ambient = clamp(environment_ambient_intensity(), 0.08, 0.40);
  float readable_ambient = max(scene_ambient, 0.29);
  vec3 sun_color = environment_primary_color();
  vec3 sky_color = character_sky_color(material_id, color_role);

  if (material_id == 0) {
    float sun_luma = dot(sun_color, vec3(0.299, 0.587, 0.114));
    sun_color = mix(sun_color, vec3(sun_luma), 0.30 * zoom);
  }

  float ndl = dot(surface_normal, light_dir);
#if SOI_CHARACTER_WANTS(SOI_CHARACTER_ELEPHANT)
  float diffuse_wrap =
      material_id == k_elephant_material ? k_elephant_diffuse_wrap : 0.25;
#else
  const float diffuse_wrap = 0.25;
#endif
  float wrapped_diffuse = clamp((ndl + diffuse_wrap) / (1.0 + diffuse_wrap), 0.0, 1.0);
  float hemisphere = clamp(surface_normal.y * 0.5 + 0.5, 0.0, 1.0);
  float fill = readable_ambient * (0.78 + hemisphere * 0.22);

  float direct = wrapped_diffuse * environment_primary_intensity() *
                 mix(1.0, k_night_direct_keep, environment_night_amount());
  vec3 ambient_light =
      mix(environment_ground_bounce_color(), sky_color, hemisphere) * readable_ambient;
  vec3 color = base * (ambient_light + sun_color * direct) * environment_exposure() *
               mix(1.0, k_metal_diffuse_scale, metal_weight);

  float shadow_side = 1.0 - wrapped_diffuse;
  color += base * sky_color * fill * shadow_side *
           mix(k_readable_fill_near, k_readable_fill_far, zoom);

#if SOI_CHARACTER_HIGHLIGHTS
  float grazing = 1.0 - clamp(dot(surface_normal, view_dir), 0.0, 1.0);
  float rim = pow(grazing, 3.0);
  color += sky_color * rim * mix(k_readable_rim_near, k_readable_rim_far, zoom) *
           (1.0 + k_night_rim_boost * environment_night_amount());

  float back_facing = clamp(dot(-view_dir, light_dir), 0.0, 1.0);
  float sun_rim = pow(grazing, k_sun_rim_power) *
                  clamp(dot(surface_normal, light_dir) + k_sun_rim_wrap, 0.0, 1.0);
#if SOI_CHARACTER_WANTS(SOI_CHARACTER_ELEPHANT)
  float sun_rim_scale =
      material_id == k_elephant_material ? k_elephant_sun_rim_scale : 1.0;
#else
  const float sun_rim_scale = 1.0;
#endif
  color += sun_color * environment_primary_intensity() * sun_rim * sun_rim_scale *
           (k_sun_rim_gain + k_sun_rim_backlight_gain * back_facing);

  float wetness = environment_wetness();
  vec3 half_vector = soi_specular_half(light_dir, view_dir);
  float n_dot_h = max(dot(surface_normal, half_vector), 0.0);
  float fresnel = pow(grazing, 4.0);
  if (metal_weight > 0.0) {

    float glint_power = mix(mix(48.0, 24.0, zoom), 64.0, wetness * 0.5);
    float metal_glint = character_glint(n_dot_h, glint_power, variance);
    float metal_sheen = pow(n_dot_h, 9.0);
    vec3 metal_tint = metal_reflectance(base);
    vec3 reflected = reflect(-view_dir, surface_normal);
    float sky_view = smoothstep(-0.18, 0.38, reflected.y);
    vec3 reflected_environment = mix(
        environment_ground_bounce_color() * 0.32, environment_sky_color(), sky_view);
    color += metal_weight * sun_color * environment_primary_intensity() *
             smoothstep(0.0, 0.16, ndl) *
             (metal_glint * mix(0.52, 0.36, zoom) * (1.0 + wetness * 0.35) +
              metal_sheen * k_metal_sheen_gain) *
             metal_tint;
    color += metal_weight * reflected_environment * metal_tint *
             (k_metal_environment_gain * (0.35 + 0.65 * fresnel) + 0.05) *
             environment_exposure() * mix(1.0, 1.35, environment_darkness_amount());
    color += metal_weight *
             local_lighting_specular(world_position, surface_normal, view_dir, 1.0);
  } else if (material_id == 0 && (color_role == k_humanoid_role_leather ||
                                  color_role == k_humanoid_role_leather_dark)) {

    color += sun_color * environment_primary_intensity() *
             pow(n_dot_h, mix(12.0, 20.0, wetness)) * mix(0.045, 0.09, wetness);
  } else if (material_id == 0 && color_role == k_humanoid_role_skin) {

    color += base * vec3(0.16, 0.05, 0.02) * shadow_side * readable_ambient;
    color += sun_color * environment_primary_intensity() * pow(n_dot_h, 18.0) * 0.05;
    float skin_transmission =
        pow(clamp(dot(-surface_normal, light_dir), 0.0, 1.0), 2.0) * pow(grazing, 2.0);
    color += base * vec3(0.14, 0.045, 0.018) * skin_transmission *
             environment_primary_intensity();
  } else if (material_id == 0 && (color_role == k_humanoid_role_cloth ||
                                  color_role == k_humanoid_role_cloth_dark)) {

    float cloth_sheen = pow(n_dot_h, 6.0);
    color +=
        base * mix(sky_color, sun_color, 0.30) * cloth_sheen * mix(0.018, 0.028, zoom);
    float cloth_edge = pow(grazing, 2.5);
    color += base * sky_color * cloth_edge * 0.05 * (1.0 - wetness);
    color = mix(color, color * k_wet_darken, wetness * k_cloth_wet_darken);
  } else if (wetness > 0.0) {

    bool coat = false;
#if SOI_CHARACTER_WANTS(SOI_CHARACTER_HORSE)
    coat = coat || material_id == 6;
#endif
#if SOI_CHARACTER_WANTS(SOI_CHARACTER_WILDLIFE)
    coat = coat || material_id == k_wildlife_material;
#endif
#if SOI_CHARACTER_WANTS(SOI_CHARACTER_ELEPHANT)
    coat = coat || material_id == k_elephant_material;
#endif
    float sheen_gain = coat ? 0.22 : 1.0;
    float sheen = pow(max(dot(surface_normal, half_vector), 0.0), k_wet_sheen_power);
    color += sun_color * sheen * 0.10 * sheen_gain * wetness *
             environment_primary_intensity();
    color += local_lighting_specular(world_position,
                                     surface_normal,
                                     view_dir,
                                     wetness * k_wet_sheen_gloss * sheen_gain);
    color = mix(color, color * k_wet_darken, wetness * 0.5);
  }
#endif
  return clamp(color, 0.0, 1.0);
}

const float k_blade_ambient_gain = 0.62;
const float k_blade_reflection_gain = 0.34;
const float k_blade_diffuse_gain = 0.46;
const vec3 k_blade_glow_color = vec3(0.10, 0.38, 0.85);

vec3 soi_blade_steel(vec3 base,
                     vec3 surface_normal,
                     vec3 world_position,
                     vec3 camera_position,
                     float zoom,
                     float variance) {
  vec3 view_dir = normalize(camera_position - world_position);
  vec3 light_dir = environment_primary_direction();
  vec3 half_vector = soi_specular_half(light_dir, view_dir);
  float n_dot_v = clamp(abs(dot(surface_normal, view_dir)), 0.0, 1.0);
  float n_dot_l = max(dot(surface_normal, light_dir), 0.0);
  float n_dot_h = max(dot(surface_normal, half_vector), 0.0);
  float fresnel = pow(1.0 - n_dot_v, 5.0);
  vec3 reflection = reflect(-view_dir, surface_normal);
  float sky = smoothstep(-0.25, 0.65, reflection.y);
  vec3 reflected_environment =
      mix(environment_ground_bounce_color() * 0.30, environment_sky_color(), sky);
  vec3 steel_tint = mix(base, sqrt(max(base, vec3(0.0))), 0.25);

  vec3 metal = base * environment_ambient_light(surface_normal) * k_blade_ambient_gain;
  metal +=
      reflected_environment * steel_tint * (k_blade_reflection_gain + fresnel * 0.24);
  metal += environment_primary_color() * environment_primary_intensity() *
           (base * (0.30 + 0.70 * n_dot_l) * k_blade_diffuse_gain +
            steel_tint * n_dot_l *
                (character_glint(n_dot_h, mix(96.0, 56.0, zoom), variance) * 1.10 +
                 pow(n_dot_h, 18.0) * 0.08));
  return metal * environment_exposure();
}

vec3 soi_blade_glow(vec3 base, vec3 surface_normal, vec3 view_dir) {
  float night = smoothstep(0.12, 0.85, environment_darkness_amount());
  float n_dot_v = clamp(abs(dot(surface_normal, view_dir)), 0.0, 1.0);
  float edge = pow(1.0 - n_dot_v, 7.0);
  float steel = smoothstep(0.06, 0.50, dot(base, vec3(0.2126, 0.7152, 0.0722)));
  return k_blade_glow_color * night * steel * (0.008 + 1.25 * edge);
}

vec3 soi_finish_character(vec3 color,
                          vec3 base,
                          vec3 surface_normal,
                          vec3 world_position,
                          vec3 camera_position,
                          int material_id,
                          int color_role,
                          float zoom) {
  vec3 light_dir = environment_primary_direction();
  vec3 sun_color = environment_primary_color();
  vec3 sky_color = character_sky_color(material_id, color_role);
  float shadow_floor = material_id == k_elephant_material   ? k_elephant_shadow_floor
                       : material_id == k_wildlife_material ? k_wildlife_shadow_floor
                                                            : k_readable_shadow_floor;

  shadow_floor *= mix(1.0, k_night_shadow_floor_keep, environment_night_amount());
  // Keep the fill directional at eye level. A constant minimum across
  // every normal erases the curvature of faces and armour in shade.
  if (material_id == 0) {
    float up = clamp(surface_normal.y * 0.5 + 0.5, 0.0, 1.0);
    shadow_floor *= mix(0.54 + 0.58 * up, 1.10, zoom);
  }
  color = max(color, base * sky_color * shadow_floor);
#if SOI_CHARACTER_WANTS(SOI_CHARACTER_WILDLIFE)
  if (material_id == k_wildlife_material) {
    vec3 view_dir = normalize(camera_position - world_position);
    float skylight = clamp(surface_normal.y * 0.5 + 0.5, 0.0, 1.0);
    float edge = pow(1.0 - clamp(dot(surface_normal, view_dir), 0.0, 1.0), 3.0);
    float sheen =
        pow(max(dot(normalize(surface_normal + vec3(0.0, 0.30, 0.12)), light_dir), 0.0),
            9.0);
    color += sun_color * sheen * 0.09;
    color -= sky_color * edge * mix(k_readable_rim_near, k_readable_rim_far, zoom);
    color += sun_color * edge * k_wildlife_rim;
    color = mix(color * vec3(1.03, 1.00, 0.93), color, skylight);
    color = max(color, vec3(0.0));
    float coat_luma = dot(color, vec3(0.299, 0.587, 0.114));
    color = mix(vec3(coat_luma), color, k_wildlife_coat_saturation);
  }
#endif
#if SOI_CHARACTER_WANTS(SOI_CHARACTER_HORSE)
  if (material_id == 6) {
    bool horse_hair = color_role == 5 || color_role == 6;
    bool dark_detail = color_role == 4 || color_role == 8;
    float sheen =
        pow(max(dot(normalize(surface_normal + vec3(0.0, 0.28, 0.14)), light_dir), 0.0),
            horse_hair ? 12.0 : 7.0);
    float skylight = clamp(surface_normal.y * 0.5 + 0.5, 0.0, 1.0);
    color += sun_color * sheen * (horse_hair ? 0.14 : 0.06);
    color += sky_color * (1.0 - skylight) * (horse_hair ? 0.04 : 0.02);
    if (dark_detail) {
      color = min(color, base * 1.10 + vec3(0.015));
    }
  }
#endif
#if SOI_CHARACTER_WANTS(SOI_CHARACTER_ELEPHANT)
  if (material_id == k_elephant_material) {
    vec3 view_dir = normalize(camera_position - world_position);
    float edge = pow(1.0 - clamp(dot(surface_normal, view_dir), 0.0, 1.0), 3.0);
    float skylight = clamp(surface_normal.y * 0.5 + 0.5, 0.0, 1.0);

    color -= sky_color * edge * mix(k_readable_rim_near, k_readable_rim_far, zoom) *
             k_elephant_rim_cancel;

    color += environment_ground_bounce_color() * (1.0 - skylight) * 0.16;
    color += base * sky_color * skylight * 0.06;
    color = max(color, vec3(0.0));

    vec3 shoulder = vec3(1.0 - k_elephant_highlight_knee);
    vec3 over = max(color - vec3(k_elephant_highlight_knee), vec3(0.0));
    color = min(color,
                vec3(k_elephant_highlight_knee) + over * shoulder / (shoulder + over));
  }
#endif
  if (material_id == 0) {

    bool cloth =
        color_role == k_humanoid_role_cloth || color_role == k_humanoid_role_cloth_dark;
    float luma = dot(color, vec3(0.299, 0.587, 0.114));
    float saturation = cloth ? k_readable_cloth_saturation : k_readable_kit_saturation;
    color = mix(vec3(luma), color, mix(1.0, saturation, zoom));
    float gain = cloth ? k_readable_cloth_gain : k_readable_far_gain;
    color = clamp(color * mix(1.0, gain, zoom), 0.0, 1.0);
  } else {
    float color_zoom = zoom;
#if SOI_CHARACTER_WANTS(SOI_CHARACTER_WILDLIFE)
    if (material_id == k_wildlife_material) {
      color_zoom *= 1.0 - wildlife_white_coat_weight(base);
    }
#endif
#if SOI_CHARACTER_WANTS(SOI_CHARACTER_ELEPHANT)
    if (material_id == k_elephant_material) {
      color_zoom = 0.0;
    }
#endif
    color = apply_zoom_readability(color, color_zoom);
  }
#if SOI_CHARACTER_WANTS(SOI_CHARACTER_ELEPHANT)
  if (material_id == k_elephant_material) {

    float hide_luma = dot(color, vec3(0.299, 0.587, 0.114));
    color = mix(vec3(hide_luma), color, k_elephant_hide_saturation);
  }
#endif

#if SOI_CHARACTER_WANTS(SOI_CHARACTER_WILDLIFE)
  if (material_id == k_wildlife_material) {
    float white_coat = wildlife_white_coat_weight(base);
    float luma = dot(color, vec3(0.299, 0.587, 0.114));
    color = mix(color, vec3(luma), white_coat * (1.0 - environment_night_amount()));
  }
#endif
  return color;
}

const float k_team_night_edge = 0.30;
const float k_team_night_cloth_floor = 0.30;

vec3 apply_team_accent(vec3 color,
                       vec3 team,
                       vec3 surface_normal,
                       vec3 world_position,
                       vec3 camera_position,
                       int color_role,
                       float fighting) {
  // Dusk hides a soldier as well as night does.
  float night = environment_darkness_amount();
  float strength = k_team_night_edge * night + fighting * mix(0.05, 0.20, night);
  if (strength <= 0.0) {
    return color;
  }
  float peak = max(max(team.r, team.g), max(team.b, 1.0e-3));
  vec3 accent = mix(team / peak, vec3(1.0), 0.12);
  bool cloth =
      color_role == k_humanoid_role_cloth || color_role == k_humanoid_role_cloth_dark;
  if (cloth) {
    color = max(color, accent * k_team_night_cloth_floor * night);
  }
  vec3 view_dir = normalize(camera_position - world_position);
  float edge = pow(1.0 - clamp(dot(surface_normal, view_dir), 0.0, 1.0), 2.2);
  color += accent * edge * strength * (cloth ? 1.0 : 0.55);
  return clamp(color, 0.0, 1.0);
}

vec3 apply_hair_tone(vec3 base, int material_id, int color_role, vec2 tex) {
  if (material_id == 0 && color_role == k_humanoid_hair_role) {
    if (abs(tex.x + 6.0) < 0.3) {
      return base * (0.50 + 0.16 * tex.y);
    }
    if (tex.x > 0.0) {
      return base * tex.x;
    }
  }
  return base;
}

const float k_skin_variant_value[7] =
    float[7](0.0, -0.12, -0.07, -0.035, 0.035, 0.065, 0.095);
const float k_skin_variant_warmth[7] =
    float[7](0.0, 0.020, -0.018, 0.012, -0.012, 0.022, -0.020);

vec3 soi_vary_skin(vec3 base, int material_id, int color_role, float pattern) {
  if (material_id != 0 || color_role != k_humanoid_role_skin) {
    return base;
  }
  int variant = clamp(int(floor(pattern)), 0, 6);
  if (variant == 0) {
    return base;
  }
  float warmth = k_skin_variant_warmth[variant];
  vec3 tint = vec3(1.0 + warmth, 1.0, 1.0 - warmth * 1.6);
  return clamp(base * (1.0 + k_skin_variant_value[variant]) * tint, 0.0, 1.0);
}

const float k_face_feature_uv = -3.0;
const vec3 k_face_feature_tones[6] = vec3[6](vec3(0.63, 0.66, 0.73),
                                             vec3(0.046, 0.027, 0.024),
                                             vec3(0.008, 0.006, 0.013),
                                             vec3(1.0, 0.97, 0.90),
                                             vec3(0.31, 0.075, 0.085),
                                             vec3(0.041, 0.020, 0.023));

// The lower lip of humanoid_face_mesh.cpp, in metres.
const float k_lip_height = 0.0046;

// What shows between the lips of a man who speaks, `deep` metres below the upper one:
// his teeth, then his tongue. The rest stays as dark as the line of a closed mouth.
vec4 inside_the_mouth(float deep, float gap, float across, float soft) {
  float middle = 1.0 - smoothstep(0.50, 0.78, abs(across));
  float teeth = (1.0 - smoothstep(0.0024 - soft, 0.0024 + soft, deep)) *
                smoothstep(0.0030, 0.0055, gap);
  float tongue = smoothstep(0.52, 0.80, deep / gap) * smoothstep(0.0050, 0.0080, gap);
  vec3 color = mix(vec3(0.34, 0.085, 0.075), vec3(0.66, 0.61, 0.52), teeth);
  float shown = middle * max(teeth, tongue) * (1.0 - smoothstep(gap - soft, gap, deep));
  return vec4(color, shown);
}

vec3 apply_face_features(vec3 base,
                         int material_id,
                         int color_role,
                         float pattern,
                         vec2 tex,
                         float closure,
                         float mouth_gap) {
  float height = (tex.x - k_face_feature_uv) * 4.0;
  float aa = clamp(0.55 * fwidth(height), 0.02, 0.34);
#if SOI_SURFACE_DETAIL
  // Compute derivatives before different materials and closing lids diverge.
  float eye_pixel = 6.0 * max(fwidth(tex.x), fwidth(tex.y));
#endif

#if SOI_CHARACTER_WANTS(SOI_CHARACTER_ELEPHANT)
  if (material_id == k_elephant_material && color_role == k_elephant_role_eye &&
      tex.x < -6.5) {
    vec2 eye = vec2(tex.x + 8.0, tex.y);
    float radius = length(eye);
    vec3 iris = mix(vec3(0.014, 0.009, 0.006),
                    vec3(0.14, 0.063, 0.024),
                    smoothstep(0.40, 0.72, radius));
    iris *= 1.0 - 0.65 * smoothstep(0.68, 0.96, radius);
    float light = 1.0 - smoothstep(0.07, 0.21, length(eye - vec2(-0.25, 0.28)));
    return mix(iris, vec3(0.95, 0.85, 0.67), light);
  }
#endif
  if (material_id == 0 && color_role == k_humanoid_role_skin) {
    if (abs(tex.x + 4.0) < 0.01) {
      // Warm cheeks and a soft shadow in the eye sockets share one channel.
      vec3 tint = mix(vec3(1.0), vec3(1.015, 0.65, 0.71), max(0.0, tex.y));
      return base * tint * (1.0 + (0.44 - 0.20 * closure) * min(0.0, tex.y));
    }
    if (abs(tex.x + 5.0) < 0.01) {
      return base * clamp(tex.y, 0.06, 1.0);
    }
  }
  if (material_id != 0 || color_role != k_humanoid_role_skin ||
      abs(tex.x - k_face_feature_uv) > 0.5) {
    return base;
  }
  int tone = clamp(int(tex.y + 0.5), 0, 5);
  vec3 feature = k_face_feature_tones[tone];
  float across = (tex.y - float(tone)) * 4.0;
  if (tone == 4) {
    vec4 inside = vec4(0.0);
    if (mouth_gap > 0.0 && height < 0.0) {
      // The strip below the line of the lips is stretched over an open mouth: first
      // comes the inside, then the lower lip, painted as if it had never moved.
      float metres = mouth_gap + k_lip_height;
      float gap = mouth_gap * sqrt(1.0 - 0.992 * across * across);
      float deep = -height * metres;
      float soft = aa * metres;
      inside = inside_the_mouth(deep, gap, across, soft);
      height = min(0.0, gap - deep) / k_lip_height;
      aa = soft / k_lip_height;
    }
#if SOI_SURFACE_DETAIL
    float line = 1.0 - smoothstep(0.060, 0.29 + aa, abs(height));
    float gloss = (1.0 - smoothstep(0.06, 0.22 + aa, abs(height + 0.61))) *
                  (1.0 - smoothstep(0.20, 0.53, abs(across + 0.09)));
    vec3 lips = mix(portrait_lip(base, gloss), vec3(0.058, 0.006, 0.008), line);
#else
    float lip = smoothstep(0.24, 0.92, abs(height) + 0.38 * across * across);
    vec3 tint = mix(feature, base * vec3(0.88, 0.51, 0.48), 0.50);
    vec3 lips = mix(vec3(0.044, 0.009, 0.011), tint, lip);
#endif
    return mix(lips, inside.rgb, inside.a);
  }
#if SOI_SURFACE_DETAIL
  if (tone <= 2) {
    // Deproject the blink coordinates, then shade continuously across the
    // ring boundaries. A single eye space keeps the highlights registered.
    vec2 p = vec2(across, height + 0.16 * across * across);
    vec2 eye = (p - vec2(0.0, 0.07)) / vec2(0.60, 0.995);
    float to_lid = sqrt(max(0.0, 1.0 - across * across)) - p.y;
    // The existing per-soldier pattern keeps both eyes the same colour.
    float hazel = 0.48 * smoothstep(0.35, 1.0, fract(pattern * 0.618));
    feature = portrait_eye(eye, hazel, eye_pixel, to_lid);
    feature += vec3(1.52, 1.42, 1.31) * portrait_sky_spot(eye, eye_pixel);
  }
#else
  if (tone < 2) {
    // The upper lid shades the iris. The lower iris catches a warm bounce.
    feature *= 1.0 - 0.58 * smoothstep(0.05, 0.94, height);
    if (tone == 1) {
      feature += vec3(0.064, 0.038, 0.024) * smoothstep(0.15, 0.83, -height);
    } else {
      float y = height + 0.16 * across * across;
      float rim = smoothstep(0.56, 1.0, across * across + y * y);
      feature *= 1.0 - 0.66 * rim;
    }
  }
#endif
  if (closure <= 0.0) {
    return feature;
  }
  // Both lids meet a little below centre. The upper lash follows the
  // moving edge across the iris, sclera and catchlight without a seam.
  float corner = across * across * closure;
  float upper = mix(1.05, -0.30, closure) + 0.19 * corner;
  float lower = mix(-1.25, -0.30, closure) + mix(0.65, 0.19, closure) * corner;
  float width = 0.10 * (1.0 - 0.76 * corner);
  // Reveal the skin beneath the raised eye details as the lids close.
  // Leave the moving lash and a narrow transition at its inner edge.
  if ((tone == 5 && closure > 0.13) || (tone == 3 && height > upper - width) ||
      height > upper + width || height < min(lower, upper - width)) {
    discard;
  }
  float opening = 1.0 - smoothstep(-aa, aa, max(height - upper, lower - height));
  opening *= 1.0 - smoothstep(0.86, 1.0, closure);
  float lash = 1.0 - smoothstep(width - aa, width + aa, abs(height - upper));
  vec3 eyelid = base * 0.70;
  vec3 blink = mix(mix(eyelid, feature, opening), k_face_feature_tones[5], lash);
  return mix(feature, blink, smoothstep(0.0, 0.16, closure));
}

const float k_cloth_uv_offset = 16.0;
const float k_saddlecloth_uv_offset = 28.0;

// The trim is woven into the sheet, so it travels with the pleats. Filter
// each stripe by its width in pixels and let fine stitches disappear first.
float woven_stripe(float position, float center, float half_width, float aa) {
  // Filter both sides of the thread when they fall inside the same pixel.
  float d = abs(position - center);
  return smoothstep(-aa, aa, half_width - d) - smoothstep(-aa, aa, -half_width - d);
}

vec3 apply_cloak_trim(vec3 base, vec2 tex) {
  vec2 texel = max(fwidth(tex), vec2(0.0001));
  bool saddlecloth = tex.x >= k_saddlecloth_uv_offset;
  float u = tex.x - (saddlecloth ? k_saddlecloth_uv_offset : k_cloth_uv_offset);
  if (u < 0.0 || u > 1.0) {
    return base;
  }
  float hem = 1.0 - tex.y;
  float edge = min(u, 1.0 - u);
  float aa = texel.y * 0.65;
  float visible = 1.0 - smoothstep(0.024, 0.085, texel.y);
  float border = 1.0 - smoothstep(0.084 - aa, 0.084 + aa, hem);
  float stripe =
      woven_stripe(hem, 0.066, 0.006, aa) + woven_stripe(hem, 0.020, 0.009, aa);
  float piping = woven_stripe(edge, 0.024, 0.006, texel.x * 0.65) *
                 smoothstep(0.22, 0.56, tex.y) *
                 (1.0 - smoothstep(0.015, 0.048, texel.x));
#if SOI_SURFACE_DETAIL
  float stitch = abs(fract(u * 18.0) - 0.5);
  float diamond = abs(hem - 0.045) + stitch * 0.044;
  stripe += woven_stripe(diamond, 0.012, 0.0035, aa + texel.x * 0.4) *
            (1.0 - smoothstep(0.008, 0.026, max(texel.x, texel.y)));
#endif
  if (saddlecloth) {
    // A woven lozenge on the rear quarter, clear of the rider's calf.
    float motif = abs(u - 0.196) * 1.46 + abs(hem - 0.302);
    float filter_width = 0.70 * (texel.x * 1.46 + texel.y);
    float motif_fade = 1.0 - smoothstep(0.025, 0.08, filter_width);
    stripe += (woven_stripe(motif, 0.162, 0.015, filter_width) +
               woven_stripe(motif, 0.062, 0.014, filter_width)) *
              motif_fade;
    base *= 0.84 + 0.16 * smoothstep(0.0, 0.68, tex.y);
  }
  vec3 thread = mix(vec3(0.86, 0.62, 0.27), base, 0.24);
  vec3 dyed = base * (1.0 - 0.35 * border * visible);
  return mix(dyed, thread, clamp(stripe + piping, 0.0, 1.0) * visible);
}

// GarmentDetail in garment_shell.h projects these bands on the rest mesh.
// Attenuate stitching before the underlying blocks of colour as we zoom out.
vec3 apply_garment_detail(vec3 base, vec2 tex) {
  vec2 aa = max(fwidth(tex) * 0.6, vec2(0.0001));
  if (tex.x < 18.0 || tex.x > 27.0) {
    return base;
  }
  float x = abs(fract(tex.x * 0.5) * 2.0 - 0.5);
  float y = tex.y;
  float detail = 1.0 - smoothstep(0.030, 0.120, max(aa.x, aa.y));
  vec3 brass = vec3(0.82, 0.56, 0.23);
  if (tex.x <= 19.0) {
    float seam = woven_stripe(x, 0.213, 0.031, aa.x);
    float collar = smoothstep(0.92 - aa.y, 0.92 + aa.y, y);
    float cord = woven_stripe(x, 0.213, 0.006, aa.x);
    vec3 dyed = base * mix(0.82, 1.04, smoothstep(0.05, 0.62, y));
    dyed *= 1.0 - 0.35 * max(seam, collar) * detail;
    return mix(dyed, brass, 0.38 * cord * detail);
  }
  if (tex.x <= 21.0) {
    float band = 1.0 - smoothstep(0.20 - aa.y, 0.20 + aa.y, y);
    float braid =
        woven_stripe(y, 0.134, 0.018, aa.y) + woven_stripe(y, 0.059, 0.011, aa.y);
    vec3 dyed = base * (1.0 - 0.36 * band * detail);
    return mix(dyed, brass, 0.75 * braid * detail);
  }
  if (tex.x <= 23.0) {
    float sole = smoothstep(0.16 - aa.y, 0.16 + aa.y, y);
    float welt = woven_stripe(y, 0.188, 0.025, aa.y);
    float toe = smoothstep(0.25, 0.62, y + x * 0.28);
    vec3 leather = base * mix(0.32, 1.12 - 0.25 * toe, sole);
    return mix(leather, base * 1.45, welt * detail);
  }
  if (tex.x <= 25.0) {
    float edge = woven_stripe(y, 0.90, 0.030, aa.y);
    float crest = abs(y - 0.56) * 0.37 + x;
    float brooch = woven_stripe(crest, 0.078, 0.016, aa.x + aa.y * 0.37);
    float stud = 1.0 - smoothstep(0.016, 0.043, crest);
    // A pair of swept leaves, like the gold on the scutum. The dark cut
    // around each leaf keeps the brass legible on pale linen as well as mail.
    float leaf = abs(y - 0.45 + 0.85 * (x - 0.23)) + 0.55 * abs(x - 0.23);
    float blur = aa.y + 1.4 * aa.x;
    float wing = 1.0 - smoothstep(0.062 - blur, 0.062 + blur, leaf);
    float cut = woven_stripe(leaf, 0.078, 0.016, blur);
    vec3 dyed = base * mix(0.72, 1.05, smoothstep(0.03, 0.52, y));
    dyed *= 1.0 - 0.42 * cut * detail;
    return mix(dyed, brass, max(max(edge, wing), brooch + stud) * detail * 0.92);
  }
  if (y < 0.0) {
    return base;
  }
  float buckle = max(x, abs(y - 0.5) * 0.20);
  float rim = woven_stripe(buckle, 0.064, 0.017, max(aa.x, 0.2 * aa.y));
  float dots = length(vec2(abs(x - 0.225) - 0.075, (y - 0.5) * 0.16));
  float studs = 1.0 - smoothstep(0.017 - aa.x, 0.017 + aa.x, dots);
  // A lozenge punched between each pair of studs.
  float stamp = abs(x - 0.225) + abs(y - 0.5) * 0.16;
  float groove = woven_stripe(stamp, 0.036, 0.009, aa.x + 0.16 * aa.y);
  vec3 leather = base * (1.0 - 0.48 * groove * detail);
  return mix(leather, brass, max(studs, rim) * detail);
}

const float k_pelt_uv_offset = -16.0;
const vec2 k_pelt_rosette_grid = vec2(4.2, 4.6);
const vec3 k_pelt_spot = vec3(0.060, 0.040, 0.024);

vec2 pelt_hash2(vec2 cell) {
  vec2 p = vec2(dot(cell, vec2(127.1, 311.7)), dot(cell, vec2(269.5, 183.3)));
  return fract(sin(p) * 43758.5453);
}

vec3 apply_pelt_pattern(vec3 base, vec2 tex) {
  vec2 p = vec2(tex.x - k_pelt_uv_offset, tex.y) * k_pelt_rosette_grid;
  float footprint = max(fwidth(p.x), fwidth(p.y));
  if (tex.x > k_pelt_uv_offset + 4.0) {
    return base;
  }

  vec2 cell = floor(p);
  float nearest = 8.0;
  vec2 to_center = vec2(0.0);
  vec2 nearest_seed = vec2(0.0);
  for (int y = -1; y <= 1; ++y) {
    for (int x = -1; x <= 1; ++x) {
      vec2 neighbour = cell + vec2(float(x), float(y));
      vec2 seed = pelt_hash2(neighbour);
      vec2 offset = neighbour + 0.18 + seed * 0.64 - p;
      float d = length(offset);
      if (d < nearest) {
        nearest = d;
        to_center = offset;
        nearest_seed = seed;
      }
    }
  }

  float radius = mix(0.28, 0.38, nearest_seed.x);
  float ring = smoothstep(radius - 0.15, radius - 0.08, nearest) *
               (1.0 - smoothstep(radius + 0.03, radius + 0.09, nearest));
  float angle = atan(to_center.y, to_center.x);
  float petals = 3.0 + floor(nearest_seed.y * 2.0);
  float breaks = smoothstep(
      0.18, 0.30, abs(fract(angle / 6.2831853 * petals + nearest_seed.x) - 0.5));
  float spots = ring * breaks;
  float heart = 1.0 - smoothstep(radius - 0.16, radius - 0.08, nearest);

  vec3 ground = base * mix(0.92, 1.06, nearest_seed.y);
  vec3 heart_tone = base * vec3(0.80, 0.66, 0.50);
  vec3 pelt = mix(ground, heart_tone, heart * 0.75);
  pelt = mix(pelt, k_pelt_spot, spots);

  float average = 0.22;
  vec3 far_pelt = mix(base * 0.92, k_pelt_spot, average);
  return mix(pelt, far_pelt, smoothstep(0.25, 0.60, footprint));
}

#if SOI_QUALITY_TIER == SOI_TIER_LOW
// Keep weapons, faces and team colors readable in commander mode. In wide
// shots the uniform palette already contains the important color boundaries.
vec3 shade_low_character(vec3 base,
                         vec3 normal,
                         vec3 world_position,
                         int material_id,
                         int color_role,
                         bool blade_glow,
                         float zoom) {
  vec3 sun = environment_direct_light(normal, 0.25);
  vec3 sky = character_sky_color(material_id, color_role) *
             max(environment_ambient_intensity(), 0.29);
  vec3 light = sky * (0.90 + normal.y * 0.10) + sun;
  vec3 local = local_lighting(world_position, normal);
  vec3 color = base * (light * environment_exposure() + local / (1.0 + local * 0.55));
  if (blade_glow) {
    return color +
           soi_blade_glow(base, normal, normalize(u_camera_position - world_position));
  }
  return apply_zoom_readability(color, zoom);
}
#endif
