#version 330 core

// The painted Mediterranean. Land the march has not reached is bare plaster,
// washed in the colour of whoever holds it; behind the march it is painted.
in vec2 v_uv;
in vec2 v_patch;

uniform sampler2D u_painted;
uniform sampler2D u_fields;
uniform sampler2D u_provinces;
uniform sampler2D u_arrival;

uniform vec4 u_owner[17];
uniform int u_hovered;
uniform float u_stage;
uniform vec3 u_plaster;
// 1 while drawing the quiet ground under a name: the same colours, no detail.
uniform float u_calm;

out vec4 frag_color;

const vec3 k_plaster_shade = vec3(0.66, 0.56, 0.57);
// The wall is seen by evening light, like the pages written on it.
const vec3 k_evening = vec3(0.86, 0.835, 0.80);
const vec3 k_sun = vec3(1.0, 0.95, 0.82);
const vec3 k_open_sea = vec3(0.427, 0.675, 0.682);
const vec3 k_drawn_coast = vec3(0.54, 0.36, 0.33);

// Colour of the holder (times its strength), and how much of a border this is:
// none between two lands of one owner, a little along the coast.
void read_owner(vec2 uv, vec2 reach, out vec4 owner, out float border) {
  owner = vec4(0.0);
  border = 0.0;
  vec2 taps[4] =
      vec2[4](vec2(0.5, 0.2), vec2(-0.2, 0.5), vec2(-0.5, -0.2), vec2(0.2, -0.5));
  for (int i = 0; i < 4; ++i) {
    ivec2 pair = ivec2(texture(u_provinces, uv + taps[i] * reach).rg * 255.0 + 0.5);
    vec4 here = u_owner[clamp(pair.x, 0, 16)];
    vec4 there = u_owner[clamp(pair.y, 0, 16)];
    float line = pair.y == 0 ? 0.6 : step(0.05, distance(here, there));
    if (pair.x == u_hovered) {
      here = vec4(mix(here.rgb, vec3(1.0, 0.86, 0.55), 0.35), max(here.a, 0.5) + 0.35);
      line = 1.0;
    }
    owner += 0.25 * vec4(here.rgb * here.a, here.a);
    border += 0.25 * line;
  }
}

void main() {
  vec2 uv = vec2(v_uv.x, 1.0 - v_uv.y);
  vec2 pixel = max(fwidth(uv), 1e-6);
  vec3 painted = texture(u_painted, uv, u_calm * 4.0).rgb;
  vec3 field = texture(u_fields, uv, u_calm * 4.0).rgb;

  float coast = (field.g - 0.5) * 32.0;
  float per_pixel = pixel.x * 2048.0;
  float soft = max(per_pixel * 0.6, 0.35) + u_calm * 3.0;
  float land = smoothstep(-soft, soft, coast + 0.3);

  vec2 reach = max(pixel, 0.7 / vec2(textureSize(u_provinces, 0)));
  vec4 owner;
  float border;
  read_owner(uv, reach, owner, border);
  float edge =
      (1.0 - smoothstep(0.0, 1.0, field.b * 1.7)) * max(border, 0.6) * (1.0 - u_calm);

  // Bare plaster in the same light as the painting.
  vec3 wall = u_plaster * (1.0 - owner.a * (0.42 + 0.58 * edge));
  wall += owner.rgb * (0.42 + 0.58 * edge);
  float shade = clamp(1.0 - field.r * 2.0, 0.0, 1.0);
  float glow = clamp(field.r * 2.0 - 1.0, 0.0, 1.0);
  wall *= 1.0 - shade * (1.0 - k_plaster_shade);
  wall += glow * 0.30 * k_sun * (1.04 - wall);

  // The holder's colour stays on painted land as a band along the border.
  float band = (1.0 - smoothstep(0.0, 1.0, field.b * mix(4.2, 2.4, border))) * border *
               (1.0 - u_calm);
  float value = dot(painted, vec3(0.33));
  float amount = min(owner.a * 1.7, 0.85) * band * land;
  painted = mix(painted, owner.rgb / max(owner.a, 0.001) * (value * 1.45), amount);

  float arrival = texture(u_arrival, uv).r * 12.5 - 3.0;
  float dry = 1.0 - smoothstep(u_stage - 0.05, u_stage + 0.05, arrival);
  float bare = 1.0 - dry;
  // Bare land is as pale as the shallows: give it a drawn coast and deeper water.
  float shore = 1.0 - smoothstep(0.9, 2.0, abs(coast - 0.4) / max(per_pixel, 0.7));
  float near = smoothstep(-15.0, -3.0, coast) * (1.0 - land);
  vec3 water = texture(u_painted, uv).rgb;
  water = mix(water, k_open_sea, near * max(bare * 0.75, u_calm));
  painted = mix(water, painted, land);
  vec3 color = mix(painted, wall, land * bare);
  color = mix(color, k_drawn_coast, shore * bare * 0.62 * (1.0 - u_calm));
  color = mix(color, u_plaster, u_calm * land * 0.18);

  // The painting ends in a straight edge on the wall.
  vec2 rim = min(v_uv, 1.0 - v_uv) / pixel;
  float inside = clamp(min(rim.x, rim.y), 0.0, 1.0);
  vec2 fade = smoothstep(vec2(1.0), vec2(0.45, 0.25), abs(v_patch));
  frag_color = vec4(mix(u_plaster, color, inside) * k_evening,
                    mix(1.0, fade.x * fade.y, u_calm));
}
