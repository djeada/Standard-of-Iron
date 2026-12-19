#include "character_shading.glsl"
#include "directional_shadows.glsl"
#include "noise.glsl"

// Fixed vertex roles used by skeleton_humanoid_creature_spec. These never
// consume an instance palette entry, even when equipment uses all 32 colours.
const int k_skeleton_bone_role = 64;
const int k_skeleton_cavity_role = 65;
const int k_skeleton_ember_role = 66;

#if SOI_CHARACTER_WANTS(SOI_CHARACTER_HUMANOID)
vec3 shade_skeleton(int role, vec2 uv, vec3 world, vec3 normal, float extinguish) {
  const vec3 cavity = vec3(0.0016, 0.0010, 0.0015);
  if (role == k_skeleton_cavity_role) {
    return cavity;
  }

  vec3 view_dir = normalize(u_camera_position - world);
  float facing = clamp(dot(normal, view_dir), 0.0, 1.0);
  if (role == k_skeleton_ember_role) {
    float hot = facing * facing;
    hot *= hot;
    vec3 coal = vec3(1.66, 0.036, 0.004) + vec3(5.20, 0.95, 0.062) * hot;
    return mix(coal, cavity, smoothstep(0.0, 1.0, extinguish));
  }

  float night = environment_night_amount();
  float up = normal.y * 0.5 + 0.5;
  float zoom = readable_zoom(world);
  vec3 ivory = mix(vec3(0.63, 0.69, 0.73), vec3(0.53, 0.73, 0.82), night);
  vec3 ambient = mix(environment_ground_bounce_color(), environment_sky_color(), up);
  ambient *= max(environment_ambient_intensity(), 0.29);
  vec3 direct = environment_direct_light(normal, 0.16);
  vec3 local = local_lighting(world, normal);
  vec3 light = (ambient + direct) * environment_exposure();
  float edge = 1.0 - facing;
#if SOI_SURFACE_DETAIL
  // The porous grain follows the bone's own surface as the skeleton moves.
  float footprint = max(fwidth(uv.x), fwidth(uv.y));
  float detail = 1.0 - smoothstep(0.006, 0.037, footprint);
  if (detail > 0.0) {
    float grain = soi_noise2(uv * vec2(47.0, 31.0));
    float pits = soi_noise2(uv * vec2(11.0, 13.0));
    ivory *=
        1.0 + detail * (0.18 * (grain - 0.50) - 0.135 * smoothstep(0.70, 0.93, pits));
  }
  light = apply_directional_shadow(light, world, normal);
#endif
  light += local / (1.0 + local * 0.61);
  vec3 floor_light = mix(vec3(0.125, 0.192, 0.206), vec3(0.036, 0.098, 0.110), night);
  vec3 color = ivory * max(light, floor_light * (0.64 + up * 0.85 + zoom * 0.38));
  vec3 rim = mix(vec3(0.030, 0.144, 0.135), vec3(0.058, 0.254, 0.269), night);
  return color + rim * edge * edge * edge * (0.42 + 0.58 * up);
}
#endif

