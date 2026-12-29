#version 330 core
#include "noise.glsl"
#include "surface_textures.glsl"
#include "terrain_noise.glsl"

in vec2 v_uv;

layout(location = 0) out vec4 frag_surface;

uniform int u_layer;

// Every pattern repeats after one tile, so all noise is taken on a wrapped lattice.
float wrapped_noise(vec2 uv, vec2 cells) {
  return soi_terrain_gradient_noise_tiled_4c19af(uv * cells, cells);
}

float wrapped_fbm(vec2 uv, vec2 cells, int octaves) {
  return soi_terrain_gradient_fbm_tiled_9d22b1(uv * cells, cells, octaves);
}

vec2 cell_hash(vec2 cell, vec2 cells, float seed) {
  return fract(sin(vec2(dot(mod(cell, cells), vec2(127.1, 311.7)) + seed * 17.3,
                        dot(mod(cell, cells), vec2(269.5, 183.3)) + seed * 29.1)) *
               43758.5453);
}

// Distance to the nearest and to the second seed, and a number for the nearest cell.
vec3 wrapped_cells(vec2 uv, vec2 cells, float jitter, float seed) {
  vec2 p = uv * cells;
  vec2 base = floor(p);
  vec3 found = vec3(9.0, 9.0, 0.0);
  for (int y = -1; y <= 1; ++y) {
    for (int x = -1; x <= 1; ++x) {
      vec2 cell = base + vec2(x, y);
      vec2 random = cell_hash(cell, cells, seed);
      float away = length(cell + 0.5 + (random - 0.5) * jitter - p);
      if (away < found.x) {
        found = vec3(away, found.x, fract(random.x * 7.31 + random.y * 3.17));
      } else {
        found.y = min(found.y, away);
      }
    }
  }
  return found;
}

// Blades, leaves or hairs lying over one another: the height of the topmost one,
// its tone, and how far across it this point lies.
vec3 strokes(vec2 uv, vec2 cells, float heading, float spread, vec2 size, float seed) {
  vec2 p = uv * cells;
  vec2 base = floor(p);
  vec3 top = vec3(0.0, 0.5, 0.0);
  for (int y = -1; y <= 1; ++y) {
    for (int x = -1; x <= 1; ++x) {
      vec2 cell = base + vec2(x, y);
      vec2 random = cell_hash(cell, cells, seed);
      vec2 other = cell_hash(cell, cells, seed + 5.0);
      float angle = heading + (other.x - 0.5) * spread;
      vec2 along = vec2(cos(angle), sin(angle));
      vec2 d = p - (cell + random);
      float run = dot(d, along) / size.x;
      float side = dot(d, vec2(-along.y, along.x)) / size.y;
      float bow = side - 0.35 * (other.y - 0.5) * run * run * 4.0;
      float body = 1.0 - bow * bow / max(1.0 - run * run, 1e-3);
      if (abs(run) >= 1.0 || body <= 0.0) {
        continue;
      }
      float height = (0.35 + 0.65 * other.y) * (0.72 + 0.28 * run) * sqrt(body);
      if (height > top.x) {
        top = vec3(height, random.y, bow);
      }
    }
  }
  return top;
}

vec2 plaster(vec2 uv) {
  float hand = wrapped_fbm(uv, vec2(3.0), 4);
  float trowel = wrapped_noise(uv + hand * 0.03, vec2(5.0, 22.0)) * 0.6 +
                 wrapped_noise(uv.yx, vec2(4.0, 17.0)) * 0.4;
  float grain = wrapped_fbm(uv + hand * 0.01, vec2(53.0), 4) * 1.6;
  vec3 pit = wrapped_cells(uv, vec2(26.0), 0.9, 1.0);
  float hole = (1.0 - smoothstep(0.05, 0.13, pit.x)) * step(0.72, pit.z);
  vec3 crack = wrapped_cells(
      uv + 0.020 * vec2(wrapped_noise(uv, vec2(9.0)), wrapped_noise(uv.yx, vec2(9.0))),
      vec2(4.0),
      1.0,
      2.0);
  float split = (1.0 - smoothstep(0.006, 0.030, crack.y - crack.x)) *
                smoothstep(0.26, 0.55, wrapped_noise(uv + 0.31, vec2(3.0)));
  float height =
      0.70 + hand * 0.30 + trowel * 0.17 + grain * 0.035 - hole * 0.30 - split * 0.26;
  float tone =
      0.50 + hand * 0.15 + trowel * 0.080 + grain * 0.02 - hole * 0.08 - split * 0.10;
  return vec2(height, tone);
}

