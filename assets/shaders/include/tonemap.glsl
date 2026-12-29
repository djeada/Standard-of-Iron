const float k_soi_grade_exposure = 2.16;
const float k_soi_grade_white_point = 3.70;
const float k_soi_grade_contrast = 1.34;
const float k_soi_grade_hue_keep = 0.72;
const float k_soi_grade_pivot = 0.34;
const float k_soi_grade_saturation = 1.16;
const float k_soi_grade_ground_saturation = 1.24;
const float k_soi_grade_chroma_low = 0.10;
const float k_soi_grade_chroma_high = 0.30;
const float k_soi_grade_ground_luma_low = 0.18;
const float k_soi_grade_ground_luma_high = 0.30;
const vec3 k_soi_grade_shadow_lift = vec3(0.0065, 0.0075, 0.0110);
const vec3 k_soi_grade_highlight_tint = vec3(1.0, 1.0, 0.995);
const vec3 k_soi_grade_shadow_tone = vec3(0.88, 0.97, 1.14);
const vec3 k_soi_grade_highlight_tone = vec3(1.035, 1.005, 0.975);
const float k_soi_grade_split_strength = 0.52;
const float k_soi_grade_split_balance = 0.36;
const vec3 k_soi_grade_luma = vec3(0.2126, 0.7152, 0.0722);

const float k_soi_filmic_a = 0.22;
const float k_soi_filmic_b = 0.30;
const float k_soi_filmic_c = 0.10;
const float k_soi_filmic_d = 0.20;
const float k_soi_filmic_e = 0.01;
const float k_soi_filmic_f = 0.30;

vec3 soi_filmic_curve(vec3 x) {
  return ((x * (k_soi_filmic_a * x + k_soi_filmic_c * k_soi_filmic_b) +
           k_soi_filmic_d * k_soi_filmic_e) /
          (x * (k_soi_filmic_a * x + k_soi_filmic_b) +
           k_soi_filmic_d * k_soi_filmic_f)) -
         k_soi_filmic_e / k_soi_filmic_f;
}

vec3 soi_tonemap(vec3 linear_color) {
  vec3 exposed = max(linear_color, vec3(0.0)) * k_soi_grade_exposure;
  vec3 white = soi_filmic_curve(vec3(k_soi_grade_white_point));
  return soi_filmic_curve(exposed) / white;
}

// Marble and ash stay grey under a tinted grade. How grey a colour is does not depend
// on how dark it is, or a moonlit field falls apart into grey and violet patches.
float soi_neutral_amount(vec3 color) {
  float peak = max(max(color.r, color.g), color.b);
  float chroma = peak - min(min(color.r, color.g), color.b);
  return 1.0 - smoothstep(0.04, 0.15, chroma / max(peak, 1e-3));
}

vec3 soi_split_tone(vec3 color, float strength) {
  float luma = clamp(dot(color, k_soi_grade_luma), 0.0, 1.0);
  float highlight_weight = smoothstep(k_soi_grade_split_balance, 1.0, luma);
  float shadow_weight = 1.0 - smoothstep(0.0, k_soi_grade_split_balance * 1.6, luma);
  vec3 tone = mix(vec3(1.0), k_soi_grade_shadow_tone, shadow_weight * strength);
  tone = mix(tone, k_soi_grade_highlight_tone, highlight_weight * strength);
  return color * tone;
}

// Grass in the shade of a blue sky drifts to emerald, a colour no Italian hillside has.
// Greens are led back towards olive; water and painted teal, as blue as they are green,
// are left alone.
vec3 soi_olive_greens(vec3 color) {
  float lead = (color.g - max(color.r, color.b)) / max(color.g, 1e-3);
  float leafy = smoothstep(0.06, 0.34, lead);
  float luma = dot(color, k_soi_grade_luma);
  vec3 olive = vec3(mix(color.r, color.g, 0.34), color.g, color.b * 0.74);
  olive *= luma / max(dot(olive, k_soi_grade_luma), 1e-4);
  return mix(color, olive, leafy);
}

