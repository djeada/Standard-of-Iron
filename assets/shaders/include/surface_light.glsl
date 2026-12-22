// Diffuse light returned from sunlit ground. It reaches the underside of
// an eave, the shadow side of a wall and the lower planes of a face.
vec3 soi_ground_reflection(vec3 normal, vec3 sun, vec3 radiance) {
  float facing = max(0.0, -dot(normal, sun));
  float horizon = 1.0 - abs(normal.y);
  float lower = 0.5 - 0.5 * normal.y;
  return radiance * vec3(1.0, 0.72, 0.48) *
         (0.044 * horizon + 0.038 * lower + 0.053 * facing * facing);
}

// Older leaves cool towards the interior of a crown. The growing tips
// carry more yellow. Use the existing growth and exposure values so the
// colours remain stable as the camera moves between the trees.
vec3 soi_leaf_pigment(vec3 base, float growth) {
  vec3 mature = base * vec3(0.92, 0.96, 1.10);
  vec3 young = base * vec3(1.13, 1.045, 0.93) + base.g * vec3(0.062, 0.012, 0.0);
  return mix(mature, young, clamp(growth, 0.0, 1.0));
}

// Transmitted sunlight loses more blue than green through thin leaves.
vec3 soi_leaf_transmission(float backlight) {
  return vec3(0.74, 0.61, 0.33) * max(0.0, backlight);
}

// Retain colour in the toe of the display curve. Move the shadows farther
// from black than the lit surfaces, without washing out silhouettes.
vec3 soi_daylight_finish(vec3 encoded, float daylight) {
  float luma = dot(encoded, vec3(0.255, 0.655, 0.090));
  float shade = 1.0 - smoothstep(0.0, 0.66, luma);
  vec3 toe = vec3(0.016, 0.021, 0.033) * shade;
  vec3 fill = (1.0 - encoded) * encoded * vec3(0.19, 0.147, 0.11);
  return encoded + (toe + fill) * daylight;
}
