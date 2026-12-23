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
// A basilica lifts its hall a clerestory above the gallery in front of it.
inline constexpr float k_shop_front = 0.30F;
inline constexpr float k_clerestory = 0.62F;
inline constexpr float k_hall_roof_front = k_shop_front + 0.07F;
} // namespace MarketLot

// The fighting platform of a tower: where its deck stands and how far the
// crown reaches from the centre, both in the tower's own measure.
// The Punic temple in mesh units: a shrine and its porch on a stepped podium,
// with the forecourt and the stair before them.
namespace PunicTempleLot {
inline constexpr float k_podium = 0.98F;
inline constexpr float k_roof = 3.82F;
inline constexpr float k_porch_front = -1.77F;
inline constexpr float k_ledge = 0.38F;
// The porch stands lower than the shrine behind it, and an attic rises from
// the shrine's roof.
inline constexpr float k_shrine_front = -0.60F;
inline constexpr float k_porch_top = 3.06F;
inline constexpr float k_porch_half_z = 1.60F;
inline constexpr float k_attic_x = 1.24F;
inline constexpr float k_attic_half_x = 0.88F;
inline constexpr float k_attic_half_z = 0.96F;
inline constexpr float k_attic_top = k_roof + 0.44F;
} // namespace PunicTempleLot

// The Punic barracks in mesh units: a keep on a platform, a donjon standing
// on the keep's roof and a gatehouse before its door.
namespace PunicBarracksLot {
inline constexpr float k_platform_top = 0.22F;
inline constexpr float k_keep_half_x = 1.28F;
inline constexpr float k_keep_rear = -1.42F;
inline constexpr float k_keep_front = 0.58F;
inline constexpr float k_keep_top = 1.95F;
inline constexpr float k_keep_ledge = 0.45F;
inline constexpr float k_donjon_half_x = 0.60F;
inline constexpr float k_donjon_rear = -1.32F;
inline constexpr float k_donjon_front = -0.30F;
inline constexpr float k_donjon_top = 2.78F;
inline constexpr float k_gate_half_x = 0.58F;
inline constexpr float k_gate_front = 1.14F;
inline constexpr float k_gate_top = 2.24F;
} // namespace PunicBarracksLot

// The Punic market square in mesh units: an open paved yard with a range of
// shops along one side.
namespace PunicMarketLot {
inline constexpr float k_yard = 0.138F;
inline constexpr float k_range_front = 0.52F;
inline constexpr float k_range_back = 1.25F;
inline constexpr float k_range_wall = 0.60F;
inline constexpr float k_range_roof = 0.14F + k_range_wall + 0.097F;
} // namespace PunicMarketLot

// A farm in mesh units: open rows inside a low boundary wall, and one
// store standing in a corner of the plot.
namespace FarmLot {
struct Store {
  float x;
  float z;
  float half_x;
  float half_z;
  float top;
};
inline constexpr float k_soil = 0.01F;
inline constexpr float k_boundary = 0.08F;
inline constexpr float k_boundary_top = 0.075F;
inline constexpr Store k_punic{
    .x = 0.50F, .z = 0.68F, .half_x = 0.33F, .half_z = 0.23F, .top = 0.47F};
inline constexpr Store k_roman{
    .x = 0.50F, .z = 0.70F, .half_x = 0.35F, .half_z = 0.24F, .top = 0.50F};
} // namespace FarmLot

// The Roman temple in the units it is authored in, half the mesh's: a cella
// behind a deep columned porch on a podium, all under one gabled roof.
namespace RomanTempleLot {
inline constexpr float k_mesh_scale = 2.0F;
inline constexpr float k_podium = 0.492F;
inline constexpr float k_column_height = 1.52F;
inline constexpr float k_ceiling = k_podium + k_column_height;
inline constexpr float k_eave = k_ceiling + 0.014F + 0.436F;
inline constexpr float k_roof_x = 0.02F;
inline constexpr float k_roof_half_x = 1.215F;
inline constexpr float k_roof_half_z = 0.86F;
inline constexpr float k_roof_rise = 0.40F;
inline constexpr float k_cella_x = 0.52F;
inline constexpr float k_cella_half_x = 0.70F;
} // namespace RomanTempleLot

