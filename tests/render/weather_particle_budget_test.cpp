#include <gtest/gtest.h>

#include "render/frame/graphics_settings.h"
#include "render/frame/rain_gpu.h"
#include "render/ground/rain_renderer.h"
#include "scene/environment_lighting.h"

namespace {

auto density_at(float intensity, float quality_scale, float camera_height) -> float {
  return Render::GL::weather_particle_density({.intensity = intensity,
                                               .quality_scale = quality_scale,
                                               .camera_height = camera_height});
}

} // namespace

TEST(WeatherMotion, PrecipitationAndSurfaceGustsShareAHeading) {
  Render::GL::RainRenderer rain;
  rain.set_wind_strength(0.65F);
  rain.set_wind_direction_deg(270.0F);
  EXPECT_TRUE(rain.surface_wind().isNull());

  rain.set_enabled(true);
  Render::EnvironmentLightingState state;
  state.surface_wind = rain.surface_wind();
  const auto packed = state.packed_std140();
  EXPECT_NEAR(packed[28], -1.0F, 1.0e-5F);
  EXPECT_NEAR(packed[29], 0.0F, 1.0e-5F);
  EXPECT_FLOAT_EQ(packed[30], 0.65F);

  rain.set_weather_type(Game::Map::WeatherType::Snow);
  rain.set_wind_direction_deg(0.0F);
  rain.set_wind_strength(1.5F);
  state.surface_wind = rain.surface_wind();
  const auto snow = state.packed_std140();
  EXPECT_FLOAT_EQ(snow[28], 0.0F);
  EXPECT_FLOAT_EQ(snow[29], 1.0F);
  EXPECT_FLOAT_EQ(snow[30], 1.0F);
  rain.set_enabled(false);
  state.surface_wind = rain.surface_wind();
  EXPECT_FLOAT_EQ(state.packed_std140()[30], 0.0F);
}

TEST(WeatherParticleBudgetTest, LightMediumAndHeavyProduceDistinctDensities) {
  const float light = density_at(Game::Map::k_weather_intensity_light, 1.0F, 0.0F);
  const float medium = density_at(Game::Map::k_weather_intensity_medium, 1.0F, 0.0F);
  const float heavy = density_at(Game::Map::k_weather_intensity_heavy, 1.0F, 0.0F);

  EXPECT_LT(light, medium);
  EXPECT_LT(medium, heavy);
  EXPECT_LE(heavy, 1.0F);
}

TEST(WeatherParticleBudgetTest, QualityPresetsScaleTheParticlePool) {
  auto& graphics = Render::GraphicsSettings::instance();

  graphics.set_quality(Render::GraphicsQuality::Low);
  const float low = graphics.weather_budget().particle_scale;
  graphics.set_quality(Render::GraphicsQuality::Medium);
  const float medium = graphics.weather_budget().particle_scale;
  graphics.set_quality(Render::k_default_graphics_quality);
  const float high = graphics.weather_budget().particle_scale;
  graphics.set_quality(Render::GraphicsQuality::Ultra);
  const float ultra = graphics.weather_budget().particle_scale;

  EXPECT_LT(low, medium);
  EXPECT_LT(medium, high);
  EXPECT_LE(high, ultra);
  EXPECT_FLOAT_EQ(ultra, 1.0F);

  EXPECT_LT(density_at(1.0F, low, 0.0F), density_at(1.0F, ultra, 0.0F));

  graphics.set_quality(Render::k_default_graphics_quality);
}

TEST(WeatherParticleBudgetTest, DensityThinsOutAsTheCameraPullsBack) {
  const float close = density_at(1.0F, 1.0F, Render::GL::k_weather_density_near_height);
  const float far = density_at(1.0F, 1.0F, Render::GL::k_weather_density_far_height);
  const float beyond = density_at(1.0F, 1.0F, 1000.0F);

  EXPECT_FLOAT_EQ(close, 1.0F);
  EXPECT_NEAR(far, Render::GL::k_weather_density_far_scale, 1e-5F);
  EXPECT_FLOAT_EQ(beyond, far) << "density must clamp rather than invert";
  EXPECT_GT(far, 0.0F) << "distant weather thins out but never disappears outright";
}

TEST(WeatherParticleBudgetTest, ClearWeatherSubmitsNothing) {
  EXPECT_FLOAT_EQ(density_at(0.0F, 1.0F, 0.0F), 0.0F);
}
