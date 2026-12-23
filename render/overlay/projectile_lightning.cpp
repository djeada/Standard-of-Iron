#include <algorithm>
#include <array>
#include <cmath>

#include "render/overlay/projectile_renderer_internal.h"

// The philosopher's thunderbolt: the spark he throws and the strike it calls.
namespace Render::GL::projectile_renderer_detail {

void draw_thunderbolt_in_flight(FrameSubmitter* renderer,
                                const Game::Systems::ProjectileView& projectile,
                                const QVector3D& pos,
                                float flight_length) {
  // A crooked spark with its tail still snapping back towards his hand.
  QVector3D const blue(0.42F, 0.62F, 1.0F);
  float const time = renderer->get_animation_time();
  QVector3D const along = flight_tangent(projectile);
  float const tail = std::min(1.5F, 0.25F + (flight_length * projectile.progress));
  int const strike = static_cast<int>(time * 22.0F);
  renderer->lightning(
      pos - along * tail, pos + along * 0.18F, blue, 0.030F, 1.0F, strike);
  renderer->lightning(
      pos - along * tail * 0.6F, pos + along * 0.10F, blue, 0.018F, 0.7F, strike + 311);
  renderer->metal_spark(pos,
                        QVector3D(0.66F, 0.80F, 1.0F),
                        0.20F,
                        1.0F,
                        std::fmod(time, 0.12F),
                        along * -1.0F);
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
  constexpr float k_pulse_seconds = 0.13F;
  QVector3D const blue(0.42F, 0.62F, 1.0F);
  float const scale = std::max(0.5F, impact.scale);
  float const age = impact.age;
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
    renderer->lightning(sky, impact.position, blue, 0.052F * scale, strike, pulse);

    Render::LocalLight flash;
    flash.position = impact.position + QVector3D(0.0F, 1.1F, 0.0F);
    flash.color = QVector3D(0.62F, 0.76F, 1.0F);
    flash.radius = 7.5F;
    flash.intensity = (reduced_effects ? 1.2F : 2.6F) * strike;
    renderer->local_light(flash);
  }

  float const spread = std::clamp(age / 0.42F, 0.0F, 1.0F);
  renderer->weapon_arc(impact.position + QVector3D(0.0F, 0.05F, 0.0F),
                       blue,
                       1.35F * scale,
                       0.85F * (1.0F - spread),
                       spread,
                       QVector3D(0.0F, 0.0F, 1.0F),
                       1.0F);
  if (reduced_effects) {
    return;
  }

  constexpr int k_ground_arcs = 6;
  float const crawl = std::clamp(1.0F - (age / 0.55F), 0.0F, 1.0F);
  for (int arc = 0; crawl > 0.0F && arc < k_ground_arcs; ++arc) {
    float const turn = angle + (static_cast<float>(arc) * 1.0472F) +
                       (0.35F * std::sin(age * 23.0F + static_cast<float>(arc) * 2.0F));
    float const reach =
        (0.35F + 0.95F * spread) * scale * (0.7F + 0.3F * std::sin(turn * 5.0F));
    QVector3D const tip(std::sin(turn) * reach, 0.10F, std::cos(turn) * reach);
    renderer->lightning(impact.position + QVector3D(0.0F, 0.18F, 0.0F),
                        impact.position + tip,
                        blue,
                        0.016F * scale,
                        0.9F * crawl,
                        (static_cast<int>(age / 0.05F) * 7) + arc);
  }

  constexpr int k_spark_count = 8;
  for (int spark = 0; spark < k_spark_count; ++spark) {
    float const seed = angle + (static_cast<float>(spark) * 2.399963F);
    QVector3D const out(std::cos(seed), 0.8F, std::sin(seed));
    renderer->metal_spark(impact.position + QVector3D(0.0F, 0.12F, 0.0F),
                          QVector3D(0.66F, 0.80F, 1.0F),
                          0.42F * scale,
                          1.25F * fade,
                          age,
                          out);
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