vec2 ashlar(vec2 uv) {
  const float k_courses = 4.0;
  float row = mod(floor(uv.y * k_courses), k_courses);
  float up = fract(uv.y * k_courses);
  float blocks = 2.0;
  float shift = 0.5 * mod(row, 2.0) + 0.16 * (soi_hash21_8b0317(vec2(row, 3.0)) - 0.5);
  float at = uv.x * blocks + shift;
  float block = mod(floor(at), blocks);
  float along = fract(at);
  vec2 random = cell_hash(vec2(block, row), vec2(blocks, k_courses), 3.0);

  // Distance to the joint in tile units; chips eat into the edge.
  float chip = wrapped_fbm(uv, vec2(18.0), 3);
  float edge = min(min(along, 1.0 - along) / blocks, min(up, 1.0 - up) / k_courses);
  edge += chip * 0.0060;
  float face = smoothstep(0.0015, 0.0085, edge);
  float draft = smoothstep(0.014, 0.026, edge);
  float point_marks = wrapped_noise(uv, vec2(54.0, 40.0)) * 0.6 +
                      wrapped_noise(uv + 0.37, vec2(26.0)) * 0.4;
  float broad = wrapped_fbm(uv + random.x, vec2(5.0), 3);
  float height = face * (0.66 + 0.10 * random.y + 0.10 * draft +
                         point_marks * 0.14 * draft + broad * 0.12);
  float tone = 0.50 + (random.x - 0.5) * 0.17 + broad * 0.10 + point_marks * 0.04 -
               (1.0 - face) * 0.20;
  return vec2(height, tone);
}

vec2 rubble(vec2 uv) {
  vec2 bent = uv + 0.018 * vec2(wrapped_noise(uv, vec2(7.0)),
                                wrapped_noise(uv.yx + 0.4, vec2(7.0)));
  vec3 stone = wrapped_cells(bent, vec2(5.0, 7.0), 0.82, 4.0);
  float gap = stone.y - stone.x;
  float dome = smoothstep(0.03, 0.22, gap);
  float skin = wrapped_fbm(uv + stone.z, vec2(14.0), 4);
  float crumb = wrapped_noise(uv, vec2(48.0));
  // The stones lie bedded in pale lime mortar that comes nearly up to their faces.
  float height = mix(0.52 + 0.08 * crumb, 0.66 + 0.16 * stone.z + skin * 0.12, dome);
  float tone =
      mix(0.60 + 0.06 * crumb, 0.47 + (stone.z - 0.5) * 0.24 + skin * 0.12, dome);
  return vec2(height, tone);
}

vec2 timber(vec2 uv) {
  float wander = wrapped_noise(uv, vec2(3.0, 5.0)) * 0.030;
  vec2 grain_uv = vec2(uv.x, uv.y + wander);
  float broad = wrapped_noise(grain_uv, vec2(2.0, 15.0));
  float fibre = wrapped_noise(grain_uv, vec2(4.0, 62.0));
  float hair = wrapped_noise(grain_uv, vec2(9.0, 190.0));
  float check = smoothstep(0.42, 0.62, wrapped_noise(grain_uv + 0.2, vec2(3.0, 40.0)));
  float height = 0.72 + broad * 0.12 + fibre * 0.15 + hair * 0.06 - check * 0.42;
  float tone = 0.52 + broad * 0.13 + fibre * 0.10 + hair * 0.04 - check * 0.18;
  return vec2(height, tone);
}

