// The Iron Dragon: old bone, the sinew that still holds it together, wings in rags, and
// a fire inside the ribs. render/creature/iron_dragon makes it and says what is where.
// The first texture coordinate of the body runs from sinew at 0 to bare bone at 1, the
// second tells how open a spot is. Those of the wings run from finger to finger and
// from the wrist to the trailing edge.
#include "character_roles.glsl"
#include "environment_lighting.glsl"
#include "local_lighting.glsl"
#include "noise.glsl"
#include "surface_detail.glsl"

const vec3 k_dragon_sinew = vec3(0.105, 0.098, 0.066);
const vec3 k_dragon_skin = vec3(0.150, 0.165, 0.110);
const vec3 k_dragon_grime = vec3(0.34, 0.39, 0.25);
const vec3 k_dragon_ember = vec3(2.60, 0.56, 0.06);
// The fire, in the pose the dragon was modelled in, and where its neck starts and ends.
const vec3 k_dragon_furnace = vec3(0.0, -0.12, 0.12);
const vec2 k_dragon_gullet = vec2(0.45, 2.10);

// The skin of the wings has rotted through in places, more of it further out.
bool dragon_wing_is_torn(vec3 rest, vec2 uv) {
  float rot = 0.62 * soi_noise3(rest * 5.3) + 0.38 * soi_noise3(rest * 13.7);
  return rot > mix(1.02, 0.665, smoothstep(0.30, 0.95, uv.y));
}

vec3 dragon_light(vec3 normal, vec3 world, float open) {
  float up = normal.y * 0.5 + 0.5;
  vec3 sky = environment_sky_color();
  sky = mix(vec3(dot(sky, vec3(0.2126, 0.7152, 0.0722))),
            sky,
            mix(0.45, 1.0, environment_night_amount()));
  vec3 ambient = mix(environment_ground_bounce_color(), sky, up) *
                 max(environment_ambient_intensity(), 0.27);
  vec3 direct = environment_direct_light(normal, 0.06) * mix(0.35, 1.0, open);
  vec3 light = (ambient * mix(0.18, 1.0, open) + direct) * environment_exposure();
#if SOI_SURFACE_DETAIL
  light = apply_directional_shadow(light, world, normal);
#endif
  // Most of what shines on it is its own fire, and it is used to that.
  vec3 local = 0.30 * local_lighting(world, normal);
  return light + local / (1.0 + local * 0.55);
}

// How much of the fire shines out of a spot: the furnace in the chest, and what is on
// its way up the neck while it draws breath.
float dragon_fire(vec3 rest, float heat, float time) {
  vec3 from = (rest - k_dragon_furnace) / vec3(0.42, 0.50, 0.56);
  float furnace = exp(-1.6 * dot(from, from)) * (0.34 + 1.10 * heat);
  float along = (rest.z - k_dragon_gullet.x) / (k_dragon_gullet.y - k_dragon_gullet.x);
  float risen =
      smoothstep(0.0, 0.14, along) * (1.0 - smoothstep(heat, heat + 0.22, along));
  float neck = risen * smoothstep(0.05, 0.6, heat) * step(abs(rest.x), 0.30);
  float flicker = 0.74 + 0.52 * soi_noise3(rest * 7.0 - vec3(0.0, 0.0, time * 2.3));
  return max(furnace, neck * 0.95) * flicker;
}

