#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

// The same lot always gets the same silhouette. Both collision and the
// renderer choose its storeys, ridge direction and pitch from this model.
namespace Game::Visuals::Town {

[[nodiscard]] inline auto home_placement_seed(float world_x,
                                              float world_z,
                                              std::uint32_t fallback) -> std::uint32_t {
  if (!std::isfinite(world_x) || !std::isfinite(world_z)) {
    return fallback;
  }
  auto const qx = static_cast<std::uint32_t>(
      static_cast<std::int32_t>(std::lround(world_x * 2.0F)));
  auto const qz = static_cast<std::uint32_t>(
      static_cast<std::int32_t>(std::lround(world_z * 2.0F)));
  std::uint32_t seed = (qx * 0x9E3779B1U) ^ (qz * 0x85EBCA77U) ^ 0x27D4EB2FU;
  seed ^= seed >> 13U;
  seed *= 0xC2B2AE3DU;
  seed ^= seed >> 16U;

  constexpr float k_lot_pitch = 5.0F;
  auto const lot_x = static_cast<std::int32_t>(std::floor(world_x / k_lot_pitch));
  auto const lot_z = static_cast<std::int32_t>(std::floor(world_z / k_lot_pitch));
  auto const parity = static_cast<std::uint32_t>(lot_x + lot_z) & 1U;
  return (seed & ~1U) | parity;
}

inline constexpr int k_home_visual_variant_count = 6;

[[nodiscard]] inline auto home_visual_variant(std::uint32_t seed) -> int {
  std::uint32_t const parity = seed & 1U;
  std::uint32_t mixed = seed >> 1U;
  mixed ^= mixed >> 16U;
  mixed *= 0x7FEB352DU;
  mixed ^= mixed >> 15U;
  constexpr std::uint32_t k_per_parity = k_home_visual_variant_count / 2;
  return static_cast<int>(((mixed % k_per_parity) * 2U) + parity);
}

struct RomanHomeTraits {
  enum class Roof : std::uint8_t {
    GableZ,
    GableX,
    Compluvium
  };
  Roof roof{Roof::GableZ};
  float pitch{0.40F};
  float wall_height{1.0F};
  bool porch_roof{false};
  bool back_lean_to{false};
  bool upper_windows{false};
};

[[nodiscard]] constexpr auto roman_home_traits(int variant) -> RomanHomeTraits {
  using Roof = RomanHomeTraits::Roof;
  switch (variant) {
  case 1:
    return {.roof = Roof::GableX, .pitch = 0.28F};
  case 2:
    return {.roof = Roof::Compluvium, .pitch = 0.22F};
  case 3:
    return {.roof = Roof::GableX,
            .pitch = 0.24F,
            .wall_height = 1.12F,
            .porch_roof = true,
            .upper_windows = true};
  case 4:
    return {.roof = Roof::GableZ, .pitch = 0.34F, .back_lean_to = true};
  case 5:
    return {.roof = Roof::GableX,
            .pitch = 0.33F,
            .wall_height = 1.05F,
            .porch_roof = true,
            .back_lean_to = true};
  default:
    return {.roof = Roof::GableZ, .pitch = 0.40F};
  }
}

[[nodiscard]] constexpr auto terrace_wall_height(int variant) -> float {
  switch (variant) {
  case 3:
    return 1.0F;
  case 5:
    return 0.98F;
  default:
    return 0.90F;
  }
}

namespace TenementLot {
inline constexpr float k_half_width = 1.192F;
inline constexpr float k_front = 1.08F;
inline constexpr float k_rear = -1.20F;
inline constexpr float k_wall = 0.08F;
inline constexpr float k_pavement_reach = 1.50F;
inline constexpr float k_pavement_top = 0.035F;
inline constexpr float k_ground_storey = 1.00F;
inline constexpr float k_upper_storey = 0.72F;
} // namespace TenementLot

enum class TenementGround : std::uint8_t {
  Shop,
  Door,
  Passage
};

enum class TenementRoof : std::uint8_t {
  Gable,
  Terrace
};

struct TenementTraits {
  int storeys{2};
  TenementGround ground{TenementGround::Shop};
  TenementRoof roof{TenementRoof::Gable};