vec2 wool(vec2 uv) {
  const float k_threads = 40.0;
  vec2 bent = uv + 0.0040 * vec2(wrapped_noise(uv, vec2(6.0)),
                                 wrapped_noise(uv.yx + 0.7, vec2(6.0)));
  vec2 at = bent * k_threads;
  vec2 id = floor(at);
  vec2 in_thread = fract(at) - 0.5;
  bool over = mod(id.x + id.y, 2.0) < 1.0;
  float round_side = over ? in_thread.y : in_thread.x;
  float run = over ? in_thread.x : in_thread.y;
  float slub = cell_hash(over ? vec2(0.0, id.y) : vec2(id.x, 0.0),
                         vec2(k_threads),
                         over ? 6.0 : 7.0)
                   .x;
  float thread = sqrt(max(1.0 - 3.4 * round_side * round_side, 0.0)) *
                 (0.72 + 0.28 * cos(run * 3.14159));
  float full = wrapped_fbm(uv, vec2(3.0), 3);
  float height = 0.25 + thread * 0.55 + (slub - 0.5) * 0.16 + full * 0.10;
  float tone = 0.50 + (thread - 0.62) * 0.14 + (slub - 0.5) * 0.12 + full * 0.14;
  return vec2(height, tone);
}

vec2 leather(vec2 uv) {
  vec3 pebble = wrapped_cells(uv, vec2(38.0), 0.85, 8.0);
  float grain = smoothstep(0.02, 0.36, pebble.y - pebble.x);
  vec2 bent = uv + 0.02 * wrapped_noise(uv, vec2(4.0));
  float fold = 1.0 - abs(wrapped_noise(bent, vec2(4.0, 15.0)));
  float crease = smoothstep(0.80, 1.0, fold) *
                 smoothstep(0.05, 0.45, wrapped_noise(uv + 0.5, vec2(5.0, 4.0)));
  float worn = wrapped_fbm(uv, vec2(3.0), 4);
  float height = 0.62 + grain * 0.18 + worn * 0.14 - crease * 0.20;
  float tone = 0.50 + worn * 0.20 + (grain - 0.7) * 0.05 - crease * 0.08;
  return vec2(height, tone);
}

vec2 bronze(vec2 uv) {
  // Beaten over a form and polished: the hammer leaves shallow, soft hollows.
  float hollow =
      wrapped_noise(uv, vec2(9.0)) * 0.6 + wrapped_noise(uv + 0.3, vec2(17.0)) * 0.4;
  float scratch = smoothstep(0.55, 0.80, wrapped_noise(uv, vec2(6.0, 120.0))) *
                  smoothstep(0.0, 0.4, wrapped_noise(uv + 0.6, vec2(5.0)));
  float knock = smoothstep(0.50, 0.75, wrapped_noise(uv + 0.8, vec2(13.0)));
  float patina = wrapped_fbm(uv, vec2(4.0), 4);
  float height = 0.70 + hollow * 0.26 - scratch * 0.06 - knock * 0.12;
  float tone = 0.51 + patina * 0.26 - scratch * 0.08 - knock * 0.10;
  return vec2(height, tone);
}

vec2 mail(vec2 uv) {
  const vec2 k_rings = vec2(10.0, 14.0);
  float height = 0.05;
  float tone = 0.30;
  vec2 p = uv * k_rings;
  float row = floor(p.y);
  for (int y = -1; y <= 1; ++y) {
    float r = row + float(y);
    float x = p.x + 0.5 * mod(r, 2.0);
    for (int side = -1; side <= 1; ++side) {
      float c = floor(x) + float(side);
      vec2 d = vec2(x - (c + 0.5), (p.y - (r + 0.5)) * 0.80);
      float ring = 1.0 - pow(abs(length(d) - 0.47) / 0.155, 2.0);
      if (ring <= 0.0) {
        continue;
      }
      // Each ring dips under the row above it.
      float lap = 0.55 + 0.45 * clamp(0.5 - d.y, 0.0, 1.0);
      float h = sqrt(ring) * lap;
      if (h > height) {
        height = h;
        tone =
            0.46 + 0.10 * lap + 0.10 * (cell_hash(vec2(c, r), k_rings, 11.0).x - 0.5);
      }
    }
  }
  return vec2(height, tone);
}