vec3 soi_grade(vec3 mapped_color) {
  mapped_color = soi_olive_greens(mapped_color);
  float mapped_luma = max(dot(mapped_color, k_soi_grade_luma), 0.0);
  float contrast_weight =
      smoothstep(0.04, 0.24, mapped_luma) * (1.0 - smoothstep(0.72, 1.0, mapped_luma));
  float contrast = mix(1.0, k_soi_grade_contrast, contrast_weight);
  // Contrast taken channel by channel drains the weakest one, and a shaded meadow
  // turns emerald. Most of it is taken from the brightness instead.
  vec3 by_channel =
      max((mapped_color - k_soi_grade_pivot) * contrast + k_soi_grade_pivot, vec3(0.0));
  float target_luma =
      max((mapped_luma - k_soi_grade_pivot) * contrast + k_soi_grade_pivot, 0.0);
  vec3 by_value = mapped_color * (target_luma / max(mapped_luma, 1e-4));
  vec3 contrasted = mix(by_channel, by_value, k_soi_grade_hue_keep);
  float luma = dot(contrasted, k_soi_grade_luma);

  float source_chroma = max(max(contrasted.r, contrasted.g), contrasted.b) -
                        min(min(contrasted.r, contrasted.g), contrasted.b);
  float chroma_weight =
      max(smoothstep(k_soi_grade_chroma_low, k_soi_grade_chroma_high, source_chroma),
          1.0 - smoothstep(k_soi_grade_ground_luma_low,
                           k_soi_grade_ground_luma_high,
                           dot(contrasted, k_soi_grade_luma)));
  float saturation =
      mix(mix(k_soi_grade_ground_saturation, k_soi_grade_saturation, chroma_weight),
          1.0,
          smoothstep(0.55, 0.95, luma));
  vec3 saturated = mix(vec3(luma), contrasted, saturation);
  saturated = max(saturated, vec3(0.0));
  vec3 tinted =
      mix(saturated, saturated * k_soi_grade_highlight_tint, clamp(luma, 0.0, 1.0));
  tinted = soi_split_tone(tinted, k_soi_grade_split_strength);

  float neutral = soi_neutral_amount(mapped_color);
  tinted = mix(tinted, vec3(dot(tinted, k_soi_grade_luma)), neutral);
  vec3 lifted =
      k_soi_grade_shadow_lift + tinted * (vec3(1.0) - k_soi_grade_shadow_lift);
  return clamp(lifted, 0.0, 1.0);
}

vec3 soi_finalize(vec3 linear_color) {
  return soi_grade(soi_tonemap(linear_color));
}

const vec3 k_soi_night_shadow_tone = vec3(0.74, 0.90, 1.12);
const vec3 k_soi_night_highlight_tone = vec3(0.98, 1.00, 1.04);
const float k_soi_night_desaturation = 0.16;
const float k_soi_night_moonlit_desaturation = 0.62;
const float k_soi_night_moonlit_lift = 0.16;
const float k_soi_night_black_crush = 0.0025;
const vec3 k_soi_dusk_shadow_tone = vec3(0.86, 0.91, 1.04);
const vec3 k_soi_dusk_highlight_tone = vec3(1.08, 0.94, 0.78);
const float k_soi_dusk_saturation = 0.07;

vec3 soi_time_of_day_grade(vec3 color, float night, float dusk) {
  float luma = clamp(dot(color, k_soi_grade_luma), 0.0, 1.0);
  float shadow_weight = 1.0 - smoothstep(0.0, 0.55, luma);
  float highlight_weight = smoothstep(0.35, 1.0, luma);

  vec3 night_tone = mix(vec3(1.0), k_soi_night_shadow_tone, shadow_weight);
  night_tone = mix(night_tone, k_soi_night_highlight_tone, highlight_weight);
  vec3 night_color = color * night_tone;
  // The eye loses colour by moonlight, but not by a lamp: stone and shade go to one
  // cool blue, while fire, brick and the red of the legions keep their warmth.
  float warmth = smoothstep(0.26, 0.60, (color.r - color.b) / max(color.r, 1e-3));
  float moonlit = shadow_weight * (1.0 - warmth);
  night_color =
      mix(night_color,
          vec3(luma) * night_tone,
          k_soi_night_desaturation + k_soi_night_moonlit_desaturation * moonlit);
  night_color *= 1.0 + k_soi_night_moonlit_lift * moonlit;
  night_color = max(night_color - k_soi_night_black_crush, vec3(0.0)) /
                (1.0 - k_soi_night_black_crush);
  color = mix(color, night_color, clamp(night, 0.0, 1.0));

  vec3 dusk_tone = mix(vec3(1.0), k_soi_dusk_shadow_tone, shadow_weight);
  dusk_tone = mix(dusk_tone, k_soi_dusk_highlight_tone, highlight_weight);
  vec3 dusk_color = color * dusk_tone;
  dusk_color = mix(vec3(luma), dusk_color, 1.0 + k_soi_dusk_saturation);
  float neutral = soi_neutral_amount(color);
  dusk_color = mix(dusk_color, vec3(dot(dusk_color, k_soi_grade_luma)), neutral);
  color = mix(color, max(dusk_color, vec3(0.0)), clamp(dusk, 0.0, 1.0));
  return clamp(color, 0.0, 1.0);
}

