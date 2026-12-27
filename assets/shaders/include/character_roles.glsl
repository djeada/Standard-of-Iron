#ifndef CHARACTER_ROLES_GLSL
#define CHARACTER_ROLES_GLSL

const int k_humanoid_role_cloth = 1;
const int k_humanoid_role_skin = 2;
const int k_humanoid_role_leather = 3;
const int k_humanoid_role_leather_dark = 4;
const int k_humanoid_role_metal = 6;
const int k_humanoid_role_cloth_dark = 7;
const int k_humanoid_last_body_role = 8;

const int k_elephant_material = 8;
const int k_elephant_role_skin = 1;
const int k_elephant_role_tusk = 6;
const int k_elephant_role_eye = 7;

// The top two bits of the role byte: see static_attachment_spec.h.
const int k_role_finish_mask = 192;
const int k_role_blade_glow_flag = 128;
const int k_role_polished_metal_flag = 192;

#endif