// The Roman barracks in mesh units: a long range with a veranda before it,
// the taller officers' quarters across one end and a watchtower at the
// other, all on a low platform.
namespace RomanBarracksLot {
inline constexpr float k_platform_top = 0.16F;
inline constexpr float k_range_x0 = -0.62F;
inline constexpr float k_range_x1 = 1.18F;
inline constexpr float k_range_z0 = -1.58F;
inline constexpr float k_range_z1 = 0.30F;
inline constexpr float k_range_wall_top = 1.50F;
inline constexpr float k_range_roof_rise = 0.56F;
inline constexpr float k_range_roof_overhang = 0.12F;
inline constexpr float k_veranda_post_z = 1.06F;
inline constexpr float k_veranda_beam_y = 1.26F;
inline constexpr float k_veranda_eave_z = 1.18F;
inline constexpr float k_quarters_x0 = -1.58F;
inline constexpr float k_quarters_x1 = -0.72F;
inline constexpr float k_quarters_z0 = -1.58F;
inline constexpr float k_quarters_z1 = 0.95F;
inline constexpr float k_quarters_wall_top = 2.12F;
inline constexpr float k_quarters_roof_rise = 0.50F;
inline constexpr float k_quarters_overhang = 0.10F;
inline constexpr float k_tower_x = 1.50F;
inline constexpr float k_tower_z = -1.28F;
inline constexpr float k_tower_half = 0.20F;
inline constexpr float k_tower_deck_y = 2.34F;
inline constexpr float k_tower_eave_y = 2.86F;
} // namespace RomanBarracksLot

// The Roman market square in mesh units: a paved yard with a range of shops
// under a lean-to roof along one side.
namespace RomanMarketLot {
inline constexpr float k_yard = 0.158F;
inline constexpr float k_range_front = 0.50F;
inline constexpr float k_range_back = 1.24F;
inline constexpr float k_wall_top = 0.16F + 0.62F;
inline constexpr float k_roof_low = k_wall_top + 0.08F;
inline constexpr float k_roof_high = k_wall_top + 0.30F;
} // namespace RomanMarketLot

// The four nation buildings stand in world units. Each is open ground with
// a few masses on it: what a man walks between and what he has to climb.
struct YardBlock {
  float x;
  float z;
  float half_x;
  float half_z;
  float top;
  float rise = 0.0F;
};
inline constexpr float k_yard_ground = 0.02F;
// For the drawing to check itself against the lot it is drawn on.
[[nodiscard]] constexpr auto same_measure(float a, float b) noexcept -> bool {
  return a - b < 0.001F && b - a < 0.001F;
}

namespace MercenaryCampLot {
inline constexpr YardBlock k_pavilion{0.0F, -2.45F, 1.55F, 1.05F, 1.55F, 1.0F};
inline constexpr YardBlock k_gallic_tent{-3.05F, -2.55F, 0.95F, 1.0F, 1.0F};
inline constexpr YardBlock k_numidian_tent{3.05F, -2.6F, 0.85F, 1.15F, 0.9F};
inline constexpr YardBlock k_iberian_tent{3.25F, 0.55F, 0.9F, 0.9F, 0.9F};
} // namespace MercenaryCampLot

namespace ElephantStablesLot {
inline constexpr float k_fence = 0.5F;
inline constexpr float k_fence_top = 1.1F;
inline constexpr YardBlock k_hall{0.0F, -3.35F, 5.30F, 1.65F, 3.32F};
inline constexpr YardBlock k_ramp{-4.80F, -0.75F, 0.60F, 0.70F, 1.62F};
inline constexpr YardBlock k_trough{5.0F, 0.55F, 0.30F, 1.45F, 0.56F};
inline constexpr YardBlock k_gate{0.0F, 4.9F, 1.30F, 0.6F, k_yard_ground};
} // namespace ElephantStablesLot

namespace CastraLot {
// The rampart's centre line, its half width and the palisade on it.
inline constexpr float k_half = 3.35F;
inline constexpr float k_rampart_half_width = 0.36F;
inline constexpr float k_palisade_top = 1.45F;
inline constexpr YardBlock k_gate{0.0F, 3.6F, 0.85F, 0.7F, k_yard_ground};
inline constexpr YardBlock k_tower{1.25F, 3.35F, 0.45F, 0.45F, 2.05F};
inline constexpr YardBlock k_praetorium{0.0F, -1.75F, 1.0F, 0.9F, 1.6F};
} // namespace CastraLot