  int balcony_storey{0};
  float roof_rise{0.44F};
};

inline constexpr int k_tenement_variant_count = 8;

inline constexpr std::array<TenementTraits, k_tenement_variant_count> k_tenement_traits{
    {
        {.storeys = 2, .ground = TenementGround::Shop, .roof_rise = 0.42F},
        {.storeys = 2, .ground = TenementGround::Door, .roof_rise = 0.46F},
        {.storeys = 2,
         .ground = TenementGround::Passage,
         .roof = TenementRoof::Terrace},
        {.storeys = 3,
         .ground = TenementGround::Shop,
         .balcony_storey = 1,
         .roof_rise = 0.44F},
        {.storeys = 3, .ground = TenementGround::Door, .roof_rise = 0.40F},
        {.storeys = 3,
         .ground = TenementGround::Shop,
         .roof = TenementRoof::Terrace,
         .balcony_storey = 2},
        {.storeys = 4,
         .ground = TenementGround::Shop,
         .balcony_storey = 1,
         .roof_rise = 0.46F},
        {.storeys = 4,
         .ground = TenementGround::Passage,
         .balcony_storey = 2,
         .roof_rise = 0.42F},
    }};

[[nodiscard]] constexpr auto tenement_traits(int variant) -> const TenementTraits& {
  return k_tenement_traits[static_cast<std::size_t>(
      variant < 0 || variant >= k_tenement_variant_count ? 0 : variant)];
}

[[nodiscard]] constexpr auto tenement_wall_top(const TenementTraits& traits) -> float {
  return TenementLot::k_pavement_top + TenementLot::k_ground_storey +
         (static_cast<float>(traits.storeys - 1) * TenementLot::k_upper_storey);
}

[[nodiscard]] inline auto mix_lot(std::uint32_t value) -> std::uint32_t {
  value ^= value >> 16U;
  value *= 0x7FEB352DU;
  value ^= value >> 15U;
  value *= 0x846CA68BU;
  value ^= value >> 16U;
  return value;
}

[[nodiscard]] inline auto
cell_hash(std::int32_t x, std::int32_t z, std::uint32_t salt) -> std::uint32_t {
  return mix_lot((static_cast<std::uint32_t>(x) * 0x9E3779B1U) ^
                 (static_cast<std::uint32_t>(z) * 0x85EBCA77U) ^ salt);
}

[[nodiscard]] inline auto lot_fraction(std::uint32_t hash) -> float {
  return static_cast<float>(hash & 0xFFFFU) / 65535.0F;
}

[[nodiscard]] inline auto tenement_visual_variant(float world_x, float world_z) -> int {
  if (!std::isfinite(world_x) || !std::isfinite(world_z)) {
    return 0;
  }

  constexpr float k_height_cell = 15.0F;
  const auto cell_x = static_cast<std::int32_t>(std::floor(world_x / k_height_cell));
  const auto cell_z = static_cast<std::int32_t>(std::floor(world_z / k_height_cell));
  const float district = lot_fraction(cell_hash(cell_x, cell_z, 0x51ED270BU));
  int storeys = district < 0.30F ? 2 : (district < 0.82F ? 3 : 4);

  const auto lot_x = static_cast<std::int32_t>(std::lround(world_x * 2.0F));
  const auto lot_z = static_cast<std::int32_t>(std::lround(world_z * 2.0F));
  const std::uint32_t lot = cell_hash(lot_x, lot_z, 0x2545F491U);
  const float stray = lot_fraction(lot);
  if (stray < 0.16F) {
    --storeys;
  } else if (stray > 0.86F) {
    ++storeys;
  }
  storeys = storeys < 2 ? 2 : (storeys > 4 ? 4 : storeys);

  std::array<int, k_tenement_variant_count> matching{};
  int count = 0;
  for (int variant = 0; variant < k_tenement_variant_count; ++variant) {
    if (k_tenement_traits[static_cast<std::size_t>(variant)].storeys == storeys) {
      matching[static_cast<std::size_t>(count++)] = variant;
    }
  }
  if (count == 0) {
    return 0;
  }
  return matching[static_cast<std::size_t>((lot >> 16U) %
                                           static_cast<std::uint32_t>(count))];
}

namespace MarketLot {
inline constexpr float k_half = 1.405F;
inline constexpr float k_roof_rear = -k_half - 0.03F;
inline constexpr float k_quay = 0.10F;
inline constexpr float k_shed_front = -0.18F;
inline constexpr float k_shed_height = 0.92F;
inline constexpr float k_shed_roof_front = k_shed_front + 0.10F;
inline constexpr float k_shed_rise = 0.30F;

inline constexpr float k_floor = 0.08F;
inline constexpr float k_column_z = 1.14F;
inline constexpr float k_column_height = 0.88F;
inline constexpr float k_entablature = 0.16F;
inline constexpr float k_gallery_height = 0.62F;
inline constexpr float k_first_top = k_floor + k_column_height + k_entablature;
inline constexpr float k_gallery_top = k_first_top + k_gallery_height + 0.10F;
inline constexpr float k_portico_roof_front = k_column_z + 0.16F;
inline constexpr float k_portico_rise = 0.40F;
} // namespace MarketLot

inline constexpr int k_portico_walk_variants = 3;

[[nodiscard]] inline auto lot_run_seed(float world_x,
                                       float world_z,
                                       float front_x,
                                       float front_z) -> std::uint32_t {
  const float length = std::hypot(front_x, front_z);
  if (!std::isfinite(world_x) || !std::isfinite(world_z) || !(length > 1.0e-4F)) {
    return 0U;
  }

  constexpr float k_line_quantum = 0.83F;
  constexpr float k_degrees = 57.2957795F;
  const float across = ((world_x * front_x) + (world_z * front_z)) / length;
  const auto line = static_cast<std::int32_t>(std::lround(across / k_line_quantum));
  const auto facing =
      static_cast<std::int32_t>(std::lround(std::atan2(front_x, front_z) * k_degrees));
  return cell_hash(line, facing, 0x6A09E667U);
}

[[nodiscard]] inline auto portico_run_variant(std::uint32_t run_seed) -> int {
  return static_cast<int>(run_seed %
                          static_cast<std::uint32_t>(k_portico_walk_variants));
}

} // namespace Game::Visuals::Town
