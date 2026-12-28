#version 330 core

uniform sampler2D u_scene;
uniform float u_threshold;
uniform float u_knee;

out vec4 frag_color;

const vec3 k_bright_luma = vec3(0.2126, 0.7152, 0.0722);

vec3 finite_or_black(vec3 c) {
  return (any(isnan(c)) || any(isinf(c))) ? vec3(0.0) : c;
}

vec3 bright_sample(ivec2 texel) {
  vec3 scene = finite_or_black(texelFetch(u_scene, texel, 0).rgb);
  float luma = dot(scene, k_bright_luma);
  float soft = clamp(luma - u_threshold + u_knee, 0.0, 2.0 * u_knee);
  soft = soft * soft / max(4.0 * u_knee, 1e-4);
  float contribution = max(soft, luma - u_threshold) / max(luma, 1e-4);
  return scene * clamp(contribution, 0.0, 1.0);
}

void main() {
  // Extract light before downsampling. Thresholding just the centre, or
  // a filtered average, loses small glints as they move across the block.
  // Partition the source exactly, even when its size is not a multiple
  // of PostProcessPipeline::k_bloom_divisor.
  ivec2 source_size = textureSize(u_scene, 0);
  ivec2 target_size = max(source_size / 3, ivec2(1));
  ivec2 pixel = ivec2(gl_FragCoord.xy);
  ivec2 first = pixel * source_size / target_size;
  ivec2 end = (pixel + 1) * source_size / target_size;
  vec3 light = vec3(0.0);
  for (int y = first.y; y < end.y; ++y) {
    for (int x = first.x; x < end.x; ++x) {
      light += bright_sample(ivec2(x, y));
    }
  }
  ivec2 count = end - first;
  frag_color = vec4(light / float(count.x * count.y), 1.0);
}
