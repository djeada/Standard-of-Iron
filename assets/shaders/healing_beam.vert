#version 330 core
#include "frame_data.glsl"

layout(location = 0) in vec3 a_position;

uniform mat4 u_mvp;
uniform float u_time;
uniform float u_progress;
uniform vec3 u_start_pos;
uniform vec3 u_end_pos;
uniform float u_beam_width;

out float v_beam_t;
out float v_across;
out vec2 v_ring;

void main() {
  // Spend all 24 rings on the visible part of the arc, even on the first frame.
  float t = a_position.z * u_progress;
  vec3 delta = u_end_pos - u_start_pos;
  float height = length(delta) * 0.5;
  vec3 center = mix(u_start_pos, u_end_pos, t);
  center.y += height * t * (1.0 - t);
  vec3 direction = delta + vec3(0.0, height * (1.0 - 2.0 * t), 0.0);
  vec3 tangent = height > 0.00001 ? normalize(direction) : vec3(0.0, 0.0, 1.0);
  vec3 axis = abs(tangent.y) > 0.99 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 1.0, 0.0);
  vec3 right = normalize(cross(tangent, axis));
  vec3 up = cross(right, tangent);

  // The winding fades at both anchors. Keep the cross section round so
  // opposite edges never fold through the centre of the beam.
  float envelope = max(0.0, sin(3.14159265 * t));
  float turn = t * 12.56637 - u_time * 2.4;
  vec3 spiral = cos(turn) * right + sin(turn) * up;
  center += spiral * (u_beam_width * 0.48 * envelope);
  vec3 radial = right * a_position.x + up * a_position.y;
  float taper = smoothstep(0.0, 0.10, min(t, 1.0 - t));
  vec3 pos = center + radial * u_beam_width * (0.19 + 0.19 * envelope) * taper;

  // Project the radial offset onto the screen-space width of the arc.
  vec2 along = (u_mvp * vec4(tangent, 0.0)).xy;
  vec2 side = vec2(-along.y, along.x);
  vec2 basis = vec2(dot(side, (u_mvp * vec4(right, 0.0)).xy),
                    dot(side, (u_mvp * vec4(up, 0.0)).xy));
  v_across = dot(a_position.xy, basis) * inversesqrt(max(dot(basis, basis), 1.0e-12));
  v_beam_t = t;
  v_ring = a_position.xy;
  gl_Position = soi_stable_depth(u_mvp * vec4(pos, 1.0));
}
