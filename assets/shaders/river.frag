#version 330 core
#include "environment_lighting.glsl"
#include "visibility_mask.glsl"
#include "water_surface.glsl"

out vec4 frag_color;
in vec2 tex_coord;
in vec3 world_pos;
in float calm;

uniform float time;
uniform float u_segment_visibility;
uniform int u_water_surface_kind;

uniform vec3 u_camera_pos;
uniform vec3 u_soil_color;
uniform float u_moisture_level;
uniform float u_snow_coverage;

uniform vec4 u_ford_a[2];
uniform vec4 u_ford_b[2];
uniform int u_ford_count;

// WaterWakes packs up to four hulls, each followed by four blade contacts.
uniform vec4 u_wakes[24];
uniform int u_wake_count;

uniform vec4 u_water_neighbor_segment[8];
uniform float u_water_neighbor_radius[8];
uniform int u_water_neighbor_count;

const float k_shallow_bed_reach = 0.17;
const float k_shallow_bed_amount = 0.74;
const float k_shallow_tint_reach = 0.26;
const float k_shallow_tint_amount = 0.62;
const vec3 k_shallow_tint = vec3(0.215, 0.560, 0.470);
const float k_exposed_edge_base = 0.004;
const float k_exposed_edge_noise = 0.033;
const float k_exposed_bar_reach = 0.090;
const float k_flow_streak_gain = 0.050;

float saturate(float value) {
  return clamp(value, 0.0, 1.0);
}

vec3 saturate(vec3 value) {
  return clamp(value, vec3(0.0), vec3(1.0));
}

vec3 ford_amount(vec2 point) {
  vec3 result = vec3(0.0, 1.0, 0.0);
  for (int index = 0; index < 2; ++index) {
    if (index >= u_ford_count) {
      break;
    }
    vec2 along = u_ford_a[index].zw;
    vec2 across = vec2(-along.y, along.x);
    vec2 local = point - u_ford_a[index].xy;
    float along_dist = abs(dot(local, along));
    float across_dist = abs(dot(local, across));
    float amount =
        (1.0 -
         smoothstep(u_ford_b[index].x - 2.5, u_ford_b[index].x + 0.5, along_dist)) *
        (1.0 -
         smoothstep(u_ford_b[index].y - 0.5, u_ford_b[index].y + 0.5, across_dist));
    if (amount > result.x) {
      result = vec3(amount, along);
    }
  }
  return result;
}

// A ribbon goes from zero at either bank to 0.5 on its axis. Keep the
// deeper profile where two surfaces meet, whichever one wins the depth test.
float neighbor_shore_distance(vec2 point) {
  float depth = 0.0;
  for (int index = 0; index < 8; ++index) {
    if (index >= u_water_neighbor_count) {
      break;
    }
    vec2 a = u_water_neighbor_segment[index].xy;
    vec2 b = u_water_neighbor_segment[index].zw;
    vec2 ab = b - a;
    float t = clamp(dot(point - a, ab) / max(dot(ab, ab), 1e-4), 0.0, 1.0);
    float distance_to_core = length(point - (a + ab * t));
    float radius = max(u_water_neighbor_radius[index], 1e-4);
    depth = max(depth, 0.5 * (1.0 - distance_to_core / radius));
  }
  return depth;
}

vec2 river_flow_direction() {
  vec2 dpdx = dFdx(world_pos.xz);
  vec2 dpdy = dFdy(world_pos.xz);
  float dtdx = dFdx(tex_coord.y);
  float dtdy = dFdy(tex_coord.y);
  float determinant = dpdx.x * dpdy.y - dpdx.y * dpdy.x;
  vec2 fallback = vec2(0.78, 0.62);
  if (abs(determinant) < 1e-10) {
    return fallback;
  }
  vec2 along =
      vec2(dpdy.y * dtdx - dpdx.y * dtdy, dpdx.x * dtdy - dpdy.x * dtdx) / determinant;
  float along_length = length(along);
  if (!(along_length > 1e-6) || along_length > 1e6) {
    return fallback;
  }
  return along / along_length;
}

