#include <algorithm>
#include <atomic>
#include <gtest/gtest.h>
#include <thread>
#include <vector>

#include "render/frame/graphics_settings.h"
#include "scene/camera.h"

TEST(GraphicsLightingSettingsTest, PresetsScaleDirectionalShadowCost) {
  auto& graphics = Render::GraphicsSettings::instance();

  graphics.set_quality(Render::GraphicsQuality::Low);
  EXPECT_FALSE(graphics.directional_shadows().enabled);
  EXPECT_FALSE(graphics.post_process().bloom);
  EXPECT_FALSE(graphics.post_process().fxaa);

  graphics.set_quality(Render::GraphicsQuality::Medium);
  const auto medium = graphics.directional_shadows();
  EXPECT_TRUE(medium.enabled);
  EXPECT_EQ(medium.cascade_count, 2);
  EXPECT_EQ(medium.resolution, 1024);
  EXPECT_TRUE(graphics.post_process().bloom);
  EXPECT_FALSE(graphics.post_process().godrays);

  graphics.set_quality(Render::GraphicsQuality::High);
  const auto high = graphics.directional_shadows();
  EXPECT_EQ(high.cascade_count, 4);
  EXPECT_EQ(high.resolution, 4096);
  EXPECT_GT(high.distance, medium.distance);
  EXPECT_FALSE(graphics.creature_lod_enabled());
  EXPECT_EQ(graphics.profile().shader_tier, Render::ShaderTier::High);

  graphics.set_quality(Render::GraphicsQuality::Ultra);
  const auto ultra = graphics.directional_shadows();
  EXPECT_EQ(ultra.cascade_count, high.cascade_count);
  EXPECT_EQ(ultra.resolution, high.resolution);
  EXPECT_EQ(graphics.profile().shader_tier, Render::ShaderTier::Ultra);

  EXPECT_GE(graphics.contact_shadow_budget().max_casters, 5000);

  EXPECT_GT(medium.max_rigged_casters_per_cascade, 0);
  EXPECT_GT(high.max_rigged_casters_per_cascade, medium.max_rigged_casters_per_cascade);
  EXPECT_GT(ultra.max_rigged_casters_per_cascade, high.max_rigged_casters_per_cascade);
  EXPECT_LE(ultra.max_rigged_casters_per_cascade, 400)
      << "a crowd must still cap the directional casters on Ultra";

  graphics.set_quality(Render::k_default_graphics_quality);
}

TEST(GraphicsLightingSettingsTest, GenerationTicksOncePerPresetChange) {
  auto& graphics = Render::GraphicsSettings::instance();
  const auto before = graphics.generation();
  graphics.set_quality(Render::GraphicsQuality::Low);
  EXPECT_EQ(graphics.generation(), before + 1U);
  graphics.set_quality(Render::GraphicsQuality::Ultra);
  EXPECT_EQ(graphics.generation(), before + 2U);
  EXPECT_EQ(&graphics.profile(),
            &Render::graphics_profile_for(Render::GraphicsQuality::Ultra));
  graphics.set_quality(Render::k_default_graphics_quality);
}

TEST(GraphicsLightingSettingsTest, APresetChangedWhileItIsAppliedIsNotLost) {
  auto& graphics = Render::GraphicsSettings::instance();
  const auto before = graphics.quality();
  for (int round = 0; round < 200; ++round) {
    graphics.set_quality(Render::GraphicsQuality::Low);
    std::thread player([&] { graphics.set_quality(Render::GraphicsQuality::Ultra); });
    auto applied = graphics.snapshot();
    player.join();
    if (applied.generation != graphics.generation()) {
      applied = graphics.snapshot();
    }
    ASSERT_EQ(applied.profile->shader_tier, Render::ShaderTier::Ultra);
  }
  graphics.set_quality(before);
}

TEST(GraphicsLightingSettingsTest, GroundingReachesTheFullyZoomedOutCamera) {
  auto& graphics = Render::GraphicsSettings::instance();

  for (const auto quality : {Render::GraphicsQuality::Medium,
                             Render::GraphicsQuality::High,
                             Render::GraphicsQuality::Ultra}) {
    graphics.set_quality(quality);
    ASSERT_GT(graphics.contact_shadow_budget().max_casters, 0);
    EXPECT_GE(graphics.shadow_max_distance(),
              Render::GL::CameraDefaults::k_max_rts_distance)
        << "contact shadows are what keep objects planted once the directional "
           "cascades have faded, so their reach has to cover the widest view the "
           "player can pull back to";
  }

  graphics.set_quality(Render::k_default_graphics_quality);
}

TEST(GraphicsLightingSettingsTest, GraphicsQualityToggleIsThreadSafe) {
  auto& graphics = Render::GraphicsSettings::instance();
  const auto original = graphics.quality();

  static_assert(std::atomic<Render::GraphicsQuality>::is_always_lock_free);
  static_assert(std::atomic<const Render::GraphicsProfile*>::is_always_lock_free);

  std::vector<const Render::GraphicsProfile*> known;
  for (std::size_t i = 0; i < Render::k_graphics_quality_count; ++i) {
    known.push_back(
        &Render::graphics_profile_for(static_cast<Render::GraphicsQuality>(i)));
  }

  std::atomic<bool> stop{false};
  std::atomic<int> foreign_profiles{0};
  std::vector<std::thread> readers;
  for (int r = 0; r < 2; ++r) {
    readers.emplace_back([&] {
      while (!stop.load(std::memory_order_acquire)) {
        const auto* seen = &graphics.profile();
        if (std::find(known.begin(), known.end(), seen) == known.end()) {
          foreign_profiles.fetch_add(1);
        }
        (void)graphics.creature_lod().full_distance_scale;
        (void)graphics.quality();
      }
    });
  }
  for (int i = 0; i < 20000; ++i) {
    graphics.set_quality(static_cast<Render::GraphicsQuality>(
        i % static_cast<int>(Render::k_graphics_quality_count)));
  }
  stop.store(true, std::memory_order_release);
  for (auto& reader : readers) {
    reader.join();
  }

  EXPECT_EQ(foreign_profiles.load(), 0);
  graphics.set_quality(Render::GraphicsQuality::Low);
  EXPECT_EQ(graphics.quality(), Render::GraphicsQuality::Low);
  EXPECT_EQ(&graphics.profile(),
            &Render::graphics_profile_for(Render::GraphicsQuality::Low));
  graphics.set_quality(original);
}

TEST(GraphicsLightingSettingsTest, LowScalesSceneForSmallAndLargeScreens) {
  const auto& low = Render::graphics_profile_for(Render::GraphicsQuality::Low);
  const auto& medium = Render::graphics_profile_for(Render::GraphicsQuality::Medium);
  EXPECT_EQ(Render::scaled_render_extent(low.render_scale, 1280, 720),
            (std::array<int, 2>{853, 480}));
  for (int width : {1920, 3840}) {
    EXPECT_EQ(Render::scaled_render_extent(low.render_scale, width, width * 9 / 16),
              (std::array<int, 2>{960, 540}));
  }
  EXPECT_LT(low.grass_density, medium.grass_density);
  EXPECT_LT(low.weather.particle_scale, medium.weather.particle_scale);
  EXPECT_LT(low.contact_shadows.max_casters, medium.contact_shadows.max_casters);
  EXPECT_FALSE(low.post_process.ambient_occlusion);
  EXPECT_FALSE(low.post_process.godrays);
}
