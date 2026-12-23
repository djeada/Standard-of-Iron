// How far the lens is inside this tree's crown, 0 to 1. A tree the camera passes
// stays whole; one it has backed into fades out whole, because no
// opening cut around the commander would show anything but leaves.
float soi_lens_in_crown(vec4 root_scale,
                        float middle,
                        float radius,
                        float half_height) {
  vec3 from_middle =
      u_lens_eye.xyz - root_scale.xyz - vec3(0.0, middle * root_scale.w, 0.0);
  float depth =
      length(from_middle / (vec3(radius, half_height, radius) * root_scale.w));
  return u_lens_focus.w * (1.0 - smoothstep(0.92, 1.18, depth));
}