// Blades fan out from a common root. Each tuft bends with its neighbours, but
// the two outside blades fall a little short of the one in the middle.
vec2 tufts(vec2 uv, vec2 cells, float lie, float seed) {
  vec2 p = uv * cells;
  vec2 base = floor(p);
  vec2 top = vec2(0.0);
  for (int y = -1; y <= 1; ++y) {
    for (int x = -1; x <= 1; ++x) {
      vec2 cell = base + vec2(x, y);
      vec2 scatter = cell_hash(cell, cells, seed);
      vec2 d = p - (cell + scatter);
      vec2 shape = cell_hash(cell, cells, seed + 5.0);
      float angle = lie + (shape.x - 0.5) * 2.8;
      vec2 axis = vec2(cos(angle), sin(angle));
      float run = dot(d, axis) / (1.1 + 0.5 * shape.y) + 0.5;
      if (run <= 0.0 || run >= 1.0) {
        continue;
      }
      float side = dot(d, vec2(-axis.y, axis.x));
      side -= (scatter.x - 0.5) * run * run * 0.48;
      for (int blade = -1; blade <= 1; ++blade) {
        float splay = float(blade);
        float t = run * (1.0 + abs(splay) * 0.32 + splay * (shape.x - 0.5) * 0.5);
        float width = (0.075 + 0.045 * scatter.y) * (1.0 - t * t);
        float across = abs(side - splay * (0.03 + run * (0.16 + 0.32 * shape.y)));
        if (across >= width) {
          continue;
        }
        float fold = 1.0 - across / width;
        float height = (0.46 + 0.54 * shape.y) * (0.45 + 0.55 * t) * sqrt(fold);
        if (height > top.x) {
          top = vec2(height, scatter.y * 0.09 + t * 0.08 + fold * 0.05);
        }
      }
    }
  }
  return top;
}

vec2 turf(vec2 uv) {
  float patch = wrapped_fbm(uv, vec2(3.0), 3);
  float lie = 1.4 + 2.4 * wrapped_noise(uv + 0.25, vec2(3.0));
  vec3 thatch = strokes(uv, vec2(29.0), 1.2, 6.2, vec2(0.90, 0.16), 12.0);
  vec2 low = tufts(uv + 0.13, vec2(26.0), lie - 0.6, 13.0);
  vec2 high = tufts(uv + 0.41, vec2(39.0), lie + 0.8, 14.0);
  vec2 blade = high.x > low.x ? high : low;
  float height = 0.10 + 0.20 * thatch.x + blade.x * 0.39 + patch * 0.11;
  float light = blade.y * smoothstep(0.0, 0.35, blade.x);
  float tone = 0.35 + 0.15 * thatch.x + light + patch * 0.16;
  return vec2(height, tone);
}

