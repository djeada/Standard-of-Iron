#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Game::Map {

struct MountainNoiseSettings {
  std::uint32_t seed = 1337U;
  float frequency = 0.07F;
  int octaves = 4;
};

inline auto clamp_noise_octaves(int octaves) -> int {
  return std::clamp(octaves, 1, 8);
}

inline auto hash_noise_coords(int x, int z, std::uint32_t seed) -> std::uint32_t {
  const std::uint32_t ux = static_cast<std::uint32_t>(x) * 73856093U;
  const std::uint32_t uz = static_cast<std::uint32_t>(z) * 19349663U;
  return ux ^ uz ^ (seed * 83492791U + 0x9e3779b9U);
}

inline auto hash_to_unit_float(std::uint32_t h) -> float {
  h ^= h >> 17;
  h *= 0xed5ad4bbU;
  h ^= h >> 11;
  h *= 0xac4c1b51U;
  h ^= h >> 15;
  h *= 0x31848babU;
  h ^= h >> 14;
  return static_cast<float>(h & 0x00FFFFFFU) / static_cast<float>(0x01000000U);
}

template <typename Fade>
inline auto
lattice_noise(float x, float z, std::uint32_t seed, const Fade& fade) -> float {
  const int ix = static_cast<int>(std::floor(x));
  const int iz = static_cast<int>(std::floor(z));
  const auto corner = [&](int dx, int dz) {
    return hash_to_unit_float(hash_noise_coords(ix + dx, iz + dz, seed));
  };
  const float tx = fade(x - static_cast<float>(ix));
  const float tz = fade(z - static_cast<float>(iz));
  const float near_row = corner(0, 0) * (1.0F - tx) + corner(1, 0) * tx;
  const float far_row = corner(0, 1) * (1.0F - tx) + corner(1, 1) * tx;
  return near_row * (1.0F - tz) + far_row * tz;
}

inline auto value_noise(float x, float z, std::uint32_t seed) -> float {
  return lattice_noise(x, z, seed, [](float t) { return t * t * (3.0F - 2.0F * t); });
}

// Smooth to the second derivative, for ground whose curvature is lit directly.
inline auto quintic_value_noise(float x, float z, std::uint32_t seed) -> float {
  return lattice_noise(
      x, z, seed, [](float t) { return t * t * t * (t * (t * 6.0F - 15.0F) + 10.0F); });
}

inline auto fbm_noise(float x, float z, std::uint32_t seed, int octaves) -> float {
  float sum = 0.0F;
  float amplitude = 1.0F;
  float frequency = 1.0F;
  float normalization = 0.0F;

  for (int i = 0; i < clamp_noise_octaves(octaves); ++i) {
    sum += value_noise(x * frequency, z * frequency, seed + i * 97U) * amplitude;
    normalization += amplitude;
    amplitude *= 0.5F;
    frequency *= 2.0F;
  }

  return normalization > 0.0F ? (sum / normalization) : 0.0F;
}

inline auto sample_mountain_region(float world_x,
                                   float world_z,
                                   const MountainNoiseSettings& settings) -> float {
  const float frequency = std::clamp(settings.frequency, 0.01F, 2.0F);
  const int octaves = clamp_noise_octaves(settings.octaves);
  const float primary =
      fbm_noise(world_x * frequency, world_z * frequency, settings.seed, octaves);
  const float detail = fbm_noise(world_x * frequency * 2.4F,
                                 world_z * frequency * 2.4F,
                                 settings.seed + 31U,
                                 std::max(1, octaves - 1));
  const float ridge = 1.0F - std::abs(primary * 2.0F - 1.0F);
  return std::clamp(primary * 0.62F + detail * 0.23F + ridge * 0.15F, 0.0F, 1.0F);
}

} // namespace Game::Map