#if SOI_SURFACE_DETAIL
// Close-up response to the actual sky and key for this frame. Keep the
// existing team palette and distance shading outside the portrait range.
vec3 finish_close_surface(vec3 color,
                          vec3 base,
                          vec3 normal,
                          vec3 world,
                          vec2 uv,
                          int material,
                          int role,
                          int palette_size,
                          float closure) {
  vec3 eye = u_camera_position - world;
  float distance2 = dot(eye, eye);
  vec2 texel = fwidth(uv);
  if (distance2 >= 196.0) {
    return color;
  }
  float proximity = 1.0 - smoothstep(25.0, 196.0, distance2);
  float detail = 1.0 - smoothstep(0.006, 0.036, max(texel.x, texel.y));
  float night = environment_night_amount();
  vec3 view_dir = eye * inversesqrt(max(distance2, 1.e-6));
  vec3 light = environment_primary_direction();
  vec3 sky = environment_sky_color();
  vec3 key = environment_primary_color() * environment_primary_intensity();
  float facing = clamp(dot(normal, view_dir), 0.0, 1.0);
  float edge = 1.0 - facing;
  float up = normal.y * 0.5 + 0.5;
  float backlight = max(-dot(normal, light), 0.0);
  vec3 half_dir = view_dir + light;
  half_dir *= inversesqrt(max(dot(half_dir, half_dir), 1.e-5));
  float reflection = max(dot(normal, half_dir), 0.0);
  vec3 lit = color;

#if SOI_CHARACTER_WANTS(SOI_CHARACTER_HUMANOID)
  if (material == 0) {
    if (role == k_humanoid_role_skin) {
      if (abs(uv.x - k_face_feature_uv) < 0.5) {
        int tone = int(uv.y + 0.5);
        if (tone == 3) {
          // A reflection in the cornea stays visible under a helmet brim.
          float clear = 1.0 - smoothstep(0.22, 0.56, closure);
          lit = mix(lit, vec3(1.48, 1.42, 1.24) * (1.0 - night * 0.42), clear);
        } else if (tone == 2 || tone == 4 || tone == 5) {
          float visible = tone == 4 ? 1.0 : (1.0 - smoothstep(0.0, 0.5, closure));
          lit = mix(lit, min(lit, base * 1.15 + 0.003), visible);
        }
      } else {
        // Warm light comes through thin skin at an edge, especially when
        // the key is behind the cheek. Keep night interiors cool.
        float scatter = backlight * (0.32 + 0.68 * edge * edge);
        lit += base * vec3(0.26, 0.072, 0.038) * key * scatter;
        lit += base * vec3(0.078, 0.029, 0.017) * (1.0 - up) * (1.0 - night);
        lit += base * vec3(0.046, 0.034, 0.040) * night * facing;
        lit += sky * (0.056 * edge * edge * up);
        float highlight = max(lit.r, max(lit.g, lit.b));
        lit /= 1.0 + 0.24 * max(0.0, highlight - 0.55);
      }
    } else if (role == k_humanoid_hair_role) {
      lit += (0.11 * sky + 0.16 * key * backlight) * edge * edge * up;
    } else {
      float metal = role == k_humanoid_role_metal ? 1.0 : 0.0;
      if (role > k_humanoid_last_body_role) {
        metal = humanoid_equipment_metal_weight(base);
      }
      if (metal > 0.0) {
        // A broad reflected horizon under a tighter highlight gives a
        // curved helmet a different finish from the linen beneath it.
        vec3 reflected = reflect(-view_dir, normal);
        float horizon = smoothstep(-0.15, 0.22, reflected.y);
        vec3 mirrored = mix(environment_ground_bounce_color(), sky, horizon);
        vec3 tint = mix(vec3(1.0), base, 0.65);
        vec3 sheen = mirrored * (0.056 + 0.16 * edge * edge);
        sheen += key * (0.34 * pow(reflection, 64.0));
        lit += metal * tint * sheen;
        lit *= 1.0 - 0.13 * metal * (1.0 - horizon);
      } else if (role == k_humanoid_role_leather ||
                 role == k_humanoid_role_leather_dark) {
        lit += key * pow(reflection, 23.0) * 0.046;
        lit *= 1.0 + detail * 0.12 * (soi_noise2(uv * vec2(27.0, 41.0)) - 0.5);
      } else if (role == k_humanoid_role_cloth || role == k_humanoid_role_cloth_dark) {
        vec2 weave = sin(uv * vec2(377.0, 491.0));
        lit *= 1.0 + detail * 0.052 * weave.x * weave.y;
        lit += (key * backlight + sky) * 0.036 * edge * edge * up;
      }
    }
  }
#endif

  bool horse = material == 6;
  bool animal = material == k_wildlife_material;
  bool elephant = material == k_elephant_material;
  if ((animal || horse) && (role == 8 || (animal && role == 9))) {
    // Reflect the sky in the dark eye without bleaching the whole pupil.
    vec3 gleam_dir = normalize(view_dir + vec3(0.0, 0.36, 0.0) + 0.20 * light);
    float glint = pow(max(dot(normal, gleam_dir), 0.0), 74.0);
    if (role == 8) {
      lit = min(lit, vec3(0.026, 0.017, 0.013));
    }
    lit += glint * mix(vec3(1.14, 1.04, 0.83), vec3(0.39, 0.49, 0.74), night);
    lit += sky * 0.08 * up * edge;
  } else if ((animal && role <= 5) || (horse && role <= 6 && role != 4)) {
    bool wool = animal && palette_size == 8 && role <= 4;
    vec2 scale = wool ? vec2(24.0, 18.0) : vec2(58.0, 9.0);
    float fibre = soi_noise2(uv * scale) - 0.50;
    float rough = wool ? 0.26 : 0.18;
    lit *= 1.0 + detail * rough * fibre;
    lit *= mix(vec3(1.0), vec3(1.052, 0.99, 0.92), (1.0 - night) * float(wool));
    vec3 fuzz = key * (0.045 + 0.18 * backlight) + sky * 0.074;
    lit += fuzz * edge * edge * (0.35 + up * 0.65);
    if (horse && (role == 5 || role == 6)) {
      lit += 0.093 * key * pow(reflection, 12.0);
    }
  } else if (elephant && role == k_elephant_role_eye && uv.x < -6.5) {
    float spark = 1.0 - smoothstep(0.11, 0.28, length(uv - vec2(-8.25, 0.28)));
    lit = mix(lit, vec3(1.20, 1.09, 0.89) * (1.0 - night * 0.48), spark);
  } else if (elephant && role == k_elephant_role_tusk) {
    lit += 0.11 * key * pow(reflection, 31.0) + 0.05 * sky * edge * edge;
  } else if (elephant) {
    float crease = soi_noise2(uv * vec2(13.0, 39.0));
    lit *= 1.0 - 0.16 * detail * (1.0 - smoothstep(0.16, 0.44, crease));
    lit += vec3(0.088, 0.046, 0.028) * key * edge * backlight;
  }
  return mix(color, lit, proximity);
}
#endif
