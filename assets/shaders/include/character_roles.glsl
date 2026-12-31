#ifndef CHARACTER_ROLES_GLSL
#define CHARACTER_ROLES_GLSL

const int k_humanoid_role_cloth = 1;
const int k_humanoid_role_skin = 2;
const int k_humanoid_role_leather = 3;
const int k_humanoid_role_leather_dark = 4;
const int k_humanoid_role_metal = 6;
const int k_humanoid_role_cloth_dark = 7;
const int k_humanoid_hair_role = 8;
const int k_humanoid_last_body_role = 8;

const int k_wildlife_material = 7;
// Each animal is known by how many colours it comes with; a wolf has more than these.
const int k_sheep_palette_size = 8;
const int k_sheep_last_wool_role = 2;
const int k_sheep_role_face = 5;
const int k_monkey_palette_size = 6;
const int k_monkey_role_coat = 2;
const int k_monkey_role_eye = 4;

bool is_sheep(int material, int palette_size) {
  return material == k_wildlife_material && palette_size == k_sheep_palette_size;
}

bool is_wool(int material, int role, int palette_size) {
  return is_sheep(material, palette_size) && role <= k_sheep_last_wool_role;
}

bool is_monkey(int material, int palette_size) {
  return material == k_wildlife_material && palette_size == k_monkey_palette_size;
}

// How much of a monkey's coat still has hair on it: none on the face and the palms.
float monkey_hair(float tone) {
  return 1.0 - smoothstep(0.58, 0.74, tone);
}

// Wool and fur are darker the deeper a spot lies in them: coat.y is 0 down there. On a
// monkey coat.x runs from the back's brown over the pale chest to its bare skin.
vec3 soi_coat_color(
    vec3 base, vec3 skin, int material, int role, int palette_size, vec2 coat) {
  if (is_wool(material, role, palette_size)) {
    return base * mix(vec3(0.86, 0.79, 0.68),
                      vec3(1.12, 1.09, 1.03),
                      smoothstep(0.05, 0.60, coat.y));
  }
  if (is_monkey(material, palette_size) && role == k_monkey_role_coat) {
    vec3 pale = base * 1.35 + vec3(0.10, 0.09, 0.08);
    vec3 fur = mix(base, pale, smoothstep(0.0, 0.5, coat.x));
    return mix(skin, fur, monkey_hair(coat.x)) *
           mix(vec3(0.42, 0.36, 0.32), vec3(1.0), smoothstep(0.0, 0.8, coat.y));
  }
  return base;
}

const int k_elephant_material = 8;
const int k_elephant_role_skin = 1;
const int k_elephant_role_tusk = 6;
const int k_elephant_role_eye = 7;

// Role in render/creature/iron_dragon/anatomy.h.
const int k_dragon_material = 9;
const int k_dragon_role_body = 1;
const int k_dragon_role_membrane = 2;
const int k_dragon_role_horn = 3;
const int k_dragon_role_tooth = 4;
const int k_dragon_role_eye = 5;

// The top two bits of the role byte: see static_attachment_spec.h.
const int k_role_finish_mask = 192;
const int k_role_blade_glow_flag = 128;
const int k_role_polished_metal_flag = 192;

#endif
