// Farm plots: where a map marks tilled country, the land is cut into strips
// the way a plough team works it, and every strip is given a crop. The ground
// paints the plots and the grass layer grows what stands in them, so both read
// the same layout from here.

const float k_farm_strip_width = 30.0;
const float k_farm_plot_length = 46.0;
const float k_farm_angle = 0.42;
const float k_farm_warp_reach = 16.0;
const float k_farm_warp_frequency = 0.011;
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

float soi_farm_joint(float cell, float band) {
  return (soi_farm_hash(vec2(cell, band * 1.37 + 5.0)) - 0.5) * 0.56;
}

FarmPlot soi_farm_plot(vec2 world) {
  vec2 warp = vec2(soi_farm_noise(world * k_farm_warp_frequency),
                   soi_farm_noise(world * k_farm_warp_frequency + vec2(37.0, 11.0))) -
              0.5;
  vec2 p = world + warp * k_farm_warp_reach;
  float c = cos(k_farm_angle);
  float s = sin(k_farm_angle);
  vec2 q = vec2(c * p.x + s * p.y, -s * p.x + c * p.y);

  float band = floor(q.y / k_farm_strip_width);
  float across = q.y - band * k_farm_strip_width;

  float plot_length = k_farm_plot_length * mix(0.72, 1.45, soi_farm_hash(vec2(band, 3.7)));
  float run = q.x / plot_length + soi_farm_hash(vec2(band, 9.1)) * 7.0;
  float cell = floor(run);
  float f = run - cell;
  float joint_lo = soi_farm_joint(cell, band);
  float joint_hi = soi_farm_joint(cell + 1.0, band);
  if (f < joint_lo) {
    cell -= 1.0;
    f += 1.0;
    joint_hi = joint_lo;
    joint_lo = soi_farm_joint(cell, band);
  } else if (f > 1.0 + joint_hi) {
    cell += 1.0;
    f -= 1.0;
    joint_lo = joint_hi;
    joint_hi = soi_farm_joint(cell + 1.0, band);
  }
  float edge_run = min(f - joint_lo, 1.0 + joint_hi - f) * plot_length;
  float edge_across = min(across, k_farm_strip_width - across);

  vec2 id = vec2(cell, band);
  // Some plots are worked as two narrow strips.
  float halved = step(0.58, soi_farm_hash(id + vec2(13.0, 71.0)));
  float half_line = k_farm_strip_width * mix(0.42, 0.58, soi_farm_hash(id + vec2(5.0, 3.0)));
  float upper = step(half_line, across);
  edge_across = mix(edge_across, min(edge_across, abs(across - half_line)), halved);
  id += vec2(0.0, 0.5) * halved * upper;

  FarmPlot plot;
  plot.edge = min(edge_run, edge_across);

  float lane = mod(band, 2.0);
  plot.track = mix(across, k_farm_strip_width - across, lane);

  float pick = soi_farm_hash(id + vec2(101.0, 17.0));
  plot.kind = pick < 0.36   ? k_farm_wheat
              : pick < 0.50 ? k_farm_green_corn
              : pick < 0.63 ? k_farm_ploughed
              : pick < 0.80 ? k_farm_vines
              : pick < 0.91 ? k_farm_garden
                            : k_farm_pasture;

  float crosswise = step(0.74, soi_farm_hash(id + vec2(31.0, 7.0)));
  plot.row = mix(q.y, q.x, crosswise);
  vec2 along_local = mix(vec2(1.0, 0.0), vec2(0.0, 1.0), crosswise);
  plot.along = vec2(c * along_local.x - s * along_local.y,
                    s * along_local.x + c * along_local.y);
  plot.tone = soi_farm_hash(id + vec2(57.0, 43.0));
  plot.grain = soi_farm_hash(id + vec2(3.0, 89.0));
  return plot;
}

// How much of a point is standing crop rather than baulk or track.
float soi_farm_body(FarmPlot plot, float soften) {
  float body = smoothstep(k_farm_baulk, k_farm_baulk + 0.45 + soften, plot.edge);
  body *= smoothstep(k_farm_track_half_width,
                     k_farm_track_half_width + 0.5 + soften,
                     plot.track);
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
