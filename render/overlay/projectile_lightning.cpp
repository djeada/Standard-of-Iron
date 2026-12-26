#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

#include "render/overlay/projectile_renderer_internal.h"

// The philosopher's thunderbolt: the spark he throws and the strike it calls.
namespace Render::GL::projectile_renderer_detail {

namespace {

constexpr QVector3D k_blue{0.42F, 0.62F, 1.0F};
constexpr QVector3D k_corona{0.66F, 0.80F, 1.0F};
constexpr QVector3D k_violet{0.42F, 0.32F, 0.92F};
constexpr float k_pulse_seconds = 0.13F;
constexpr float k_spread_seconds = 0.42F;

// Match the shock ring's deceleration in combat_dust.vert. The discharge
// leads with a bright front, then leaves finer branches behind it.
auto arc_reach(float spread) -> float {
  return std::lerp(0.35F, 1.30F, spread * (2.0F - spread));
}

} // namespace

void draw_thunderbolt_in_flight(FrameSubmitter* renderer,
                                const Game::Systems::ProjectileView& projectile,
                                const QVector3D& pos,
                                float flight_length) {
  float const time = renderer->get_animation_time();
  QVector3D const along = flight_tangent(projectile);
  float const tail = std::min(1.5F, 0.25F + (flight_length * projectile.progress));
  int const strike = static_cast<int>(time * 22.0F);
  // A thin violet filament separates from the blue trail at the back. Both
  // channels feed the same white point, even when the target changes course.
  QVector3D const head = pos + along * 0.18F;
  QVector3D const side(-along.z(), 0.0F, along.x());
  QVector3D const fork = pos - along * (tail * 0.60F) + side * (tail * 0.14F);
  renderer->lightning(pos - along * tail, head, k_blue, 0.030F, 1.0F, strike);
  renderer->lightning(fork, head, k_violet, 0.016F, 0.60F, strike + 311);
  renderer->metal_spark(head, k_corona, 0.20F, 1.0F, std::fmod(time, 0.12F), -along);
  Render::LocalLight spark;
  spark.position = pos;
  spark.color = QVector3D(0.55F, 0.72F, 1.0F);
  spark.radius = 3.6F;
  spark.intensity = 1.1F;
  renderer->local_light(spark);
}

// Zeus answers the scholar: the sky strikes where the spark went, twice more in
// the same breath, and the charge runs out over the ground.
void render_thunderbolt_impact(FrameSubmitter* renderer,
                               const Game::Systems::ProjectileImpactEvent& impact,
                               bool reduced_effects,
                               float progress,
                               float fade) {
  constexpr float k_sky_height = 8.5F;
  float const scale = std::max(0.5F, impact.scale);
  float const age = impact.age;
  if (age < 0.0F || fade <= 0.0F) {
    return;
  }
  float const angle = (impact.position.x() * 12.9F) + (impact.position.z() * 78.2F);

  int const pulse = static_cast<int>(age / k_pulse_seconds);
  float const into = (age / k_pulse_seconds) - static_cast<float>(pulse);
  constexpr std::array<float, 3> k_pulse_strength{1.0F, 0.72F, 0.34F};
  // One strike without the repeats is enough where flashing light is unwelcome.
  float const strength =
      pulse < (reduced_effects ? 1 : static_cast<int>(k_pulse_strength.size()))
          ? k_pulse_strength[static_cast<std::size_t>(pulse)]
          : 0.0F;
  float const strike = strength * (1.0F - (into * into * 0.85F));
  if (strike > 0.0F) {
    QVector3D const sky =
        impact.position +
        QVector3D(std::sin(angle) * 1.6F, k_sky_height, std::cos(angle) * 1.6F);
    const auto tint = k_blue * strength + k_violet * (1.0F - strength);
    const float width = (0.024F + 0.028F * strength) * scale;
    renderer->lightning(sky, impact.position, tint, width, strike, pulse);

    Render::LocalLight flash;
    flash.position = impact.position + QVector3D(0.0F, 1.1F, 0.0F);
    flash.color = QVector3D(0.62F, 0.76F, 1.0F);
    flash.radius = 7.5F;
    flash.intensity = (reduced_effects ? 1.2F : 2.6F) * strike;
    renderer->local_light(flash);
  }

  float const spread = std::clamp(age / k_spread_seconds, 0.0F, 1.0F);
  if (spread < 1.0F) {
    renderer->shock_ring(impact.position + QVector3D(0.0F, 0.05F, 0.0F),
                         k_blue,
                         1.35F * scale,
                         0.85F * (1.0F - spread),
                         spread);
  }
  if (reduced_effects) {
    return;
  }

  float const crawl = std::clamp(1.0F - (age / 0.55F), 0.0F, 1.0F);
  if (crawl > 0.0F) {
    // The shader seeds the forks from the struck endpoint. Keep it stationary
    // and extend the opposite ends so the paths change only on a new pulse.
    constexpr int k_ground_arcs = 6;
    constexpr float k_step = 2.0F * std::numbers::pi_v<float> / k_ground_arcs;
    const int stroke = std::min(pulse, static_cast<int>(k_pulse_strength.size()) - 1);
    const auto root = impact.position + QVector3D(0.0F, 0.14F, 0.0F);
    const float radius = arc_reach(spread) * scale;
    std::array<QVector3D, k_ground_arcs> branches{};
    for (int arc = 0; arc < k_ground_arcs; ++arc) {
      const float step = static_cast<float>(arc);
      const float turn = angle + step * k_step + 0.18F * std::sin(angle + step * 2.4F);
      const bool leading = arc % 2 == 0;
      const float reach = (leading ? 0.94F : 0.68F) + 0.06F * std::cos(turn * 5.0F);
      auto& branch = branches[static_cast<std::size_t>(arc)];
      branch = QVector3D(std::sin(turn), 0.0F, std::cos(turn)) * reach;
      const auto tip = impact.position + branch * radius + QVector3D(0.0F, 0.10F, 0.0F);
      renderer->lightning(tip,
                          root,
                          leading ? k_blue : k_violet,
                          (leading ? 0.016F : 0.011F) * scale,
                          (leading ? 0.90F : 0.60F) * crawl,
                          stroke * k_ground_arcs + arc + 1);
    }

    // Three sparks at contact, three on the return stroke, two at the rim.
    // Sample the branch at emission so each spark leaves the moving front.
    constexpr float k_spark_lifetime = 0.24F;
    constexpr std::array<std::size_t, 3> k_sparks{3, 3, 2};
    for (std::size_t wave = 0; wave < k_sparks.size(); ++wave) {
      const float delay = static_cast<float>(wave) * k_pulse_seconds;
      const float elapsed = age - delay;
      if (elapsed < 0.0F || elapsed >= k_spark_lifetime) {
        continue;
      }
      const float offset = wave == 0 ? 0.0F : arc_reach(delay / k_spread_seconds);
      for (std::size_t spark = 0; spark < k_sparks[wave]; ++spark) {
        const auto& branch = branches[(2 * spark + wave) % branches.size()];
        renderer->metal_spark(root + branch * (scale * offset),
                              k_corona,
                              (0.42F - 0.07F * static_cast<float>(wave)) * scale,
                              1.25F * fade,
                              elapsed,
                              branch + QVector3D(0.0F, 0.8F, 0.0F));
      }
    }
  }

  float const smoke = std::clamp((progress - 0.10F) * 2.2F, 0.0F, 1.0F);
  if (smoke > 0.0F) {
    renderer->combat_dust(impact.position +
                              QVector3D(0.0F, 0.15F + 0.5F * progress, 0.0F),
                          QVector3D(0.42F, 0.44F, 0.50F),
                          (0.45F + 0.75F * progress) * scale,
                          0.8F * smoke * fade,
                          age);
  }
}

} // namespace Render::GL::projectile_renderer_detail
