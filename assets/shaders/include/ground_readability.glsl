

float ground_tactical_distance(float view_distance) {
  return smoothstep(32.0, 85.0, view_distance);
}

const float k_ground_chroma_knee = 0.44;
const float k_ground_chroma_ratio = 0.32;

vec3 ground_vegetation_chroma(vec3 color) {
  float peak = max(max(color.r, color.g), color.b);
  float floor_channel = min(min(color.r, color.g), color.b);
  float saturation = (peak - floor_channel) / max(peak, 1e-4);
  if (saturation <= k_ground_chroma_knee) {
    return color;
  }
  float target = k_ground_chroma_knee +
                 (saturation - k_ground_chroma_knee) * k_ground_chroma_ratio;
  float leafy = smoothstep(0.0, 0.06, color.g - max(color.r, color.b));
  // Compress only bright greens and hold luminance steady. Mixing toward
  // the peak channel made foliage lighter as the green grew more intense.
  vec3 gray = vec3(dot(color, vec3(0.2126, 0.7152, 0.0722)));
  // Sun-dried grass is the colour of straw, not of mustard.
  float straw = smoothstep(0.0, 0.10, color.g - color.b) * (1.0 - leafy);
  vec3 calmed = mix(gray, color, target / saturation);
  // Southern pasture leans to olive.
  calmed *=
      mix(vec3(1.0),
          vec3(1.14, 0.97, 0.88),
          leafy * smoothstep(
                      k_ground_chroma_knee, k_ground_chroma_knee + 0.20, saturation));
  return mix(color, calmed, max(leafy, straw * 0.90));
}
