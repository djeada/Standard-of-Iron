#version 330 core

layout(location = 0) in vec2 a_pos;
layout(location = 1) in vec2 a_ahead;
layout(location = 2) in vec4 a_line; // side, mission, way along, height

uniform mat4 u_mvp;
uniform vec2 u_viewport;
uniform float u_height_scale;
uniform float u_reach_px;

out float v_across_px;
out float v_mission;
out float v_way;

vec4 place(vec2 uv) {
  return u_mvp * vec4(1.0 - uv.x, a_line.w * u_height_scale + 0.0005, uv.y, 1.0);
}

void main() {
  vec4 here = place(a_pos);
  vec4 ahead = place(a_pos + a_ahead);
  vec2 along = (ahead.xy / ahead.w - here.xy / here.w) * u_viewport;
  vec2 across = normalize(vec2(-along.y, along.x) + vec2(1e-9, 0.0));
  here.xy += across * a_line.x * u_reach_px * 2.0 / u_viewport * here.w;
  gl_Position = here;
  v_across_px = a_line.x * u_reach_px;
  v_mission = a_line.y;
  v_way = a_line.z;
}