vec3 shade_dragon(int role,
                  vec2 uv,
                  vec3 world,
                  vec3 rest,
                  vec3 normal,
                  vec3 pigment,
                  float heat,
                  float time) {
  vec3 view = normalize(u_camera_position - world);
  vec3 key = environment_primary_color() * environment_primary_intensity();
  vec3 sun = environment_primary_direction();
  if (role == k_dragon_role_eye) {
    float hot = pow(clamp(dot(normal, view), 0.0, 1.0), 5.0);
    return pigment * (0.9 + 0.7 * heat) + vec3(2.6, 1.7, 0.6) * hot;
  }

  vec3 base = pigment;
  float open = 1.0;
  float gloss = 0.0;
  float through = 0.0;
  float broad = soi_noise3(rest * 3.1);
#if SOI_SURFACE_DETAIL
  SoiPlace place = soi_place(world);
  SoiPlace modelled = soi_place(rest);
  float fine = soi_noise3(rest * 38.0);
#else
  const float fine = 0.5;
#endif

  if (role == k_dragon_role_membrane) {
    normal = dot(normal, view) < 0.0 ? -normal : normal;
    // Veins run out from the wrist and fork on their way.
    float bow = uv.x * 5.0 + 0.55 * (soi_noise3(rest * 4.0) - 0.5);
    float fork = uv.x * 11.0 + 0.9 * (soi_noise3(rest * 6.0 + 9.0) - 0.5);
    float vein = 1.0 - smoothstep(0.03, 0.11, abs(fract(bow) - 0.5));
    vein = max(vein,
               0.6 * smoothstep(0.35, 0.6, uv.y) *
                   (1.0 - smoothstep(0.03, 0.12, abs(fract(fork) - 0.5))));
    float thin = smoothstep(0.02, 0.30, min(uv.x, 1.0 - uv.x)) * (1.0 - 0.7 * vein);
    base *= mix(0.62, 1.30, broad) * (0.86 + 0.28 * fine) * (1.0 - 0.42 * vein);
    base = mix(base, base * vec3(1.35, 0.92, 0.66), smoothstep(0.55, 1.0, uv.y));
#if SOI_SURFACE_DETAIL
    SoiSurface skin =
        soi_clothe_surface(place, modelled, normal, k_surface_leather, 0.62, 0.9);
    normal = skin.normal;
    base *= skin.tone;
#endif
    through = 0.85 * thin;
    gloss = 0.05;
  } else if (role == k_dragon_role_horn) {
    float ring = soi_noise2(vec2(uv.x * 34.0, 0.5)) - 0.5;
    base *= mix(vec3(0.42, 0.40, 0.37), vec3(1.55, 1.45, 1.22), uv.x * uv.x) *
            (1.0 + 0.34 * ring) * (0.84 + 0.32 * fine);
    gloss = 0.22;
  } else if (role == k_dragon_role_tooth) {
    base *= mix(vec3(0.52, 0.42, 0.28), vec3(1.0), smoothstep(0.0, 0.45, uv.x)) *
            (0.9 + 0.2 * fine);
    gloss = 0.20;
  } else {
    open = uv.y;
    float bone =
        smoothstep(0.42, 0.66, uv.x + 0.26 * (broad - 0.5) + 0.12 * (fine - 0.5));
    float taut = smoothstep(0.06, 0.24, uv.x);
    vec3 old = pigment * (0.80 + 0.30 * broad) * (0.88 + 0.24 * fine);
    float grime =
        1.0 - smoothstep(0.22, 0.86, open) + 0.45 * smoothstep(0.52, 0.80, broad);
    old = mix(old, old * k_dragon_grime * 1.25, clamp(grime, 0.0, 1.0) * 0.78);
    vec3 flesh = mix(k_dragon_sinew, k_dragon_skin, taut) * (0.70 + 0.60 * broad);
#if SOI_SURFACE_DETAIL
    // Hairline cracks in the bone, fibres in the sinew, scales on what skin is left.
    float crack = abs(soi_noise3(rest * vec3(15.0, 21.0, 15.0)) - 0.5);
    old *= 1.0 -
           0.40 * (1.0 - smoothstep(0.0, 0.035, crack)) * smoothstep(0.35, 0.6, fine);
    SoiSurface worn =
        soi_clothe_surface(place, modelled, normal, k_surface_rock, 0.85, 0.34);
    SoiSurface hide =
        taut > 0.5
            ? soi_clothe_surface(place, modelled, normal, k_surface_scales, 0.52, 1.0)
            : soi_clothe_surface(place, modelled, normal, k_surface_hide, 0.50, 1.6);
    SoiSurface surface = soi_blend_surface(hide, worn, bone);
    normal = surface.normal;
    old *= mix(1.0, worn.tone, 0.45);
    flesh *= hide.tone * soi_surface_cavity(hide, 0.5);
#endif
    base = mix(flesh, old, bone);
    gloss = mix(0.10, 0.045, bone);
  }

  vec3 color = base * dragon_light(normal, world, open);
  float facing = clamp(dot(normal, view), 0.0, 1.0);
  float edge = 1.0 - facing;
  if (through > 0.0) {
    // The sun behind a wing shines through its skin.
    vec3 lit = base * vec3(1.55, 1.30, 0.62) * key * max(dot(-normal, sun), 0.0);
#if SOI_SURFACE_DETAIL
    lit = apply_directional_shadow(lit, world, -normal);
#endif
    color += lit * through * environment_exposure();
  }
#if SOI_CHARACTER_HIGHLIGHTS
  float shine = pow(max(dot(normal, normalize(view + sun)), 0.0), 26.0);
  color += key * shine * gloss * open;
  color += environment_sky_color() * edge * edge * edge * 0.10 * open *
           (1.0 + 2.2 * environment_night_amount());
#endif
  if (role == k_dragon_role_body) {
    float ember = dragon_fire(rest, heat, time);
    // It is seen best in the gaps and barely on the bone in front of them.
    float gap = (1.0 - smoothstep(0.30, 0.95, open)) *
                (1.0 - 0.72 * smoothstep(0.4, 0.8, uv.x));
    color += k_dragon_ember * ember * (gap + 0.10 * heat);
  }
  return color;
}
