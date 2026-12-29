// Farm plots: a map marks its tilled land as fields, and every field is shared out into
// whole strips and plots the way a plough team works it, so none is ever cut short by
// the field's edge. The ground paints the plots and the grass layer grows what stands
// in them; both read the same layout from here.

// As many as FarmFields in render/frame/farm_fields.h holds.
const int k_farm_most_fields = 16;
uniform int u_farm_field_count;
// Two to a field: its middle and half its size, then the direction its length lies in.
uniform vec4 u_farm_fields[k_farm_most_fields * 2];

const float k_farm_strip_width = 30.0;
const float k_farm_plot_length = 46.0;
// Hand-ploughed edges are never quite straight.
const float k_farm_warp_reach = 1.6;
const float k_farm_warp_frequency = 0.05;
const float k_farm_baulk = 0.85;
const float k_farm_track_half_width = 1.15;

const float k_farm_pasture = 0.0;
const float k_farm_wheat = 1.0;
const float k_farm_green_corn = 2.0;
const float k_farm_ploughed = 3.0;
const float k_farm_vines = 4.0;
const float k_farm_garden = 5.0;

struct FarmPlot {
  float kind;
  // Metres to the nearest plot boundary.
  float edge;
  // Metres to the nearest cart track; tracks run between every other strip.
  float track;
  // Metres across the rows, and the world direction the rows run in.
  float row;
  vec2 along;
  // Per-plot numbers in 0..1.
  float tone;
  float grain;
};