namespace FabricaLot {
inline constexpr YardBlock k_hall{0.0F, -1.725F, 3.4F, 1.175F, 2.05F, 0.90F};
} // namespace FabricaLot

namespace TowerLot {
struct Deck {
  float top;
  float half;
  float parapet;
};
inline constexpr float k_punic_shaft_top = 2.24F;
inline constexpr float k_punic_cornice = 0.26F;
inline constexpr Deck k_punic{.top = k_punic_shaft_top + k_punic_cornice + 0.07F,
                              .half = 0.91F,
                              .parapet = 0.30F};
inline constexpr float k_roman_shaft_top = 2.90F;
inline constexpr float k_roman_crown = 1.04F;
inline constexpr Deck k_roman{
    .top = k_roman_shaft_top + 0.17F, .half = k_roman_crown, .parapet = 0.30F};
// The parapet wall stands this far inside the crown's edge.
inline constexpr float k_parapet_wall = 0.09F;
} // namespace TowerLot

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

// Open-air market stalls on a paved pitch: booths under ridge tents, each with
// its counter to one side. In lot units, as drawn.
namespace StallsLot {
inline constexpr float k_pad_half = 1.30F;
inline constexpr float k_ground = 0.04F;
inline constexpr float k_counter_top = 0.27F;
inline constexpr float k_eave = 0.66F;
inline constexpr float k_ridge = 0.88F;
inline constexpr float k_half_run = 0.44F;
inline constexpr float k_half_depth = 0.32F;

struct Booth {
  float x;
  float z;
  // The counter runs along z and faces along x, or runs along x and faces z.
  bool along_z;
  float front;
};

inline constexpr int k_variant_count = 4;
inline constexpr int k_max_booths = 4;

struct Pitch {
  int booths;
  std::array<Booth, k_max_booths> booth;
};

inline constexpr std::array<Pitch, k_variant_count> k_pitches{{
    // Two rows back to back.
    {4,
     {{{-0.48F, 0.36F, false, 1.0F},
       {0.48F, 0.36F, false, 1.0F},
       {-0.48F, -0.36F, false, -1.0F},
       {0.48F, -0.36F, false, -1.0F}}}},
    // A ring looking outward, its stores in the middle.
    {4,
     {{{0.0F, 0.84F, false, 1.0F},
       {0.0F, -0.84F, false, -1.0F},
       {0.84F, 0.0F, true, 1.0F},
       {-0.84F, 0.0F, true, -1.0F}}}},
    // A row along the back of the pitch, wares spread on the ground before it.
    {3,
     {{{-0.90F, -0.62F, false, 1.0F},
       {0.10F, -0.62F, false, 1.0F},
       {0.80F, 0.30F, true, -1.0F},
       {}}}},
    // Two booths across an aisle.
    {2, {{{-0.78F, 0.0F, true, 1.0F}, {0.78F, 0.0F, true, -1.0F}, {}, {}}}},
}};

[[nodiscard]] inline auto visual_variant(float world_x, float world_z) -> int {
  return static_cast<int>(
      cell_hash(static_cast<std::int32_t>(std::lround(world_x * 2.0F)),
                static_cast<std::int32_t>(std::lround(world_z * 2.0F)),
                0x57A115U) %
      static_cast<std::uint32_t>(k_variant_count));
}
} // namespace StallsLot

// A public fountain: a stepped plinth, a square basin and a pier that carries
// an upper bowl. In lot units, as drawn.
namespace FountainLot {
inline constexpr float k_step_half = 1.34F;
inline constexpr float k_step_top = 0.10F;
inline constexpr float k_basin_half = 1.04F;
inline constexpr float k_basin_rim = 0.10F;
inline constexpr float k_basin_top = 0.38F;
inline constexpr float k_water = 0.31F;
inline constexpr float k_pier_half = 0.19F;
inline constexpr float k_bowl_radius = 0.52F;
inline constexpr float k_bowl_top = 1.04F;
inline constexpr float k_finial_top = 1.50F;
} // namespace FountainLot

[[nodiscard]] inline auto portico_run_variant(std::uint32_t run_seed) -> int {
  return static_cast<int>(run_seed %
                          static_cast<std::uint32_t>(k_portico_walk_variants));
}

} // namespace Game::Visuals::Town
