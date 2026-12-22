float portrait_light_ratio(vec3 lit, vec3 base) {
  const vec3 luma = vec3(0.2126, 0.7152, 0.0722);
  return dot(lit, luma) / max(dot(base, luma), 0.02);
}

// Eye space is centred on the pupil. One unit reaches the iris rim.
// All layers use the same coordinates so the colour and the reflected sky
// stay continuous across the pupil, iris and sclera geometry.
vec3 portrait_iris(vec2 point, float green, float footprint) {
  float radius = length(point);
  float lower = clamp(0.21 - point.y, 0.0, 1.0);
  vec3 pigment = mix(vec3(0.42, 0.121, 0.035), vec3(0.098, 0.24, 0.135), green);
  vec3 stroma = mix(vec3(0.051, 0.016, 0.012), pigment, lower);
  // Fade individual fibres before the eye becomes only a few pixels wide.
  float detail = 1.0 - smoothstep(0.05, 0.16, footprint);
  if (detail > 0.0 && radius > 0.45) {
    float spoke = sin(29.0 * atan(point.y, point.x));
    stroma += vec3(0.034, 0.017, 0.006) * max(0.0, spoke) * lower * detail;
  }
  float feather = max(0.04, 0.52 * footprint);
  float pupil = smoothstep(0.56 - feather, 0.56 + feather, radius);
  float ring = 1.0 - smoothstep(0.76, 1.0, radius);
  vec3 iris = mix(vec3(0.021, 0.007, 0.010), stroma, ring);
  iris = mix(vec3(0.007, 0.005, 0.009), iris, pupil);
  return iris + vec3(0.053, 0.069, 0.079) * smoothstep(0.10, 0.80, point.y);
}

float portrait_reflection(vec2 point, vec2 centre, float radius, float footprint) {
  float aa = max(0.018, 0.51 * footprint);
  return (1.0 - smoothstep(radius - aa, radius + aa, length(point - centre))) *
         (1.0 - smoothstep(1.0, 3.2, footprint / radius));
}

// Scale lid occlusion in iris radii. The small patch of reflected sky
// lives on the lower rim, opposite the main corneal reflection.
vec3 portrait_eye(vec2 eye, float green, float pixel, float to_lid) {
  float edge = clamp(0.55 * pixel, 0.025, 0.29);
  vec3 sclera =
      vec3(0.99, 0.932, 0.84) * (0.77 + 0.27 * smoothstep(-0.80, 0.98, to_lid));
  vec3 colour = mix(portrait_iris(eye, green, pixel),
                    sclera,
                    smoothstep(1.0 - edge, 1.0 + edge, length(eye)));
  float shade = 0.67 * exp(-3.45 * max(0.0, to_lid));
  return colour * mix(vec3(1.0), vec3(0.56, 0.46, 0.43), shade);
}

float portrait_sky_spot(vec2 eye, float pixel) {
  return 0.76 * portrait_reflection(eye, vec2(0.33, -0.28), 0.074, pixel);
}

// Preserve the underlying complexion through the lip pigment.
vec3 portrait_lip(vec3 base, float shine) {
  vec3 pigment = base * vec3(0.72, 0.37, 0.45) + vec3(0.049, 0.003, 0.006);
  return mix(pigment, vec3(0.90, 0.32, 0.239), 0.48 * shine);
}