vec2 earth(vec2 uv) {
  float broad = wrapped_fbm(uv, vec2(4.0), 5);
  float crumb = wrapped_fbm(uv + 0.3, vec2(34.0), 3);
  // Soil gathers in a narrow hollow around each half-buried stone.
  vec2 bent = uv + 0.012 * vec2(crumb, wrapped_noise(uv.yx, vec2(21.0)));
  vec3 pebble = wrapped_cells(bent, vec2(17.0), 0.95, 15.0);
  float radius = 0.18 + 0.18 * fract(pebble.z * 7.0);
  float edge = min(radius - pebble.x, 0.5 * (pebble.y - pebble.x));
  float exposed = smoothstep(0.50, 0.75, pebble.z + broad * 0.40);
  float stone = exposed * smoothstep(0.0, 0.10, edge);
  float rim = exposed * (1.0 - smoothstep(0.0, 0.08, abs(edge)));
  vec3 grit = wrapped_cells(uv + 0.2, vec2(47.0), 0.95, 16.0);
  float speck = step(0.62, grit.z) * (1.0 - smoothstep(0.12, 0.38, grit.x));
  float clod = smoothstep(0.0, 0.30, grit.y - grit.x) * (grit.z - 0.5);
  float height = 0.45 + broad * 0.24 + crumb * 0.12 + clod * 0.07 +
                 stone * (0.08 + 0.38 * edge) - rim * 0.035 + speck * 0.05;
  float tone = 0.49 + broad * 0.16 + crumb * 0.10 + clod * 0.09 +
               stone * (0.07 + 0.4 * (pebble.z - 0.80)) - rim * 0.08 + speck * 0.05;
  return vec2(height, tone);
}

// Grassland as it looks from a hill: ragged stands of long blades, from a hand to a
// stride across, that lean with the wind of their own hollow, and short bitten turf
// between them.
vec2 meadow(vec2 uv) {
  float broad = wrapped_fbm(uv, vec2(4.0), 3);
  vec2 bent = uv + 0.035 * vec2(wrapped_fbm(uv, vec2(7.0), 4),
                                wrapped_fbm(uv.yx + 0.3, vec2(7.0), 4));
  vec3 tuft = wrapped_cells(bent, vec2(21.0), 1.0, 41.0);
  float stand = wrapped_fbm(bent + 0.6, vec2(8.0), 5) * 1.5 + 0.34 * (0.55 - tuft.x) +
                0.22 * (tuft.z - 0.5);
  float clump = smoothstep(-0.30, 0.42, stand);
  float lie = 0.9 + 2.2 * wrapped_noise(uv + 0.4, vec2(3.0));
  vec3 bitten = strokes(uv, vec2(74.0), lie + 0.5, 4.5, vec2(0.95, 0.20), 44.0);
  vec3 low = strokes(uv + 0.31, vec2(53.0), lie, 2.2, vec2(0.98, 0.16), 45.0);
  vec3 high = strokes(uv + 0.77, vec2(41.0), lie - 0.3, 1.7, vec2(0.98, 0.12), 46.0);
  float tall = max(low.x * 0.80, high.x) * smoothstep(0.10, 0.80, clump);
  float height = 0.10 + 0.13 * bitten.x + 0.24 * clump + 0.34 * tall + 0.08 * broad;
  float tone = 0.36 + 0.10 * bitten.x + 0.06 * clump + 0.21 * tall +
               0.09 * (tuft.z - 0.5) + 0.13 * broad;
  return vec2(height, tone);
}

// Stone as it breaks: tilted faces that cut into one another. Returns the height and
// how far the face in front stands clear of the next one.
vec2 broken_faces(vec2 uv, vec2 cells, float seed) {
  vec2 p = uv * cells;
  vec2 cell = floor(p);
  vec2 best = vec2(-9.0);
  for (int y = -2; y <= 2; ++y) {
    for (int x = -2; x <= 2; ++x) {
      vec2 c = cell + vec2(float(x), float(y));
      vec2 at = cell_hash(c, cells, seed);
      vec2 lean = cell_hash(c, cells, seed + 0.37) - 0.5;
      vec2 d = p - (c + at);
      float face = 0.55 * (at.x - 0.5) + dot(d, lean) * 1.10 - dot(d, d) * 0.30;
      best = face > best.x ? vec2(face, best.x) : vec2(best.x, max(best.y, face));
    }
  }
  return vec2(best.x, best.x - best.y);
}

