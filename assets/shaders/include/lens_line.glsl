bool soi_dithered_away(float keep) {
  float grain =
      fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
  return keep < 0.999 && grain >= keep;
}

// The least that is left of anything seen through.
const float k_lens_ghost = 0.12;

// What stands between the lens and the man it follows opens up around him, and only
// there: a branch beside him stays whole. What touches the lens melts before it
// would be cut open. u_lens_focus.w is 0 when the camera follows nobody.
bool soi_lens_hides(vec3 world) {
  // The corners of the near plane reach 0.10 m from the eye.
  const float k_touching = 0.10;
  const float k_clear_of_lens = 0.15;
  const float k_opening_at_him = 0.52;

  vec3 from_eye = world - u_lens_eye.xyz;
  float keep = smoothstep(k_touching, k_clear_of_lens, length(from_eye));
  if (u_lens_focus.w > 0.5) {
    vec3 line = u_lens_focus.xyz - u_lens_eye.xyz;
    float along = clamp(dot(from_eye, line) / max(dot(line, line), 1e-4), 0.0, 1.0);
    vec3 aside = from_eye - line * along;
    aside.y *= 0.55;
    // A cone from the lens, so the opening is his size on screen wherever it is cut.
    float opening = max(k_opening_at_him * along, 1e-3);
    float beside = smoothstep(opening * 0.55, opening, length(aside));
    // The wall he leans on stays whole.
    float before_him = length(line) * (1.0 - along);
    float at_him = 1.0 - smoothstep(0.45, 0.80, before_him);
    keep = min(keep, max(max(beside, at_him), k_lens_ghost));
  }
  return soi_dithered_away(keep);
}
