#version 330 core

in float v_along_blade;
in float v_line_side;
in float v_light;
flat in vec3 v_color;

out vec4 frag_color;

const vec3 k_steel = vec3(0.90, 0.95, 1.0);

void main() {
  float smear = pow(clamp(v_along_blade, 0.0, 1.0), 2.6);
  float line = 1.0 - abs(v_line_side);
  float coverage = v_light * smear * line * line;
  // Steel at the blade, the wearer's colour where it goes out.
  vec3 color = mix(v_color, k_steel, clamp(v_light, 0.0, 1.0));
  // This pass uses GL_ONE for the source, so RGB must fade with coverage.
  frag_color = vec4(color * coverage * 0.62, clamp(coverage * 0.30, 0.0, 0.6));
}
