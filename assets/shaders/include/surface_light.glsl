// When looking into a light the half vector loses its direction. Let its
// length, and hence the highlight, go to zero over the last fraction of a
// degree instead of normalizing a near-zero sum.
vec3 soi_specular_half(vec3 light, vec3 view) {
  vec3 bisector = light + view;
  return bisector * inversesqrt(dot(bisector, bisector) + 0.0001);
}

float soi_fresnel(float cosine, float f0) {
  return f0 + (1.0 - f0) * pow(1.0 - clamp(cosine, 0.0, 1.0), 5.0);
}

// Wet roads and bridge decks share the same GGX response. Include the
// incident cosine and cancel the matching Smith factors analytically so
// the result stays well behaved at grazing incidence.
float soi_wet_highlight(vec3 n, vec3 v, vec3 l, float roughness, float f0) {
  vec3 h = soi_specular_half(l, v);
  float nv = clamp(dot(n, v), 0.0, 1.0);
  float nl = clamp(dot(n, l), 0.0, 1.0);
  float nh = clamp(dot(n, h), 0.0, 1.0);
  // A puddle's unresolved ripples broaden its reflection. Roll off the
  // brightest peaks before a single sample can light up the bloom pass.
  float a = max(roughness * roughness, 0.09);
  float a2 = a * a;
  float denominator = nh * nh * (a2 - 1.0) + 1.0;
  float distribution = a2 / (3.14159265 * denominator * denominator);
  float k = (a + 1.0) * (a + 1.0) * 0.125;
  float visibility = 0.25 / (mix(k, 1.0, nv) * mix(k, 1.0, nl));
  float spec = distribution * visibility * soi_fresnel(dot(v, h), f0) * nl;
  return smoothstep(0.0, 0.04, nv) * spec / (1.0 + spec);
}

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
