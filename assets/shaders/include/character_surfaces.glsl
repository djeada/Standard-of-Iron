#include "character_shading.glsl"
#include "directional_shadows.glsl"
#include "noise.glsl"
#include "surface_detail.glsl"

#if SOI_SURFACE_DETAIL
// Unit-width intervals authored in render/geom/equipment_uv.h.
const float k_mantle_u = 30.0;
const float k_plume_u = 32.0;
const float k_blade_u = 34.0;
const float k_shield_face_u = 36.0;
const float k_shield_back_u = 38.0;

bool on_panel(float u, float origin) {
  return u >= origin && u <= origin + 1.0;
}

// Veteran wool and horsehair borrow the strap dye. Keep the actual palette
// role for wear and team colour, but light each surface as its own material.
int equipment_lighting_role(int role, float u) {
  if (role == k_humanoid_role_leather_dark &&
      (on_panel(u, k_mantle_u) || on_panel(u, k_plume_u))) {
    return k_humanoid_role_cloth_dark;
  }
  if (on_panel(u, k_shield_face_u) || on_panel(u, k_shield_back_u)) {
    return 0; // Painted wood, even if a pale faction colour resembles steel.
  }
  return role;
}

// Give the sharpened margin a narrow highlight and a darker grind line.
// The coordinate follows each bevel to the point, including curved blades.
vec3 honed_edge(vec3 base, vec2 uv) {
  float pixel = max(fwidth(uv.x), 0.0001);
  if (!on_panel(uv.x, k_blade_u)) {
    return base;
  }
  float across = uv.x - k_blade_u;
  float edge = smoothstep(0.82 - pixel, 0.86 + pixel, across);
  float grind = woven_stripe(across, 0.79, 0.035, pixel);
  float visible = 1.0 - smoothstep(0.10, 0.50, pixel);
  return base * (1.0 + visible * (0.32 * edge - 0.17 * grind));
}

// Fade a pattern as its repeat approaches two pixels. Keep directional
// grain on long, narrow surfaces when the other axis is foreshortened.
float grain_visibility(vec2 texel, vec2 frequency) {
  vec2 step_size = texel * frequency;
  return 1.0 - smoothstep(0.24, 0.50, max(step_size.x, step_size.y));
}
#endif

#if SOI_SURFACE_DETAIL
// The stuff a figure wears or is covered with. Skin, hair, eyes and painted boards are
// drawn elsewhere and stay as they are.
SoiSurface soi_character_surface(SoiPlace at,
                                 SoiPlace modelled,
                                 vec3 normal,
                                 vec3 base,
                                 int material,
                                 int role,
                                 float u,
                                 bool polished) {
#if SOI_CHARACTER_WANTS(SOI_CHARACTER_HUMANOID)
  if (material == 0) {
    if (role == k_humanoid_role_cloth || role == k_humanoid_role_cloth_dark) {
      return soi_clothe_surface(at, modelled, normal, k_surface_wool, 0.46, 1.3);
    }
    if (role == k_humanoid_role_leather || role == k_humanoid_role_leather_dark) {
      return soi_clothe_surface(at, modelled, normal, k_surface_leather, 0.40, 1.2);
    }
    bool metal = polished || role == k_humanoid_role_metal ||
                 (role > k_humanoid_last_body_role && !on_panel(u, k_shield_face_u) &&
                  humanoid_equipment_metal_weight(base) > 0.5);
    if (metal && !on_panel(u, k_blade_u)) {
      return soi_clothe_surface(at, modelled, normal, k_surface_bronze, 0.42, 0.9);
    }
    if (on_panel(u, k_shield_back_u)) {
      return soi_clothe_surface(at, modelled, normal, k_surface_timber, 0.60, 1.4);
    }
    return soi_plain_surface(normal);
  }
#endif
  bool coat = (material == k_wildlife_material && role <= 5) ||
              (material == 6 && role <= 6 && role != 4);
  if (coat) {
    return soi_clothe_surface(at, modelled, normal, k_surface_hide, 0.55, 0.7);
  }
  if (material == k_elephant_material && !polished && role != k_elephant_role_eye &&
      role != k_elephant_role_tusk) {
    return soi_clothe_surface(at, modelled, normal, k_surface_leather, 1.30, 1.6);
  }
  return soi_plain_surface(normal);
}
#endif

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
  vec3 ivory = mix(vec3(0.74, 0.71, 0.65), vec3(0.53, 0.73, 0.82), night);
  // Bone is pale enough to take on a blue sky whole. By day it keeps its own colour.
  vec3 sky = environment_sky_color();
  sky = mix(vec3(dot(sky, vec3(0.2126, 0.7152, 0.0722))), sky, mix(0.28, 1.0, night));
  vec3 ambient = mix(environment_ground_bounce_color(), sky, up);
  ambient *= max(environment_ambient_intensity(), 0.29);
  vec3 direct = environment_direct_light(normal, 0.16);
  vec3 local = local_lighting(world, normal);
  vec3 light = (ambient + direct) * environment_exposure();
  float edge = 1.0 - facing;
