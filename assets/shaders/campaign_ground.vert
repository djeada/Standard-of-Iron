#version 330 core

layout(location = 0) in vec2 a_pos;
layout(location = 1) in vec2 a_patch;
layout(location = 2) in float a_height;

uniform mat4 u_mvp;
uniform float u_height_scale;

out vec2 v_uv;
out vec2 v_patch;

void main() {
  v_uv = a_pos;
  v_patch = a_patch;
  gl_Position = u_mvp * vec4(1.0 - a_pos.x, a_height * u_height_scale, a_pos.y, 1.0);
}