vec2 rock(vec2 uv) {
  vec2 bent = uv + 0.03 * vec2(wrapped_fbm(uv, vec2(4.0), 3),
                               wrapped_fbm(uv.yx + 0.6, vec2(4.0), 3));
  vec2 broad = broken_faces(bent, vec2(3.0, 4.0), 17.0);
  vec2 small = broken_faces(bent + 0.27, vec2(8.0, 11.0), 18.0);
  float skin = wrapped_fbm(uv, vec2(18.0), 4);
  float grit = wrapped_noise(uv, vec2(90.0));
  // Fractures follow the meeting of two faces. A few finer ones hold pale mineral.
  float wear = wrapped_noise(uv + 0.17, vec2(4.0)) + 0.35 * skin;
  float weak = smoothstep(-0.12, 0.40, wear);
  float cut = min(broad.y * 1.5, small.y) + 0.065 * skin + 0.012 * grit;
  float split = (1.0 - smoothstep(0.004, 0.040, cut)) * weak;
  float lip = (1.0 - smoothstep(0.030, 0.085, cut)) * weak - split;
  float vein = (1.0 - smoothstep(0.005, 0.038, small.y + 0.045 * skin)) *
               (1.0 - smoothstep(-0.45, -0.10, wear));
  float height = 0.48 + broad.x * 0.95 + small.x * 0.34 + skin * 0.08 + grit * 0.015 +
                 lip * 0.022 - split * 0.080;
  float tone = 0.50 + broad.x * 0.34 + small.x * 0.22 + skin * 0.14 + grit * 0.04 +
               lip * 0.035 - split * 0.13 + vein * 0.10;
  return vec2(height, tone);
}

vec2 clay(vec2 uv) {
  float fire = wrapped_fbm(uv, vec2(3.0), 4);
  float drag = wrapped_noise(uv, vec2(44.0, 4.0));
  vec3 spall = wrapped_cells(uv, vec2(12.0), 0.95, 19.0);
  float ragged = spall.x + 0.30 * wrapped_noise(uv, vec2(23.0));
  float chip = step(0.86, spall.z) * (1.0 - smoothstep(0.12, 0.24, ragged));
  float grit = wrapped_noise(uv, vec2(80.0));
  float height = 0.68 + fire * 0.12 + drag * 0.09 + grit * 0.06 - chip * 0.22;
  float tone = 0.50 + fire * 0.18 + drag * 0.05 + grit * 0.05 + chip * 0.10;
  return vec2(height, tone);
}

vec2 bark(vec2 uv) {
  vec2 bent = uv + vec2(0.045 * wrapped_noise(uv, vec2(5.0, 3.0)), 0.0);
  float ridge = 1.0 - abs(wrapped_noise(bent, vec2(11.0, 2.0)));
  float plate = smoothstep(0.55, 0.92, ridge);
  float gap = smoothstep(0.42, 0.62, abs(wrapped_noise(bent + 0.3, vec2(7.0, 9.0))));
  float fibre = wrapped_noise(bent, vec2(60.0, 6.0));
  float height = 0.18 + plate * 0.58 + fibre * 0.12 - gap * plate * 0.30;
  float tone = 0.38 + plate * 0.18 + fibre * 0.08 +
               wrapped_fbm(uv, vec2(3.0), 3) * 0.12 - gap * plate * 0.08;
  return vec2(height, tone);
}

vec2 leaves(vec2 uv) {
  vec3 low = strokes(uv, vec2(9.0), 0.0, 6.2, vec2(0.80, 0.34), 20.0);
  vec3 high = strokes(uv + 0.23, vec2(11.0), 2.1, 6.2, vec2(0.80, 0.32), 21.0);
  vec3 leaf =
      high.x * 1.1 > low.x * 0.8 ? vec3(high.x, high.yz) : vec3(low.x * 0.75, low.yz);
  float rib = 1.0 - smoothstep(0.02, 0.16, abs(leaf.z));
  float height = leaf.x * (1.0 - 0.16 * rib);
  float tone = 0.34 + leaf.x * 0.26 + (leaf.y - 0.5) * 0.16 + rib * leaf.x * 0.05;
  return vec2(height, tone);
}

