#version 330 core

in float v_beam_t;
in float v_across;
in vec2 v_ring;

uniform float u_time;
uniform float u_progress;
uniform vec3 u_heal_color;
uniform float u_alpha;

out vec4 frag_color;

void main() {
  float t = v_beam_t;
  float edge = abs(v_across);
  float core = 1.0 - smoothstep(0.0, 0.52, edge);
  float veil = 1.0 - smoothstep(0.40, 1.0, edge);
  float lead = max(0.0, u_progress - t);
  float fade = smoothstep(0.0, 0.08, t) * smoothstep(0.0, 0.07, lead);

  // Two fine strands follow the curve, carrying a warm pulse to the patient.
  float turn = 18.84956 * t - u_time * 3.0;
  float braid = abs(dot(v_ring, vec2(cos(turn), sin(turn))));
  float thread = smoothstep(0.82, 0.98, braid);
  float wave = 0.5 + 0.5 * cos(15.70796 * t - u_time * 5.2);
  float pulse = wave * wave * wave;
  float arrival = smoothstep(0.84, 1.0, t) * smoothstep(0.86, 1.0, u_progress);

  vec3 green = mix(vec3(0.32, 0.98, 0.48), u_heal_color, 0.58);
  vec3 gold = vec3(1.0, 0.98, 0.72);
  vec3 color = mix(green, gold, 0.68 * core + 0.30 * thread);
  float light = veil * (0.14 + 0.27 * core + 0.24 * pulse) + 0.17 * thread;
  float alpha = u_alpha * (fade * light + arrival * (0.21 + 0.13 * pulse));
  frag_color = vec4(color, clamp(alpha, 0.0, 1.0));
}
