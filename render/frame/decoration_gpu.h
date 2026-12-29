#pragma once

#include <QVector3D>
#include <QVector4D>

#include <cstddef>
#include <cstdint>

namespace Render::GL {

struct GrassInstanceGpu {
  QVector4D pos_height{0.0F, 0.0F, 0.0F, 0.0F};
  QVector4D color_width{0.0F, 0.0F, 0.0F, 0.0F};
  QVector4D sway_params{0.0F, 0.0F, 0.0F, 0.0F};
};

struct GrassBatchParams {
  static constexpr float k_default_soil_color_r = 0.28F;
  static constexpr float k_default_soil_color_g = 0.24F;
  static constexpr float k_default_soil_color_b = 0.18F;
  static constexpr float k_default_wind_strength = 0.25F;
  static constexpr float k_default_light_dir_x = 0.35F;
  static constexpr float k_default_light_dir_y = 0.8F;
  static constexpr float k_default_light_dir_z = 0.45F;
  static constexpr float k_default_wind_speed = 1.4F;

  static auto default_soil_color() -> QVector3D {
    return {k_default_soil_color_r, k_default_soil_color_g, k_default_soil_color_b};
  }
  static auto default_light_direction() -> QVector3D {
    return {k_default_light_dir_x, k_default_light_dir_y, k_default_light_dir_z};
  }

  QVector3D soil_color = default_soil_color();
  float wind_strength{k_default_wind_strength};
  QVector3D light_direction = default_light_direction();
  float wind_speed{k_default_wind_speed};
  float time{0.0F};

  float ambient_boost{1.0F};
  float pad1{0.0F};
  float pad2{0.0F};

  friend auto operator==(const GrassBatchParams&,
                         const GrassBatchParams&) -> bool = default;
};

struct StoneInstanceGpu {
  QVector4D pos_scale;
  QVector4D color_rot;
  QVector4D ground_fit{0.0F, 0.0F, 0.0F, 0.0F};
};

struct StoneBatchParams {
  static constexpr float k_default_light_dir_x = 0.35F;
  static constexpr float k_default_light_dir_y = 0.8F;
  static constexpr float k_default_light_dir_z = 0.45F;

  static auto default_light_direction() -> QVector3D {
    return {k_default_light_dir_x, k_default_light_dir_y, k_default_light_dir_z};
  }

  QVector3D light_direction = default_light_direction();
  float time = 0.0F;

  friend auto operator==(const StoneBatchParams&,
                         const StoneBatchParams&) -> bool = default;
};

struct PlantInstanceGpu {
  QVector4D pos_scale;
  QVector4D color_sway;
  QVector4D type_params;

  // Every kind of plant has a model of its own.
  [[nodiscard]] auto variant() const -> std::uint8_t {
    return static_cast<std::uint8_t>(type_params.x());
  }
};

struct TreeInstanceGpu {
  QVector4D pos_scale;
  QVector4D color_sway;
  QVector4D rotation;
};

static_assert(sizeof(PlantInstanceGpu) == sizeof(TreeInstanceGpu) &&
                  offsetof(PlantInstanceGpu, pos_scale) ==
                      offsetof(TreeInstanceGpu, pos_scale) &&
                  offsetof(PlantInstanceGpu, color_sway) ==
                      offsetof(TreeInstanceGpu, color_sway) &&
                  offsetof(PlantInstanceGpu, type_params) ==
                      offsetof(TreeInstanceGpu, rotation),
              "the shared foliage draw path assumes one instance layout");

struct FoliageBatchParams {
  static constexpr float k_default_light_dir_x = 0.35F;
  static constexpr float k_default_light_dir_y = 0.8F;
  static constexpr float k_default_light_dir_z = 0.45F;
  static constexpr float k_default_wind_strength = 0.3F;
  static constexpr float k_default_wind_speed = 0.5F;

  static auto default_light_direction() -> QVector3D {
    return {k_default_light_dir_x, k_default_light_dir_y, k_default_light_dir_z};
  }

  QVector3D light_direction = default_light_direction();
  float time = 0.0F;
  float wind_strength = k_default_wind_strength;
  float wind_speed = k_default_wind_speed;
  float snow_coverage = 0.0F;

  friend auto operator==(const FoliageBatchParams&,
                         const FoliageBatchParams&) -> bool = default;
};

struct FireCampInstanceGpu {
  QVector4D pos_intensity;
  QVector4D radius_phase;
  QVector4D ground;
};

struct FireCampBatchParams {
  static constexpr float k_default_flicker_speed = 5.0F;
  static constexpr float k_default_flicker_amount = 0.02F;
  static constexpr float k_default_glow_strength = 1.25F;

  float time = 0.0F;
  float flicker_speed = k_default_flicker_speed;
  float flicker_amount = k_default_flicker_amount;
  float glow_strength = k_default_glow_strength;

  friend auto operator==(const FireCampBatchParams&,
                         const FireCampBatchParams&) -> bool = default;
};

struct PropInstanceGpu {
  QVector4D pos_scale;
  QVector4D color_rot;
};

struct PropBatchParams {
  static constexpr float k_default_light_dir_x = 0.35F;
  static constexpr float k_default_light_dir_y = 0.8F;
  static constexpr float k_default_light_dir_z = 0.45F;

  static auto default_light_direction() -> QVector3D {
    return {k_default_light_dir_x, k_default_light_dir_y, k_default_light_dir_z};
  }

  QVector3D light_direction = default_light_direction();
  float time = 0.0F;

  float magic_strength = -1.0F;
  bool use_corruption_mask = false;

  friend auto operator==(const PropBatchParams&,
                         const PropBatchParams&) -> bool = default;
};

} // namespace Render::GL
