#ifndef BARE_PLASTER_GLSL
#define BARE_PLASTER_GLSL

#include "character_roles.glsl"

// What a figure is made of under its paint. A blow brings it to light.
const vec3 k_bare_plaster = vec3(0.74, 0.67, 0.55);

// Only what a man wears loses its paint. His skin and his hair stay whole, so that he
// never looks hurt.
bool can_lose_paint(int material_id, int color_role) {
  return material_id != 0 ||
         (color_role != k_humanoid_role_skin && color_role != k_humanoid_hair_role);
}

#endif
