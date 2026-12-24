#ifndef SYMBOL_OUTLINE_GLSL
#define SYMBOL_OUTLINE_GLSL

uniform vec2 u_viewport_size;

// Where a corner of a symbol goes so that a pixel of the outline shows on every side. A
// narrower one would come and go as the symbol moves. The outer corners of the shadow
// and the outline carry the way out as their normal.
vec2 widen_outline(vec2 corner, float layer, vec3 way_out, mat4 to_clip) {
  const float k_outline_layer = 1.0;
  const float k_outline_width = 0.026;
  // The face stands this far in front of the outline and hides some of it.
  const float k_face_in_front = 0.054;
  const float k_visible_px = 1.1;
  if (layer > k_outline_layer + 0.5 || way_out.z > 0.5 || u_viewport_size.x < 1.0) {
    return corner;
  }
  vec2 to_px = 0.5 * u_viewport_size / to_clip[3].w;
  vec2 out_px = (to_clip[0].xy * way_out.x + to_clip[1].xy * way_out.y) * to_px;
  vec2 face_px = to_clip[2].xy * to_px * k_face_in_front;
  float unit_px = max(length(out_px), 1e-4);
  float wanted_px = k_visible_px + max(dot(face_px, out_px) / unit_px, 0.0);
  return corner + way_out.xy * max(wanted_px / unit_px - k_outline_width, 0.0);
}

#endif