#if SOI_SURFACE_DETAIL
  // The porous grain follows the bone's own surface as the skeleton moves.
  vec2 texel = fwidth(uv);
  const vec2 pores = vec2(47.0, 31.0);
  const vec2 pits_scale = vec2(11.0, 13.0);
  float detail = grain_visibility(texel, pits_scale);
  if (detail > 0.0) {
    float grain = (soi_noise2(uv * pores) - 0.50) * grain_visibility(texel, pores);
    float pits = soi_noise2(uv * pits_scale);
    ivory *= 1.0 + 0.18 * grain - 0.135 * detail * smoothstep(0.70, 0.93, pits);
    // The skull panel runs from the brow to the nape. Let its midline
    // branch toward each temple, following the grain already on the bone.
    if (on_panel(uv.x, 40.0)) {
      float wander = 0.038 * (pits - 0.5) + 0.021 * grain;
      float across = abs(uv.x - 40.5 + wander);
      float midline = max(across, abs(uv.y - 0.533) - 0.164);
      float branches = abs(abs(uv.y - 0.533 + wander) - 0.16 - 0.19 * across);
      float groove = min(midline, branches);
      float fade = 1.0 - smoothstep(0.130, 0.249, across);
      float width = 0.007 + max(texel.x, texel.y);
      ivory *= 1.0 - 0.40 * fade * detail * (1.0 - smoothstep(0.0, width, groove));
    }
  }
  light = apply_directional_shadow(light, world, normal);
#endif
  light += local / (1.0 + local * 0.61);
  vec3 floor_light = mix(vec3(0.176, 0.178, 0.180), vec3(0.036, 0.098, 0.110), night);
  vec3 color = ivory * max(light, floor_light * (0.64 + up * 0.85 + zoom * 0.38));
  vec3 rim = mix(vec3(0.062, 0.098, 0.090), vec3(0.058, 0.254, 0.269), night);
  return color + rim * edge * edge * edge * (0.42 + 0.58 * up);
}
#endif

#if SOI_SURFACE_DETAIL
// What a polished plate mirrors in the direction `ray`.
vec3 polished_scene(vec3 ray, vec3 sky, vec3 key) {
  vec3 earth = environment_ground_bounce_color() * (0.62 + 0.42 * key);
  float above = max(ray.y, 0.0);
  vec3 dome = sky * (0.36 + 0.66 * exp(-5.0 * above));
  dome += key * 0.10 * exp(-9.0 * above);
  return mix(earth, dome, smoothstep(-0.10, 0.06, ray.y));
}

float luminance_ratio(vec3 lit, vec3 base) {
  const vec3 luma = vec3(0.2126, 0.7152, 0.0722);
  return dot(lit, luma) / max(dot(base, luma), 0.02);
}