const float k_soi_display_gamma = 1.38;

vec3 soi_display_encode(vec3 graded_color) {
  return pow(clamp(graded_color, 0.0, 1.0), vec3(1.0 / k_soi_display_gamma));
}

// The game wears the colours of a fresco: earth pigments for the land, and over them
// the few dyes that were worth a fortune. Red, murex, blue, teal and bronze are laid on
// strongly, so the eye goes first to what somebody wears, paints or hoists. Straw and
// sand, which fill most of a picture, keep to the back.
const float k_soi_fresco_pivot = 0.46;
const float k_soi_fresco_toe = 1.05;
const float k_soi_fresco_shoulder = 1.30;
const float k_soi_fresco_dye = 1.78;
const float k_soi_fresco_leaf = 1.24;
const float k_soi_fresco_straw = 1.26;
const float k_soi_fresco_straw_depth = 0.11;
const vec3 k_soi_fresco_shade = vec3(0.93, 0.972, 1.15);

// Takes and gives colours as they are shown. By night the darks are left alone.
vec3 soi_fresco(vec3 shown, float darkness) {
  float value = max(dot(shown, k_soi_grade_luma), 1e-4);
  float deep =
      k_soi_fresco_pivot * pow(min(value / k_soi_fresco_pivot, 1.0), k_soi_fresco_toe);
  float bright = (1.0 - k_soi_fresco_pivot) *
                 pow(clamp((1.0 - value) / (1.0 - k_soi_fresco_pivot), 0.0, 1.0),
                     k_soi_fresco_shoulder);
  float curved = value < k_soi_fresco_pivot ? deep : 1.0 - bright;
  curved = mix(curved, value, 0.75 * darkness);
  vec3 color = shown * (curved / value);

  float peak = max(max(color.r, color.g), max(color.b, 1e-3));
  float chroma = peak - min(min(color.r, color.g), color.b);
  float strength = chroma / peak;
  // 1 is yellow, and it falls off evenly towards red on one side and green on the
  // other: a pasture lies right across it and must not break up into patches.
  float yellow =
      (min(color.r, color.g) - color.b) / max(max(color.r, color.g) - color.b, 1e-3);
  float straw = smoothstep(0.28, 0.50, yellow);
  float leaf = smoothstep(0.0, 0.30, (color.g - max(color.r, color.b)) / peak);
  float gain =
      mix(mix(k_soi_fresco_dye, k_soi_fresco_straw, straw), k_soi_fresco_leaf, leaf);
  // What is grey stays grey, and what is already as strong as it can be is not torn.
  gain = 1.0 + (gain - 1.0) * smoothstep(0.08, 0.34, strength) *
                   (1.0 - 0.45 * smoothstep(0.60, 0.95, strength));
  color = max(vec3(curved) + (color - curved) * gain, vec3(0.0));
  color *= 1.0 - k_soi_fresco_straw_depth * straw * smoothstep(0.35, 0.70, curved);

  float shade = (1.0 - smoothstep(0.06, 0.42, curved)) *
                (1.0 - 0.75 * smoothstep(0.45, 0.80, strength));
  return clamp(color * mix(vec3(1.0), k_soi_fresco_shade, shade), 0.0, 1.0);
}
