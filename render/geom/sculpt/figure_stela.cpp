#include <algorithm>
#include <cmath>

#include "render/geom/sculpt/field.h"
#include "render/geom/sculpt/figures.h"

// A votive stone from the tophet of Carthage, the field near the harbours where
// they stood in rows by the thousand: a narrow slab under a gable, with the
// crescent over the disc, a hand raised in blessing, and the sign of Tanit.
// After the limestone stelae of the 4th to 2nd century BC in the National
// Museum of Carthage.
namespace Render::GL::Sculpt {

namespace {

constexpr float k_half_width = 0.205F;
constexpr float k_half_depth = 0.060F;
constexpr float k_shoulder = 1.000F;
constexpr float k_peak = 1.225F;
// The carving stands in sunk panels and reaches as far out as the frame around
// them.
constexpr float k_front = k_half_depth;
constexpr float k_sunk = 0.022F;

// A shape drawn on the front, given as a distance in its plane.
[[nodiscard]] auto raised(const QVector3D& p, float outline) -> float {
  return overlap(outline, std::abs(p.x() - k_front + 0.014F) - 0.014F, 0.006F);
}

[[nodiscard]] auto
bar(const QVector3D& p, const QVector3D& a, const QVector3D& b, float thick) -> float {
  QVector3D const flat(0.0F, p.y(), p.z());
  return limb(flat, a, b, thick, thick);
}

[[nodiscard]] auto disc(const QVector3D& p, float height, float radius) -> float {
  return length_of({0.0F, p.y() - height, p.z()}) - radius;
}

[[nodiscard]] auto
panel(const QVector3D& p, float low, float high, float half_width) -> float {
  return block(p,
               {k_front, (low + high) * 0.5F, 0.0F},
               {k_sunk, (high - low) * 0.5F, half_width},
               0.004F);
}

[[nodiscard]] auto slab(const QVector3D& p) -> float {
  float stone = block(p,
                      {0.0F, k_peak * 0.5F, 0.0F},
                      {k_half_depth, k_peak * 0.5F, k_half_width},
                      0.008F);
  constexpr float k_pitch = (k_peak - k_shoulder) / k_half_width;
  float const roof = (p.y() + (k_pitch * std::abs(p.z())) - k_peak) /
                     std::sqrt(1.0F + (k_pitch * k_pitch));
  stone = overlap(stone, roof, 0.008F);
  // A leaf at the peak and one on either shoulder.
  stone = fuse(
      stone, egg(p, {0.0F, k_peak + 0.010F, 0.0F}, {0.050F, 0.062F, 0.044F}), 0.014F);
  QVector3D const mirrored(p.x(), p.y(), std::abs(p.z()));
  stone = fuse(stone,
               egg(mirrored,
                   {0.0F, k_shoulder + 0.030F, k_half_width - 0.022F},
                   {0.048F, 0.056F, 0.032F}),
               0.012F);
  stone = cut_away(stone, panel(p, 0.090F, 0.620F, 0.160F), 0.005F);
  return cut_away(stone, panel(p, 0.665F, 1.010F, 0.160F), 0.005F);
}

// A triangle with a bar across its tip and a disc on top, arms raised: the
// goddess, or somebody praying to her.
[[nodiscard]] auto sign_of_tanit(const QVector3D& p) -> float {
  constexpr float k_foot = 0.125F;
  constexpr float k_tip = 0.440F;
  constexpr float k_spread = 0.120F / (k_tip - k_foot);
  float const side = (std::abs(p.z()) - ((k_tip - p.y()) * k_spread)) /
                     std::sqrt(1.0F + (k_spread * k_spread));
  float outline = std::max(side, k_foot - p.y());
  QVector3D const mirrored(p.x(), p.y(), std::abs(p.z()));
  outline = std::min(
      outline, bar(mirrored, {0.0F, 0.436F, 0.0F}, {0.0F, 0.436F, 0.108F}, 0.0165F));
  outline = std::min(
      outline, bar(mirrored, {0.0F, 0.436F, 0.108F}, {0.0F, 0.505F, 0.126F}, 0.0150F));
  outline = std::min(outline, disc(p, 0.520F, 0.056F));
  return raised(p, outline);
}

[[nodiscard]] auto crescent_over_disc(const QVector3D& p) -> float {
  // The horns point down, as they do on nearly every stone from Carthage.
  float const moon = std::max(disc(p, 0.905F, 0.110F),
                              0.078F - length_of({0.0F, p.y() - 0.872F, p.z()}));
  return raised(p, std::min(moon, disc(p, 0.858F, 0.041F)));
}

[[nodiscard]] auto blessing_hand(const QVector3D& p) -> float {
  float outline = bar(p, {0.0F, 0.682F, 0.0F}, {0.0F, 0.716F, 0.0F}, 0.025F);
  for (int finger = -1; finger <= 1; ++finger) {
    auto const lean = static_cast<float>(finger);
    outline = std::min(outline,
                       bar(p,
                           {0.0F, 0.721F, 0.016F * lean},
                           {0.0F, 0.774F - (0.008F * std::abs(lean)), 0.021F * lean},
                           0.0080F));
  }
  outline = std::min(outline,
                     bar(p, {0.0F, 0.698F, 0.019F}, {0.0F, 0.728F, 0.044F}, 0.0085F));
  return raised(p, outline);
}

} // namespace

auto stela_figure() -> Figure {
  Figure figure;
  figure.size = 1.35F;
  figure.plinth = {.half_x = 0.170F,
                   .half_z = 0.330F,
                   .shaft = 0.020F,
                   .lamps = Material::SoulFlame};
  figure.add(slab, {-0.09F, -0.02F, -0.24F}, {0.09F, 1.32F, 0.24F}, 0.0085F, 900);
  figure.add(
      sign_of_tanit, {0.02F, 0.10F, -0.16F}, {0.08F, 0.60F, 0.16F}, 0.0052F, 420);
  figure.add(
      crescent_over_disc, {0.02F, 0.78F, -0.13F}, {0.08F, 1.03F, 0.13F}, 0.0050F, 300);
  figure.add(
      blessing_hand, {0.02F, 0.65F, -0.06F}, {0.08F, 0.81F, 0.07F}, 0.0040F, 260);
  return figure;
}

} // namespace Render::GL::Sculpt