vec3 polished_plate(vec3 color,
                    vec3 base,
                    vec3 normal,
                    vec3 view_dir,
                    vec3 light,
                    vec3 sky,
                    vec3 key,
                    float edge) {
  // Polished plate shows the scene around it, tinted by the metal: earth
  // below, a bright band of sky on the horizon, deeper sky overhead.
  vec3 reflected = reflect(-view_dir, normal);
  vec3 tint = metal_reflectance(base);
  float fresnel = 0.62 + 0.38 * edge * edge;
  vec3 mirrored = polished_scene(reflected, sky, key) * fresnel;
  float sun = max(dot(reflected, light), 0.0);
  vec3 glint = key * (0.95 * pow(sun, 42.0) + 0.16 * pow(sun, 7.0));
  float shade = 0.40 + 0.60 * clamp(luminance_ratio(color, base), 0.0, 1.0);
  return color * 0.62 + tint * (mirrored + glint * shade);
}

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
                          float closure,
                          bool polished) {
  vec3 eye = u_camera_position - world;
  float distance2 = dot(eye, eye);
  vec2 texel = fwidth(uv);
  if (distance2 >= 196.0) {
    return color;
  }
  float proximity = 1.0 - smoothstep(25.0, 196.0, distance2);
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
        } else if (tone <= 2) {
          // A bright sky reflected off the cornea is still visible in shadow.
          // Suppress the skin specular over the dark pupil and the upper lid.
          float open_eye = 1.0 - smoothstep(0.02, 0.45, closure);
          vec3 skylight = mix(vec3(0.64, 0.65, 0.68), vec3(0.094, 0.13, 0.24), night);
          vec3 cornea = max(min(lit, base * 1.24 + 0.004), base * skylight);
          lit = mix(lit, cornea, open_eye);
        } else if (tone == 4 || tone == 5) {
          float visible = tone == 4 ? 1.0 : (1.0 - smoothstep(0.0, 0.5, closure));
          vec3 pigment = min(lit, base * 1.15 + 0.003);
          if (tone == 4) {
            pigment = max(pigment, base * mix(0.60, 0.12, night));
          }
          lit = mix(lit, pigment, visible);
        }
      } else {
        // Warm light comes through thin skin at an edge, especially when
        // the key is behind the cheek. Keep night interiors cool.
        float scatter = backlight * (0.32 + 0.68 * edge * edge);
        lit += base * vec3(0.26, 0.072, 0.038) * key * scatter;
        lit += base * vec3(0.078, 0.029, 0.017) * (1.0 - up) * (1.0 - night);
        lit += base * vec3(0.046, 0.034, 0.040) * night * facing;
        lit += sky * (0.056 * edge * edge * up);
        // Warm ground bounce softens the transition into shade at the
        // cheek and under the brow. Keep the character's own skin colour.
        float shadow = 1.0 - smoothstep(0.18, 0.86, portrait_light_ratio(lit, base));
        float indirect = (0.047 + 0.19 * shadow) * (0.38 + 0.62 * facing);
        lit +=
            base * mix(vec3(1.0, 0.82, 0.71), vec3(0.18, 0.24, 0.42), night) * indirect;
        float highlight = max(lit.r, max(lit.g, lit.b));
        lit /= 1.0 + 0.24 * max(0.0, highlight - 0.55);
      }
    } else if (role == k_humanoid_hair_role) {
      lit += (0.11 * sky + 0.16 * key * backlight) * edge * edge * up;
      if (uv.y >= 4.0) {
        // The second coordinate follows the combed locks. Filter the fine
        // strands away before they can shimmer in a moving crowd.
        float fine = 1.0 - smoothstep(0.35, 0.85, texel.y);
        float strand = cos(uv.y * 3.6) + 0.38 * cos(uv.y * 6.9);
        lit *= 1.0 + 0.10 * fine * strand;
        float shine = pow(reflection, 16.0) * (1.0 + 0.35 * fine * strand);
        lit += (key * 0.045 + sky * 0.09) * shine;
        // A broad, brown sheen along the direction of the combed locks.
        float ribbon = 1.0 - smoothstep(0.02, 0.32, abs(dot(normal, half_dir) - 0.78));
        vec3 tint = sqrt(max(base, vec3(0.0)));
        lit +=
            tint * (0.125 * key + 0.085 * sky) * ribbon * (1.0 + 0.3 * fine * strand);
      }
    } else if (on_panel(uv.x, k_shield_face_u) || on_panel(uv.x, k_shield_back_u)) {
      // The paint shows a trace of the same vertical grain as the bare back.
      bool painted = on_panel(uv.x, k_shield_face_u);
      vec2 board = vec2(uv.x - (painted ? k_shield_face_u : k_shield_back_u), uv.y);
      const vec2 grain = vec2(34.0, 3.0);
      float streak = soi_noise2(board * grain) - 0.5;
      lit *= 1.0 + (painted ? 0.10 : 0.24) * grain_visibility(texel, grain) * streak;
      lit += key * (painted ? 0.044 : 0.018) * pow(reflection, 12.0);
    } else if (on_panel(uv.x, k_plume_u)) {
      // Denser roots and fine, light-catching fibres running out of the socket.
      float u = uv.x - k_plume_u;
      const vec2 fibres = vec2(56.0, 2.0);
      const vec2 locks = vec2(15.0, 1.0);
      vec2 plume = vec2(u, uv.y);
      float streak = soi_noise2(plume * fibres) - 0.5;
      float lock = soi_noise2(plume * locks) - 0.5;
      float tip = smoothstep(0.0, 0.92, uv.y);
      lit *= 0.78 + 0.30 * tip + 0.26 * grain_visibility(texel, locks) * lock +
             0.42 * grain_visibility(texel, fibres) * streak;
      lit += sqrt(max(base, vec3(0.0))) * (sky + key * backlight) *
             (0.034 + 0.11 * edge) * tip;
    } else {
      float metal = role == k_humanoid_role_metal ? 1.0 : 0.0;
      if (polished) {
        metal = 1.0;
      } else if (role > k_humanoid_last_body_role) {
        metal = humanoid_equipment_metal_weight(base);
      }
      if (metal > 0.0) {
        vec3 plate =
            polished_plate(color, base, normal, view_dir, light, sky, key, edge);
        lit = mix(lit, plate, metal);
      } else if (role == k_humanoid_role_leather ||
                 role == k_humanoid_role_leather_dark) {
        lit += key * pow(reflection, 23.0) * 0.046;
        const vec2 grain = vec2(27.0, 41.0);
        float pores = soi_noise2(uv * grain) - 0.5;
        lit *= 1.0 + grain_visibility(texel, grain) * 0.12 * pores;
      } else if (role == k_humanoid_role_cloth || role == k_humanoid_role_cloth_dark) {
        const vec2 threads = vec2(60.0, 78.0);
        vec2 weave = sin(uv * threads * 6.2831853);
        lit *= 1.0 + grain_visibility(texel, threads) * 0.070 * weave.x * weave.y;
        if (on_panel(uv.x, k_mantle_u)) {
          vec2 cloth = vec2(uv.x - k_mantle_u, uv.y);
          const vec2 nap = vec2(24.0, 14.0);
          float fibre = soi_noise2(cloth * nap) - 0.5;
          float selvedge = 0.5 - abs(cloth.x - 0.5);
          float seam = woven_stripe(selvedge, 0.025, 0.006, max(texel.x, 0.0001));
          lit *= 1.0 + 0.13 * grain_visibility(texel, nap) * fibre -
                 0.24 * seam * (1.0 - smoothstep(0.008, 0.035, texel.x));
        }
        lit += (key * backlight + sky) * 0.036 * edge * edge * up;
        float fold = 1.0 - smoothstep(0.12, 0.68, portrait_light_ratio(lit, base));
        lit += base * (0.046 + 0.115 * fold) * (1.0 - 0.8 * night);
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
    lit *= 1.0 + grain_visibility(texel, scale) * rough * fibre;
    lit *= mix(vec3(1.0), vec3(1.052, 0.99, 0.92), (1.0 - night) * float(wool));
    vec3 fuzz = key * (0.045 + 0.18 * backlight) + sky * 0.074;
    lit += fuzz * edge * edge * (0.35 + up * 0.65);
    if (horse && (role == 5 || role == 6)) {
      lit += 0.093 * key * pow(reflection, 12.0);
    }
  } else if (elephant && polished) {
    lit = polished_plate(color, base, normal, view_dir, light, sky, key, edge);
  } else if (elephant && role == k_elephant_role_eye && uv.x < -6.5) {
    float spark = 1.0 - smoothstep(0.11, 0.28, length(uv - vec2(-8.25, 0.28)));
    lit = mix(lit, vec3(1.20, 1.09, 0.89) * (1.0 - night * 0.48), spark);
  } else if (elephant && role == k_elephant_role_tusk) {
    lit += 0.11 * key * pow(reflection, 31.0) + 0.05 * sky * edge * edge;
  } else if (elephant) {
    const vec2 wrinkles = vec2(13.0, 39.0);
    float detail = grain_visibility(texel, wrinkles);
    float crease = soi_noise2(uv * wrinkles);
    lit *= 1.0 - 0.16 * detail * (1.0 - smoothstep(0.16, 0.44, crease));
    lit += vec3(0.088, 0.046, 0.028) * key * edge * backlight;
  }
  return mix(color, lit, proximity);
}
#endif
