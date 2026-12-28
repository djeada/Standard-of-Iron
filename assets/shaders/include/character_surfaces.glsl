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
  float ridge = 1.0 - smoothstep(0.0, 0.16 + pixel, across);
  return base * (1.0 + visible * (0.52 * edge - 0.25 * grind + 0.13 * ridge));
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
                                 float metal,
                                 int material,
                                 int role,
                                 int palette_size,
                                 float u) {
#if SOI_CHARACTER_WANTS(SOI_CHARACTER_HUMANOID)
  if (material == 0) {
    if (role == k_humanoid_role_cloth || role == k_humanoid_role_cloth_dark) {
      // Horsehair runs in long locks. The close-up pass draws it along
      // the authored coordinates without a wool weave crossing it.
      if (on_panel(u, k_plume_u)) {
        return soi_plain_surface(normal);
      }
      return soi_clothe_surface(at, modelled, normal, k_surface_wool, 0.32, 0.88);
    }
    if (role == k_humanoid_role_leather || role == k_humanoid_role_leather_dark) {
      return soi_clothe_surface(at, modelled, normal, k_surface_leather, 0.40, 1.2);
    }
    if (metal > 0.0 && !on_panel(u, k_blade_u)) {
      SoiSurface plate =
          soi_clothe_surface(at, modelled, normal, k_surface_bronze, 0.22, 0.42);
      return soi_blend_surface(soi_plain_surface(normal), plate, metal);
    }
    if (on_panel(u, k_shield_back_u)) {
      return soi_clothe_surface(at, modelled, normal, k_surface_timber, 0.60, 1.4);
    }
    return soi_plain_surface(normal);
  }
#endif
  if (is_sheep(material, palette_size)) {
    return is_wool(material, role, palette_size)
               ? soi_clothe_surface(at, modelled, normal, k_surface_fleece, 0.30, 0.38)
           : role == k_sheep_role_face
               ? soi_clothe_surface(at, modelled, normal, k_surface_hide, 0.20, 0.22)
               : soi_plain_surface(normal);
  }
  if (is_monkey(material, palette_size)) {
    float hair = role == k_monkey_role_coat ? monkey_hair(u) : 0.0;
    return soi_clothe_surface(at, modelled, normal, k_surface_hide, 0.26, 0.5 * hair);
  }
  bool coat = (material == k_wildlife_material && role <= 5) ||
              (material == 6 && role <= 6 && role != 4);
  if (coat) {
    return soi_clothe_surface(at, modelled, normal, k_surface_hide, 0.55, 0.7);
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
// The horizon is brighter towards the key. Spread its reflection on
// weathered metal and on small curved parts within a single pixel.
vec3 polished_scene(vec3 ray, vec3 light, vec3 sky, vec3 key, float blur) {
  float sunward = max(dot(ray.xz, light.xz), 0.0);
  float horizon = 1.0 - smoothstep(0.0, 0.24 + blur, abs(ray.y - 0.10));
  float high = smoothstep(0.12, 0.90, ray.y);
  vec3 dome = sky * mix(0.78, 0.38, high);
  dome += (sky * 0.62 + key * (0.28 + 0.54 * sunward)) * horizon;
  float ground = smoothstep(0.06, 0.85, -ray.y);
  vec3 earth = environment_ground_bounce_color() * (0.22 + 0.84 * ground);
  return mix(earth, dome, smoothstep(-0.09 - blur, 0.08 + blur, ray.y));
}

struct CharacterFinish {
  vec3 palette;
  float metal;
  float height;
  vec2 wear;
  float variance;
  float shadow;
};

vec3 polished_plate(vec3 color,
                    vec3 base,
                    vec3 normal,
                    vec3 view_dir,
                    vec3 light,
                    vec3 sky,
                    vec3 key,
                    float edge,
                    CharacterFinish finish) {
  // Read the alloy from the original palette, before dirt and blood tint it.
  float bronze = smoothstep(0.08, 0.32, finish.palette.r - finish.palette.b);
  float inlay = smoothstep(0.57, 0.89, finish.palette.r) * bronze;

  // Raised parts of the plate take a higher polish. Tarnish collects in
  // the hammer marks stored in the mipmapped bronze height channel.
  float age = clamp(finish.wear.x + 0.5 * finish.wear.y, 0.0, 1.0);
  float hollow = 1.0 - smoothstep(0.54, 0.79, finish.height);
  float polish = 1.0 - hollow * mix(0.30, 0.92, age) * (1.0 - 0.55 * inlay);
  vec3 tint = metal_reflectance(base);
  vec3 patina = mix(vec3(0.82, 0.89, 0.95), vec3(0.48, 0.67, 0.73), bronze);
  tint *= mix(patina, vec3(1.0), polish);
  float grazing = edge * edge * edge;
  vec3 fresnel = mix(tint, vec3(1.0), 0.56 * grazing);
  vec3 reflected = reflect(-view_dir, normal);
  float blur = 0.20 * (1.0 - polish) + 1.8 * sqrt(finish.variance);
  vec3 direct = key * (1.0 - finish.shadow);
  vec3 mirrored = polished_scene(reflected, light, sky, direct, blur);
  // The reflected ray turns twice as fast as the surface normal.
  float sun = clamp(dot(reflected, light), 0.0, 1.0);
  float hotspot = character_glint(sun, mix(28.0, 78.0, polish), 4.0 * finish.variance);
  vec3 glint = direct * smoothstep(0.0, 0.16, dot(normal, light)) *
               (hotspot * mix(0.44, 1.75, polish) + 0.22 * pow(sun, 7.0));
  // Let bright metal inlay keep its value on the shaded half of the plate.
  vec3 diffuse = color * (mix(0.35, 0.46, polish) + 0.34 * inlay);
  return diffuse + fresnel * mirrored * (0.45 + 0.28 * polish) +
         mix(fresnel, vec3(1.0), 0.24) * glint;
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
                          CharacterFinish finish) {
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
  vec3 half_dir = soi_specular_half(light, view_dir);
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
      const vec2 brush = vec2(92.0, 8.0);
      float fluting = grain_visibility(texel, grain) * streak;
      float fibre = soi_noise2(board * brush + vec2(0.0, fluting)) - 0.5;
      float strokes = grain_visibility(texel, brush) * fibre;
      lit *= 1.0 + (painted ? 0.23 : 0.32) * fluting + 0.14 * strokes;
      lit += key * (1.0 - finish.shadow) * (painted ? 0.072 : 0.018) *
             pow(reflection, 18.0);
      lit += sky * (painted ? 0.075 : 0.02) * edge * edge;
    } else if (on_panel(uv.x, k_plume_u)) {
      // Denser roots and fine, light-catching fibres running out of the socket.
      float u = uv.x - k_plume_u;
      const vec2 fibres = vec2(37.0, 1.5);
      const vec2 locks = vec2(12.0, 1.0);
      vec2 plume = vec2(u, uv.y);
      float streak =
          (soi_noise2(plume * fibres) - 0.5) * grain_visibility(texel, fibres);
      float lock = (soi_noise2(plume * locks) - 0.5) * grain_visibility(texel, locks);
      float tip = smoothstep(0.0, 0.92, uv.y);
      lit *= 0.66 + 0.54 * tip + 0.45 * lock + 0.66 * streak;
      vec3 sheen = sky * (0.055 + 0.10 * edge) +
                   key * (1.0 - finish.shadow) * (0.11 * backlight + 0.08 * reflection);
      lit += sqrt(max(base, vec3(0.0))) * sheen * tip * (1.0 + 0.78 * streak);
    } else {
      if (finish.metal > 0.0) {
        vec3 plate = polished_plate(
            color, base, normal, view_dir, light, sky, key, edge, finish);
        lit = mix(lit, plate, finish.metal);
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
        // The soft nap catches backlight at the folds, especially on dry wool.
        vec3 dye = sqrt(max(base, vec3(0.0)));
        vec3 sheen =
            sky * 0.12 + key * (1.0 - finish.shadow) * (0.045 + 0.24 * backlight);
        lit += dye * sheen * edge * edge * (0.45 + 0.55 * up) *
               (1.0 - 0.68 * environment_wetness());
        float fold = 1.0 - smoothstep(0.12, 0.68, portrait_light_ratio(lit, base));
        lit += base * (0.046 + 0.115 * fold) * (1.0 - 0.8 * night);
      }
    }
  }
#endif

  bool horse = material == 6;
  bool animal = material == k_wildlife_material;
  bool elephant = material == k_elephant_material;
  bool monkey = is_monkey(material, palette_size);
  int eye_role = monkey ? k_monkey_role_eye : 8;
  if ((animal || horse) && (role == eye_role || (animal && role == eye_role + 1))) {
    // Reflect the sky in the dark eye without bleaching the whole pupil.
    vec3 gleam_dir = normalize(view_dir + vec3(0.0, 0.36, 0.0) + 0.20 * light);
    float glint = character_glint(dot(normal, gleam_dir), 74.0, finish.variance);
    if (role == eye_role) {
      lit = min(lit, vec3(0.026, 0.017, 0.013));
    }
    lit += glint * mix(vec3(1.14, 1.04, 0.83), vec3(0.39, 0.49, 0.74), night);
    lit += sky * 0.08 * up * edge;
  } else if ((animal && role <= 5) || (horse && role <= 6 && role != 4)) {
    bool wool = is_wool(material, role, palette_size);
    if (horse) {
      const vec2 scale = vec2(58.0, 9.0);
      lit *=
          1.0 + grain_visibility(texel, scale) * 0.18 * (soi_noise2(uv * scale) - 0.5);
    }
    lit *= mix(vec3(1.0), vec3(1.052, 0.99, 0.92), (1.0 - night) * float(wool));
    vec3 fuzz = key * (0.045 + 0.18 * backlight) + sky * 0.074;
    lit += fuzz * edge * edge * (0.35 + up * 0.65);
    if (horse && (role == 5 || role == 6)) {
      lit += 0.093 * key * pow(reflection, 12.0);
    }
  } else if (elephant && finish.metal > 0.0) {
    lit = polished_plate(color, base, normal, view_dir, light, sky, key, edge, finish);
  } else if (elephant && role == k_elephant_role_eye && uv.x < -6.5) {
    float spark = 1.0 - smoothstep(0.07, 0.21, length(uv - vec2(-8.25, 0.28)));
    lit = mix(lit, vec3(1.20, 1.09, 0.89) * (1.0 - night * 0.48), spark);
  } else if (elephant && role == k_elephant_role_tusk) {
    lit += 0.11 * key * pow(reflection, 31.0) + 0.05 * sky * edge * edge;
  } else if (elephant && role == k_elephant_role_skin) {
    lit += vec3(0.088, 0.046, 0.028) * key * edge * backlight;
  }
  return mix(color, lit, proximity);
}
#endif
