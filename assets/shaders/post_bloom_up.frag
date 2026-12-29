#version 330 core

in vec2 v_uv;

uniform sampler2D u_source;
uniform vec2 u_texel;
uniform float u_spread;

out vec4 frag_color;

vec3 light_at(float x, float y) {
  return texture(u_source, v_uv + u_texel * vec2(x, y)).rgb;
}

// Widen the smaller picture through a tent, and blend a share of it over the next.
void main() {
  vec3 light = light_at(0.0, 0.0) * 0.25;
  light += (light_at(-1.0, 0.0) + light_at(1.0, 0.0) + light_at(0.0, -1.0) +
            light_at(0.0, 1.0)) *
           0.125;
  light += (light_at(-1.0, -1.0) + light_at(1.0, -1.0) + light_at(-1.0, 1.0) +
            light_at(1.0, 1.0)) *
           0.0625;
  frag_color = vec4(light, u_spread);
}
