#version 330 core

// Hannibal's road in one stroke: quiet where he has been, strong on the leg to
// the next battle, and only dotted where the war has yet to go.
in float v_across_px;
in float v_mission;
in float v_way;

uniform float u_next;
uniform float u_scale;
uniform float u_dots;
uniform vec3 u_ink;
uniform vec3 u_sketch;
uniform vec3 u_plaster;

out vec4 frag_color;

void main() {
  float across = abs(v_across_px) / u_scale;
  float blur = 0.7 / u_scale;

  if (v_mission > u_next) {
    float dot_at = (fract(v_way * u_dots) - 0.5) / u_dots;
    float per_px = max(fwidth(v_way), 1e-6);
    float away = length(vec2(dot_at / per_px / u_scale, across));
    float dot_alpha = 1.0 - smoothstep(1.6 - blur, 1.6 + blur, away);
    frag_color = vec4(u_sketch, dot_alpha * 0.95);
    return;
  }

  float current = step(u_next - 1.0, v_mission);
  float core = mix(1.0, 2.5, current);
  float ink = 1.0 - smoothstep(core - blur, core + blur, across);
  float line = 1.0 - smoothstep(core + 1.3 - blur, core + 1.3 + blur, across);
  frag_color =
      vec4(mix(u_plaster, u_ink, ink), max(ink * mix(0.8, 1.0, current), line * 0.75));
}