vec2 hide(vec2 uv) {
  float lie = wrapped_noise(uv, vec2(3.0)) * 0.9;
  vec3 under = strokes(uv, vec2(24.0, 18.0), -1.57 + lie, 0.7, vec2(0.98, 0.16), 22.0);
  vec3 over =
      strokes(uv + 0.17, vec2(30.0, 22.0), -1.57 + lie, 0.7, vec2(0.98, 0.15), 23.0);
  float height = max(under.x * 0.7, over.x);
  float hair = over.x > under.x * 0.7 ? over.y : under.y;
  float coat = wrapped_fbm(uv, vec2(2.0, 3.0), 3);
  return vec2(0.25 + height * 0.7,
              0.44 + height * 0.09 + (hair - 0.5) * 0.12 + coat * 0.10);
}

vec2 sand(vec2 uv) {
  float drift = wrapped_fbm(uv, vec2(3.0), 3);
  // Ridges peter out in sheltered hollows and drop sharply on the lee side.
  float wind = wrapped_noise(uv, vec2(3.0, 6.0));
  float phase = fract(uv.y * 9.0 + drift * 1.5 + wind * 0.42);
  float wave = smoothstep(0.0, 0.72, phase) - smoothstep(0.72, 1.0, phase);
  float ripple = wave * smoothstep(-0.32, 0.32, wind + drift);
  float grain = wrapped_noise(uv, vec2(120.0));
  float height = 0.40 + ripple * 0.22 + drift * 0.22 + grain * 0.035;
  float tone = 0.48 + (ripple - 0.25) * 0.08 + drift * 0.13 + grain * 0.05;
  return vec2(height, tone);
}

// Soft lumps that lean on one another, without an edge anywhere.
float tufts(vec2 uv, vec2 cells, float seed) {
  vec2 p = uv * cells;
  vec2 base = floor(p);
  float sum = 0.0;
  for (int y = -2; y <= 2; ++y) {
    for (int x = -2; x <= 2; ++x) {
      vec2 cell = base + vec2(x, y);
      vec2 dice = cell_hash(cell, cells, seed);
      vec2 away = p - (cell + 0.5 + (dice - 0.5) * 0.9);
      sum += exp(-6.5 * length(away));
    }
  }
  return clamp(1.0 + log(sum) * 0.24, 0.0, 1.0);
}

// Wool on the animal: tufts of small locks, crimped all over.
vec2 fleece(vec2 uv) {
  vec2 sway = vec2(wrapped_noise(uv, vec2(9.0)), wrapped_noise(uv.yx + 0.3, vec2(9.0)));
  vec2 bent = uv + 0.018 * sway;
  float large = tufts(bent, vec2(9.0), 41.0);
  float small = tufts(bent + 0.010 * sway.yx, vec2(24.0), 43.0);
  float crimp =
      0.5 + 0.5 * sin((bent.x + bent.y * 0.4) * 6.2831853 * 45.0 + 9.0 * large);
  float strand = wrapped_noise(bent, vec2(90.0));
  float height = 0.06 + 0.52 * large + 0.30 * small + 0.035 * crimp + 0.05 * strand;
  float tone = 0.50 + 0.17 * (large - 0.58) + 0.13 * (small - 0.58) + 0.025 * strand;
  return vec2(height, tone);
}

