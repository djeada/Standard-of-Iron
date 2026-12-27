#include "terrain_biome_codec.h"

#include <QJsonObject>
#include <QString>
#include <QVariant>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cstdint>

#include "../map/biome_settings.h"

namespace Engine::Core::TerrainCodec {
namespace {

using Biome = Game::Map::BiomeSettings;

// Store only the historical save subset. Profile projections also contain
// derived or runtime-only settings that must stay untouched on restore.
struct Scalar {
  const char* key;
  float Biome::*member;
};

struct Color {
  const char* key;
  QVector3D Biome::*member;
};

constexpr auto k_colors = std::to_array<Color>({
    {"grassPrimary", &Biome::grass_primary},
    {"grassSecondary", &Biome::grass_secondary},
    {"grassDry", &Biome::grass_dry},
    {"soilColor", &Biome::soil_color},
    {"rockLow", &Biome::rock_low},
    {"rockHigh", &Biome::rock_high},
    {"snowColor", &Biome::snow_color},
});

constexpr auto k_scalars = std::to_array<Scalar>({
    {"patchDensity", &Biome::patch_density},
    {"patchJitter", &Biome::patch_jitter},
    {"backgroundBladeDensity", &Biome::background_blade_density},
    {"bladeHeightMin", &Biome::blade_height_min},
    {"bladeHeightMax", &Biome::blade_height_max},
    {"bladeWidthMin", &Biome::blade_width_min},
    {"bladeWidthMax", &Biome::blade_width_max},
    {"sway_strength", &Biome::sway_strength},
    {"sway_speed", &Biome::sway_speed},
    {"backgroundSwayVariance", &Biome::background_sway_variance},
    {"backgroundScatterRadius", &Biome::background_scatter_radius},
    {"plant_density", &Biome::plant_density},
    {"spawnEdgePadding", &Biome::spawn_edge_padding},
    {"heightNoiseAmplitude", &Biome::height_noise_amplitude},
    {"heightNoiseFrequency", &Biome::height_noise_frequency},
    {"terrainMacroNoiseScale", &Biome::terrain_macro_noise_scale},
    {"terrainDetailNoiseScale", &Biome::terrain_detail_noise_scale},
    {"terrainSoilHeight", &Biome::terrain_soil_height},
    {"terrainSoilSharpness", &Biome::terrain_soil_sharpness},
    {"terrainRockThreshold", &Biome::terrain_rock_threshold},
    {"terrainRockSharpness", &Biome::terrain_rock_sharpness},
    {"terrainAmbientBoost", &Biome::terrain_ambient_boost},
    {"terrainRockDetailStrength", &Biome::terrain_rock_detail_strength},
    {"snowCoverage", &Biome::snow_coverage},
    {"moistureLevel", &Biome::moisture_level},
    {"crackIntensity", &Biome::crack_intensity},
    {"rockExposure", &Biome::rock_exposure},
    {"grassSaturation", &Biome::grass_saturation},
    {"soilRoughness", &Biome::soil_roughness},
});

constexpr std::array k_channels = {'R', 'G', 'B'};

auto channel_key(const Color& color, int channel) -> QString {
  return QString::fromLatin1(color.key) + QLatin1Char(k_channels[channel]);
}

} // namespace

void write_biome(const Biome& biome, QJsonObject& terrain_obj) {
  QJsonObject saved;
  for (const auto& color : k_colors) {
    const auto& value = biome.*color.member;
    for (int channel = 0; channel < static_cast<int>(k_channels.size()); ++channel) {
      saved[channel_key(color, channel)] = value[channel];
    }
  }
  for (const auto& [key, member] : k_scalars) {
    saved[QLatin1String(key)] = biome.*member;
  }
  saved["seed"] = static_cast<qint64>(biome.seed);
  saved["heritage"] = static_cast<int>(biome.heritage);
  terrain_obj["biome"] = saved;
}

void read_biome(const QJsonObject& json, Biome& biome) {
  if (!json.contains("biome")) {
    return;
  }
  const auto saved = json.value("biome").toObject();
  const Biome defaults{};
  for (const auto& color : k_colors) {
    auto& value = biome.*color.member;
    const auto& fallback = defaults.*color.member;
    for (int channel = 0; channel < static_cast<int>(k_channels.size()); ++channel) {
      const auto entry = saved.value(channel_key(color, channel));
      value[channel] = static_cast<float>(entry.toDouble(fallback[channel]));
    }
  }
  for (const auto& [key, member] : k_scalars) {
    const auto value = saved.value(QLatin1String(key));
    biome.*member = static_cast<float>(value.toDouble(defaults.*member));
  }
  const auto seed = saved.value("seed");
  biome.seed = seed.isUndefined()
                   ? defaults.seed
                   : static_cast<std::uint32_t>(seed.toVariant().toULongLong());
  biome.heritage = static_cast<Game::Map::Heritage>(
      std::clamp(saved.value("heritage").toInt(), 0, Game::Map::k_heritage_count - 1));
}

} // namespace Engine::Core::TerrainCodec