// A soft ridge and its sloping face. When viewed from far enough away the
// highlight spreads out and loses strength instead of skipping between pixels.
vec2 wake_ridge(float distance_to_crest, float width, float pixel) {
  float span = width + pixel * 0.6;
  float t = distance_to_crest / span;
  float crest = max(0.0, 1.0 - t * t);
  return vec2(crest * crest, -t * crest * 2.5) * (width / span);
}

// Slopes in world XZ and the amount of air in the water. Use the same lighting,
// reflection mask and shoreline as the undisturbed surface.
vec3 boat_wash(vec2 point, float pixel) {
  vec3 wash = vec3(0.0);
  for (int i = 0; i < u_wake_count; ++i) {
    int base = i * 6;
    vec4 hull = u_wakes[base];
    vec4 shape = u_wakes[base + 1];
    vec2 delta = point - hull.xy;
    float reach = shape.x * 5.0;
    if (dot(delta, delta) > reach * reach) {
      continue;
    }

    vec2 ahead = hull.zw;
    vec2 across = vec2(ahead.y, -ahead.x);
    float along = dot(delta, ahead);
    float side = dot(delta, across);
    float outboard = abs(side);
    vec2 outward = across * sign(side);
    float aft = shape.x - along;
    float astern = aft - 2.0 * shape.x;
    float narrow = 1.0 - smoothstep(0.04, 0.22, pixel);
    vec2 grid = water_turn(0.47) * point;
    float swell = soi_noise2(grid * 2.3 + vec2(time * 0.52, -time * 0.41));
    float churn = soi_noise2(water_turn(1.05) * grid * 8.2 + swell + time * 0.77);
    float spray = soi_noise2(grid * 27.0 + vec2(churn, swell) * 2.1 - time * 1.2);
    spray = mix(spray, 0.5, smoothstep(0.012, 0.045, pixel));
    float bubbles = mix(0.5, 0.29 * swell + 0.42 * churn + 0.29 * spray, narrow);
    float foam = 0.08 + 0.52 * smoothstep(0.27, 0.77, bubbles);
    float chop = (swell + 0.5 * churn - 0.75) * 0.16 * narrow;

    // Water piles up against the bow and peels away from the planking.
    float beam = shape.y * sqrt(max(0.0, 1.0 - along * along / (shape.x * shape.x)));
    float contact = 1.0 - smoothstep(shape.x * 0.91, shape.x + 0.04, abs(along));
    vec2 hull_wave = wake_ridge(outboard - beam - 0.04 + chop, 0.17, pixel);
    hull_wave *= contact * (1.0 - 0.38 * smoothstep(0.20, shape.x, aft));

    // The divergent wave outruns the bubbles. A lower crest follows in its lee.
    float fan = smoothstep(0.0, 0.54, aft) *
                (1.0 - smoothstep(1.0, 5.3, astern));
    float edge = outboard - 0.42 * shape.y - 0.34 * aft + chop;
    vec2 bow = wake_ridge(edge, 0.14 + 0.023 * max(aft, 0.0), pixel);
    bow += 0.40 * wake_ridge(edge + 0.36, 0.11, pixel);
    bow *= fan * (0.63 + 0.56 * swell);

    // Two seams of foam curl in behind the stern. The broken water between
    // them pulses with the pull of the oars.
    float parted = smoothstep(-0.74, 0.05, astern) *
                   (1.0 - smoothstep(0.72, 4.7, astern));
    float pulse = sin(6.283185 * shape.w - astern * 2.4 + chop * 11.0);
    float seam = abs(outboard - shape.y * 0.48 - 0.12 * astern) + chop;
    float trail = parted * (1.0 - smoothstep(0.01, 0.39, seam));
    float boil = parted * (1.0 - smoothstep(0.0, 0.68, outboard));
    vec2 slope = outward * hull_wave.y + (outward + ahead * 0.34) * bow.y;
    slope += ahead * pulse * (trail * 0.52 + boil * 0.46);
    wash.xy += slope * (shape.z * 0.22 * narrow);
    float froth = hull_wave.x + 0.48 * bow.x + 0.63 * trail;
    froth += boil * (0.32 + 0.20 * pulse);
    wash.z += froth * foam * shape.z;

    // The four blade tips leave separate rings. They spread out from the last
    // point of contact after the oars rise, even when the boat turns.
    for (int j = 0; j < 4; ++j) {
      vec4 blade = u_wakes[base + 2 + j];
      vec2 offset = point - blade.xy;
      if (blade.z <= 0.0 || dot(offset, offset) > 1.96) {
        continue;
      }
      float radius = length(offset);
      float age = blade.w;
      float power = blade.z * (1.0 - smoothstep(0.0, 1.0, age));
      float ripple = radius - 0.16 - age * 0.82 + chop * 0.60;
      vec2 ring = wake_ridge(ripple, 0.105, pixel);
      ring += 0.38 * wake_ridge(ripple - 0.19, 0.075, pixel);
      float splash = (1.0 - smoothstep(0.02, 0.31, radius + chop)) * (1.0 - age);
      wash.xy += offset / max(radius, 0.01) * (ring.y * power * narrow * 0.31);
      wash.z += (0.85 * splash + 0.32 * ring.x) * power * foam;
    }
  }
  return wash;
}