// Overlapping plates, row upon row. Each is keeled down the middle and comes to a point
// that lies over the roots of the two below.
vec2 scales(vec2 uv) {
  const vec2 k_plates = vec2(8.0, 14.0);
  vec2 p = uv * k_plates;
  vec2 top = vec2(0.10, 0.40);
  // The row that starts here lies below the one that started one further up.
  for (int back = 0; back <= 1; ++back) {
    float row = floor(p.y) - float(back);
    float shift = 0.5 * mod(row, 2.0);
    float column = floor(p.x - shift);
    vec2 dice = cell_hash(vec2(column, row), k_plates, 47.0);
    float side = abs(fract(p.x - shift) - 0.5);
    float along = p.y - row;
    float left = 1.86 - 0.12 * dice.x - 3.0 * side * side - 0.30 * side - along;
    if (left <= 0.0) {
      continue;
    }
    float keel = 1.0 - smoothstep(0.0, 0.14, side);
    float lip = smoothstep(0.0, 0.16, left);
    float scratch = wrapped_noise(uv + dice, vec2(26.0, 88.0));
    top = vec2(lip * (0.34 + 0.24 * along + 0.10 * keel) + scratch * 0.03,
               0.42 + 0.06 * along + 0.05 * keel + 0.13 * (dice.y - 0.5) -
                   0.12 * (1.0 - lip) + scratch * 0.04);
  }
  return top;
}

vec2 painted(vec2 uv) {
  switch (u_layer) {
  case k_surface_plaster:
    return plaster(uv);
  case k_surface_ashlar:
    return ashlar(uv);
  case k_surface_rubble:
    return rubble(uv);
  case k_surface_timber:
    return timber(uv);
  case k_surface_wool:
    return wool(uv);
  case k_surface_leather:
    return leather(uv);
  case k_surface_bronze:
    return bronze(uv);
  case k_surface_mail:
    return mail(uv);
  case k_surface_turf:
    return turf(uv);
  case k_surface_earth:
    return earth(uv);
  case k_surface_rock:
    return rock(uv);
  case k_surface_clay:
    return clay(uv);
  case k_surface_bark:
    return bark(uv);
  case k_surface_leaves:
    return leaves(uv);
  case k_surface_hide:
    return hide(uv);
  case k_surface_fleece:
    return fleece(uv);
  case k_surface_scales:
    return scales(uv);
  case k_surface_meadow:
    return meadow(uv);
  default:
    return sand(uv);
  }
}

// Depth of the relief as a share of the tile, in the order of the layers.
const float k_relief[19] = float[19](0.030,
                                     0.034,
                                     0.070,
                                     0.014,
                                     0.011,
                                     0.014,
                                     0.042,
                                     0.036,
                                     0.009,
                                     0.040,
                                     0.080,
                                     0.022,
                                     0.050,
                                     0.050,
                                     0.022,
                                     0.040,
                                     0.030,
                                     0.034,
                                     0.026);

// What the tone of a layer comes to over the whole tile. It is brought back to one
// half, so that laying a surface on something never makes it darker or lighter.
const float k_mean_tone[19] = float[19](0.500,
                                        0.531,
                                        0.513,
                                        0.520,
                                        0.520,
                                        0.490,
                                        0.510,
                                        0.450,
                                        0.430,
                                        0.494,
                                        0.592,
                                        0.500,
                                        0.510,
                                        0.440,
                                        0.460,
                                        0.480,
                                        0.480,
                                        0.480,
                                        0.480);

void main() {
  const float k_step = 1.0 / 768.0;
  vec2 here = painted(v_uv);
  vec2 slope = vec2(painted(v_uv + vec2(k_step, 0.0)).x - here.x,
                    painted(v_uv + vec2(0.0, k_step)).x - here.x) *
               (k_relief[u_layer] / k_step);
  frag_surface = vec4(clamp(here.y * 0.5 / k_mean_tone[u_layer], 0.0, 1.0),
                      clamp(slope * 0.5 + 0.5, 0.0, 1.0),
                      clamp(here.x, 0.0, 1.0));
  // Eight bits draw contour lines across a gentle slope; a little noise hides them.
  vec4 noise = vec4(cell_hash(gl_FragCoord.xy, vec2(4096.0), 31.0),
                    cell_hash(gl_FragCoord.xy, vec2(4096.0), 37.0));
  frag_surface += (noise - 0.5) / 255.0;
}
