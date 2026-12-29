#version 330 core

in vec2 v_uv;

uniform sampler2D u_source;
uniform vec2 u_texel;

out vec4 frag_color;

vec3 light_at(float x, float y) {
  return texture(u_source, v_uv + u_texel * vec2(x, y)).rgb;
}

// Halve the picture through five overlapping boxes. A single glint keeps its light
// while it moves, where one box would let it flicker from texel to texel.
void main() {
  vec3 middle = light_at(-1.0, -1.0) + light_at(1.0, -1.0) + light_at(-1.0, 1.0) +
                light_at(1.0, 1.0);
  vec3 corners = light_at(-2.0, -2.0) + light_at(2.0, -2.0) + light_at(-2.0, 2.0) +
                 light_at(2.0, 2.0);
  vec3 sides = light_at(0.0, -2.0) + light_at(-2.0, 0.0) + light_at(2.0, 0.0) +
               light_at(0.0, 2.0);
  vec3 light =
      middle * 0.125 + corners * 0.03125 + sides * 0.0625 + light_at(0.0, 0.0) * 0.125;
  frag_color = vec4(light, 1.0);
}