void main() {
  float lake = float(u_water_surface_kind == 1);
  vec2 water_uv = water_turn(0.31) * world_pos.xz * 0.115;
  vec2 ribbon_flow = river_flow_direction();
  // A harbour basin or a pond has no current: only the wind stirs it, the same way in
  // every piece it is drawn in.
  float still = max(lake, calm);
  vec2 world_flow = still < 0.5 ? ribbon_flow : k_wind_direction;
  vec2 uv_flow = water_turn(0.31) * world_flow;
  float drift = time * mix(0.105, 0.055, still);

  float height;
  float laplacian;
  vec2 gradient;
  water_waves(water_uv, uv_flow, drift, height, gradient, laplacian);

  // Fade subpixel normal detail as the projected water footprint grows.
  float unresolved = water_unresolved(water_uv);
  float normal_strength =
      mix(0.42, 0.27, still) * mix(1.0, 0.23, calm) * mix(1.0, 0.42, unresolved);
  // Sampled slopes live in the water grid. Bring them back to the same
  // world axes as the reflected sky and the channel's flow direction.
  gradient = water_turn(-0.31) * gradient;
  // Small crosswind ripples ride on top of the current. A turn in the
  // weather leaves the long waves and the stream's direction intact.
#if SOI_QUALITY_TIER >= SOI_TIER_HIGH
  // Short, wind-stretched ripples break up a broad reflection. Their
  // grid follows the prevailing current even when the weather changes.
  vec2 heading = vec2(-k_wind_direction.y, k_wind_direction.x);
  vec2 capillary_uv =
      vec2(dot(world_pos.xz, heading) * 4.8, dot(world_pos.xz, k_wind_direction) * 1.9);
  float ripple_span = max(length(dFdx(capillary_uv)), length(dFdy(capillary_uv)));
  vec4 detail =
      water_profile(capillary_uv + vec2(-time * 1.6, time * 0.54) + height * 2.0);
  gradient += (heading * detail.y + k_wind_direction * detail.z * 0.40) *
              (0.25 * (1.0 - smoothstep(0.18, 0.62, ripple_span)));
  if (u_env_surface_wind.z > 0.0) {
    vec2 wind = surface_wind_direction();
    float carrier = dot(world_pos.xz, wind) * 13.0;
    float phase = carrier - time * 6.5 + height * 8.0;
    float ripple = cos(phase) * (1.0 - smoothstep(0.7, 3.0, fwidth(carrier)));
    gradient += wind * (0.32 * u_env_surface_wind.z * ripple);
  }
#endif
  float pixel = max(length(dFdx(world_pos.xz)), length(dFdy(world_pos.xz)));
  vec3 wake = boat_wash(world_pos.xz, pixel);
  vec2 slope = gradient * normal_strength + wake.xy;
  vec3 normal = normalize(vec3(-slope.x, 1.0, -slope.y));

  vec3 to_camera = u_camera_pos - world_pos;
  vec3 view_dir = to_camera * inversesqrt(max(dot(to_camera, to_camera), 1e-8));
  vec3 light_dir = environment_primary_direction();

  float snow = saturate(u_snow_coverage);
  float sediment =
      saturate(0.18 + u_moisture_level * 0.32 + environment_wetness() * 0.25) *
      (1.0 - snow * 0.75);
  vec3 suspended_silt =
      mix(vec3(0.165, 0.250, 0.185), max(u_soil_color, vec3(0.025)) * 0.58, 0.65);
  vec3 shallow_water = water_shallow_color(snow);
  shallow_water = mix(shallow_water, suspended_silt, sediment * 0.45);
  vec3 deep_water = water_deep_color(snow);

  float ribbon_shore_distance =
      u_water_surface_kind == 1 ? tex_coord.y : min(tex_coord.x, 1.0 - tex_coord.x);
  float shore_distance =
      max(ribbon_shore_distance, neighbor_shore_distance(world_pos.xz));
  float shore_aa = max(fwidth(shore_distance), 1e-4);
  // One moving contour drives the wet gravel, the shallows and the lip
  // of foam. Anchor the stones to the ground as water moves over them.
  vec3 ford = ford_amount(world_pos.xz);
  float ford_mix = ford.x;
  float shore_noise = water_noise(world_pos.xz * 0.21 + vec2(-13.0, 5.0));
  float gravel = water_noise(world_pos.xz * 1.45 + vec2(-6.0, 29.0));
  vec4 shingle = water_profile(world_pos.xz * 8.5 + vec2(3.0, 11.0));
  float grain_fade = 1.0 - smoothstep(0.20, 0.75, pixel * 8.5);
  float grain = 0.5 + shingle.x * grain_fade;
  float edge_field = mix(shore_noise, gravel, 0.56) + (grain - 0.5) * 0.16;
  float wash = sin(dot(world_pos.xz, k_wind_direction) * 0.72 - time * 1.65 +
                   shore_noise * 5.0 + height * 2.0);
  float surge = (0.5 + 0.5 * wash) * (1.0 - 0.8 * calm);
  float exposed_reach =
      k_exposed_edge_base + k_exposed_edge_noise * smoothstep(0.30, 0.75, edge_field);
  exposed_reach *= mix(1.0, 0.50, still) * (1.0 - ford_mix) * (1.0 - 0.64 * surge);
  // Bars of shingle reach out from the bank here and there, so that a river dug as a
  // straight ditch still has a wandering edge.
  float bar_field =
      water_noise(world_pos.xz * 0.085 + vec2(23.0, -41.0)) * 0.78 + shore_noise * 0.22;
  exposed_reach += k_exposed_bar_reach * smoothstep(0.42, 0.78, bar_field) *
                   (0.72 + 0.28 * gravel) * (1.0 - still) * (1.0 - ford_mix);
  float waterline = shore_distance - exposed_reach;
  float edge_aa = max(shore_aa, 0.008);
  float exposed = 1.0 - smoothstep(-edge_aa, edge_aa, waterline);
  float normalized_depth = smoothstep(0.015, 0.34 + shore_noise * 0.20, waterline);
  float depth_variation =
      (water_noise(world_pos.xz * 0.026 + vec2(17.0, -9.0)) - 0.5) * 0.12;
  float optical_depth = saturate(normalized_depth * 0.90 + depth_variation + 0.06);
  vec3 body_color = mix(shallow_water, deep_water, optical_depth);
  float silt = (1.0 - normalized_depth) *
               smoothstep(0.45, 0.78, water_noise(world_pos.xz * 0.075 + 31.0));
  body_color = mix(body_color, suspended_silt, silt * 0.28);
  float shallow_reach = k_shallow_tint_reach * (0.65 + 0.70 * shore_noise);
  float shallow_tint = 1.0 - smoothstep(0.0, shallow_reach, waterline);
  body_color = mix(body_color,
                   mix(k_shallow_tint, suspended_silt, sediment * 0.35),
                   shallow_tint * k_shallow_tint_amount * (1.0 - snow * 0.5));
  vec3 shallow_bed = mix(
      max(u_soil_color, vec3(0.025)) * vec3(0.66, 0.70, 0.62), suspended_silt, 0.30);
  float bed_reach = k_shallow_bed_reach * (0.49 + 0.85 * shore_noise);
  float bed_visibility = 1.0 - smoothstep(0.0, bed_reach, waterline);
  // Catch light on the sunward side of each small stone. Its relief
  // disappears under a pixel along with the variation in its colour.
  float facet = clamp(-dot(shingle.yz, light_dir.xz), -1.0, 1.0) * grain_fade;
  float bed_grain = (gravel - 0.5) * 0.48 + (grain - 0.5) * 0.45 + facet * 0.22;
  shallow_bed *= (1.0 + bed_grain) * vec3(1.05, 1.30, 1.55);
  body_color = mix(body_color, shallow_bed, bed_visibility * k_shallow_bed_amount);

  // The sun draws broken ribbons of light across the submerged shelf.
  // Fade them before their motion falls below the size of a pixel.
  float shelf = bed_visibility * (1.0 - bed_visibility) * 4.0;
  float focus = height + (gravel - 0.5) * 0.18;
  float caustic = 1.0 - smoothstep(0.0, 0.036, abs(focus + 0.03));
  float clarity = (1.0 - sediment) * (1.0 - smoothstep(0.035, 0.16, pixel));
  body_color += vec3(0.162, 0.185, 0.112) * caustic * shelf * clarity *
                environment_clear_daylight();

  vec2 flow_axis = ford.yz;
  vec2 flow_cross = vec2(-flow_axis.y, flow_axis.x);
  if (ford_mix > 0.0) {
    float pebbles = water_noise(world_pos.xz * 1.9 + vec2(3.1, -7.4));
    float bars = water_noise(world_pos.xz * 0.21 + vec2(-11.0, 4.0));
    vec3 ford_gravel =
        mix(shallow_bed, max(u_soil_color, vec3(0.03)) * vec3(0.92, 0.90, 0.80), 0.35) *
        (0.82 + 0.32 * pebbles);
    vec3 ford_water = mix(ford_gravel, shallow_water, 0.40 + 0.18 * bars);
    body_color = mix(body_color, ford_water, ford_mix * 0.62);
  }

  vec3 daylight = water_lighting(normal);
  vec3 color = water_surface_color(
      body_color, normal, view_dir, length(gradient), unresolved, calm);

  float river_energy = 1.0 - still;
  float shore_band = 1.0 - smoothstep(0.006, 0.060, waterline);
  float broken_edge = smoothstep(
      0.40, 0.78, water_noise(world_pos.xz * 0.72 + vec2(time * 0.12, -time * 0.08)));
  float shore_foam = shore_band * broken_edge * mix(0.048, 0.105, river_energy);
  float crest = smoothstep(0.64, 1.18, abs(laplacian) * 0.006 + length(gradient));
  crest *= smoothstep(
      0.55, 0.86, water_noise(world_pos.xz * 1.15 - vec2(time * 0.18, time * 0.08)));
  float riffle = 0.0;
  if (ford_mix > 0.0) {

    vec2 flow_uv = vec2(dot(world_pos.xz, flow_axis), dot(world_pos.xz, flow_cross));
    float bands = water_noise(vec2(flow_uv.x * 1.25 - time * 0.85, flow_uv.y * 0.32));
    float sparkle = water_noise(world_pos.xz * 2.4 + vec2(time * 0.35, -time * 0.21));
    riffle = ford_mix * smoothstep(0.56, 0.84, bands) * (0.55 + 0.45 * sparkle);
  }
  // Follow the ribbon directly. Projecting the absolute map position
  // onto a derivative-based direction magnifies tiny angular errors.
  vec2 stream_uv = vec2(tex_coord.y * 32.0, tex_coord.x * 8.0);
  vec2 span = fwidth(stream_uv);
  // Bend and split long streaks around the shoals. Estimate the extra
  // footprint without taking derivatives of the derivative-driven waves.
  stream_uv.y += (shore_noise - 0.5) * 1.5 + (gravel - 0.5) * 0.14 + height * 0.38;
  span.y += 0.35 * pixel;
  float broad = water_noise(vec2(stream_uv.x * 0.16 - time * 0.26, stream_uv.y * 1.35));
  float fine =
      water_noise(vec2(stream_uv.x * 0.42 - time * 0.48, stream_uv.y * 3.10 + 7.0));
  float streak_field =
      mix(broad,
          fine,
          0.35 * (1.0 - smoothstep(0.24, 0.75, length(span * vec2(0.42, 3.10)))));
  float channel = smoothstep(0.08, 0.30, shore_distance) * river_energy *
                  (1.0 - smoothstep(0.24, 0.75, length(span * vec2(0.16, 1.35))));
  float streak = smoothstep(0.58, 0.80, streak_field) * channel;
  float foam = saturate(shore_foam + crest * mix(0.010, 0.022, river_energy) +
                        riffle * 0.16 + streak * k_flow_streak_gain + wake.z);
  color = mix(color, k_water_foam * daylight, foam);
  color *= 1.0 - smoothstep(0.30, 0.55, 1.0 - streak_field) * channel * 0.06;

  // Let the wash break over raised gravel, leaving short, scalloped
  // traces of foam. Filter both the width and coverage of the thin line.
  float lip = 0.006 + 0.020 * (1.0 - surge) + (grain - 0.5) * 0.012;
  float width = 0.005 + broken_edge * 0.010;
  float lap_line = (1.0 - smoothstep(0.0, width + shore_aa, abs(waterline - lip))) *
                   width / (width + shore_aa);
  float lace =
      smoothstep(0.36, 0.68, gravel * 0.32 + grain * 0.48 + broken_edge * 0.20);
  float froth = lap_line * (0.014 + lace * (0.38 + 0.42 * surge)) * (1.0 - ford_mix) *
                (1.0 - 0.6 * calm) * mix(0.56, 1.0, river_energy);
  color = mix(color, k_water_foam * daylight, froth);

  vec3 sediment_soil = max(u_soil_color, vec3(0.025));
  sediment_soil =
      mix(sediment_soil, vec3(dot(sediment_soil, vec3(0.299, 0.587, 0.114))), 0.35);
  vec3 wet_sediment = sediment_soil * vec3(0.48, 0.55, 0.59);
  wet_sediment = mix(wet_sediment, shallow_bed * 0.55, 0.25);
  wet_sediment *= 1.0 + bed_grain;
  wet_sediment = mix(wet_sediment, vec3(0.42, 0.44, 0.46), snow * 0.6);
  vec3 sediment_lit = wet_sediment * soi_surface_lighting(vec3(0.0, 1.0, 0.0));
  float sediment_gloss =
      soi_wet_highlight(vec3(0.0, 1.0, 0.0), view_dir, light_dir, 0.30, 0.03);
  sediment_lit += water_sunlight() * environment_exposure() * sediment_gloss * 0.28;
  float tide = (1.0 - smoothstep(0.0, exposed_reach + edge_aa, shore_distance));
  // Grade wet silt into the submerged gravel instead of a solid ribbon.
  vec3 wet_shingle = mix(shallow_bed * daylight, sediment_lit, 0.18 + tide * 0.82);
  color = mix(color, wet_shingle, exposed);

  // A gap between what two companies see would lie on open water like a slick of oil.
  VisibilityMask scouted = visibility_mask_fetch(world_pos.xz);
  scouted.seen_now = max(scouted.seen_now, 0.72 * scouted.known);
  color = apply_visibility_world_shading(color, scouted);
  color *= u_segment_visibility;

  // Opaque water marks itself in alpha so the composite pass can mirror the
  // scene in it. A fading segment is blended and has to stay at one.
  float mirror = step(0.999, u_segment_visibility) * (1.0 - exposed) * (1.0 - foam) *
                 (1.0 - froth);
  frag_color = vec4(color, 1.0 + mirror);
}