float soi_farm_hash(vec2 p) {
  return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

float soi_farm_noise(vec2 p) {
  vec2 cell = floor(p);
  vec2 f = fract(p);
  f = f * f * (3.0 - 2.0 * f);
  float a = soi_farm_hash(cell);
  float b = soi_farm_hash(cell + vec2(1.0, 0.0));
  float c = soi_farm_hash(cell + vec2(0.0, 1.0));
  float d = soi_farm_hash(cell + vec2(1.0, 1.0));
  return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

// Where one plot of a strip ends and the next begins, in plots. The ends of the strip
// itself stay where they are.
float soi_farm_joint(float cell, float plots, vec2 strip) {
  float inner = step(0.5, cell) * step(cell, plots - 0.5);
  return (soi_farm_hash(strip + vec2(cell * 1.37, 5.0)) - 0.5) * 0.56 * inner;
}

FarmPlot soi_farm_plot(vec2 world) {
  vec2 warp = vec2(soi_farm_noise(world * k_farm_warp_frequency),
                   soi_farm_noise(world * k_farm_warp_frequency + vec2(37.0, 11.0))) -
              0.5;
  vec2 p = world + warp * k_farm_warp_reach;

  // The field this point lies in, or the nearest one: metres along and across it from
  // its corner, its size, and how far inside its edge the point is.
  vec2 at = vec2(0.0);
  vec2 size = vec2(k_farm_plot_length, k_farm_strip_width);
  vec2 middle = vec2(0.0);
  vec2 lengthwise = vec2(1.0, 0.0);
  float inside = -1.0e6;
  for (int i = 0; i < u_farm_field_count; ++i) {
    vec4 field = u_farm_fields[2 * i];
    vec2 turn = u_farm_fields[2 * i + 1].xy;
    vec2 from_middle = p - field.xy;
    vec2 q = vec2(dot(from_middle, turn), dot(from_middle, vec2(-turn.y, turn.x)));
    vec2 rim = field.zw - abs(q);
    float depth = min(rim.x, rim.y);
    if (depth > inside) {
      inside = depth;
      at = q + field.zw;
      size = field.zw * 2.0;
      middle = field.xy;
      lengthwise = turn;
    }
  }

  float bands = max(1.0, floor(size.y / k_farm_strip_width + 0.5));
  float strip_width = size.y / bands;
  float band = clamp(floor(at.y / strip_width), 0.0, bands - 1.0);
  float across = at.y - band * strip_width;
  vec2 strip = middle * 0.113 + vec2(0.0, band * 3.7);

  float plots = max(1.0,
                    floor(size.x / (k_farm_plot_length *
                                    mix(0.78, 1.30, soi_farm_hash(strip + 3.7))) +
                          0.5));
  float plot_length = size.x / plots;
  float run = at.x / plot_length;
  float cell = clamp(floor(run), 0.0, plots - 1.0);
  if (cell > 0.5 && run < cell + soi_farm_joint(cell, plots, strip)) {
    cell -= 1.0;
  } else if (cell < plots - 1.5 &&
             run > cell + 1.0 + soi_farm_joint(cell + 1.0, plots, strip)) {
    cell += 1.0;
  }
  float edge_run = min(run - cell - soi_farm_joint(cell, plots, strip),
                       cell + 1.0 + soi_farm_joint(cell + 1.0, plots, strip) - run) *
                   plot_length;
  float edge_across = min(across, strip_width - across);

  vec2 id = strip + vec2(cell * 1.9, 0.0);
  // Some plots of a wide strip are worked as two narrow ones.
  float halved = step(0.58, soi_farm_hash(id + vec2(13.0, 71.0))) *
                 step(k_farm_strip_width * 0.75, strip_width);
  float half_line = strip_width * mix(0.42, 0.58, soi_farm_hash(id + vec2(5.0, 3.0)));
  float upper = step(half_line, across);
  edge_across = mix(edge_across, min(edge_across, abs(across - half_line)), halved);
  id += vec2(0.0, 0.5) * halved * upper;

  FarmPlot plot;
  plot.edge = min(edge_run, edge_across);

  // A cart track parts every other pair of strips, and ends with the field.
  float upper_strip = mod(band, 2.0);
  float paired = max(upper_strip, step(band, bands - 1.5));
  plot.track = mix(strip_width - across, across, upper_strip);
  plot.track = mix(1.0e3, max(plot.track, -inside), paired);

  // A field of one plot is always sown.
  float lone = step(bands * plots, 1.5);
  float pick = soi_farm_hash(id + vec2(101.0, 17.0)) * mix(1.0, 0.90, lone);
  plot.kind = pick < 0.36   ? k_farm_wheat
              : pick < 0.50 ? k_farm_green_corn
              : pick < 0.63 ? k_farm_ploughed
              : pick < 0.80 ? k_farm_vines
              : pick < 0.91 ? k_farm_garden
                            : k_farm_pasture;

  // Rows are counted along one side of the field and run along the other.
  float crosswise = step(0.74, soi_farm_hash(id + vec2(31.0, 7.0)));
  plot.row = mix(at.y, at.x, crosswise);
  plot.along = mix(lengthwise, vec2(lengthwise.y, -lengthwise.x), crosswise);
  plot.tone = soi_farm_hash(id + vec2(57.0, 43.0));
  plot.grain = soi_farm_hash(id + vec2(3.0, 89.0));
  return plot;
}

// The colour of standing corn, ripe or green.
vec3 soi_farm_corn(FarmPlot plot) {
  return plot.kind == k_farm_wheat
             ? mix(vec3(0.80, 0.57, 0.16), vec3(0.90, 0.69, 0.24), plot.tone)
             : mix(vec3(0.33, 0.48, 0.16), vec3(0.45, 0.58, 0.20), plot.tone);
}

// How much of a point is standing crop rather than baulk or track.
float soi_farm_body(FarmPlot plot, float soften) {
  float body = smoothstep(k_farm_baulk, k_farm_baulk + 0.45 + soften, plot.edge);
  body *= smoothstep(
      k_farm_track_half_width, k_farm_track_half_width + 0.5 + soften, plot.track);
  return body;
}

// Vines and garden beds are planted on a lattice: rows a fixed distance apart,
// and a plant every so often along each row.
struct FarmPlant {
  // Metres from the nearest plant, along the row and across it.
  vec2 offset;
  // How far the plant's leaf spreads, and a number in 0..1 of its own.
  float reach;
  float seed;
};

FarmPlant soi_farm_plant(FarmPlot plot, vec2 world) {
  bool vines = plot.kind == k_farm_vines;
  float period = vines ? 2.5 : 1.05;
  float pitch = vines ? 1.15 : 0.62;
  float row_index = floor(plot.row / period);
  float off_row = (fract(plot.row / period) - 0.5) * period;
  float stem = dot(world, plot.along) / pitch + soi_farm_hash(vec2(row_index, 4.0));
  float stem_index = floor(stem);
  FarmPlant plant;
  plant.offset = vec2((fract(stem) - 0.5) * pitch, off_row);
  plant.seed = soi_farm_hash(vec2(stem_index, row_index));
  plant.reach = vines ? mix(0.50, 0.74, plant.seed) : mix(0.20, 0.34, plant.seed);
  return plant;
}
