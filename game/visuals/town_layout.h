#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

// The same lot always gets the same silhouette. Both collision and the
// renderer choose its storeys, ridge direction and pitch from this model.
namespace Game::Visuals::Town {

// Something solid on open ground or on a flat roof, square to what it stands on:
// its middle, half its size and how high it is. `rise` is a gable above that.
struct Block {
  float x{0.0F};
  float z{0.0F};
  float half_x{0.0F};
  float half_z{0.0F};
  float top{0.0F};
  float rise{0.0F};
};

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

namespace RomanHomeLot {
inline constexpr float k_eaves = 1.02F;
inline constexpr float k_tiles = 0.03F;
inline constexpr float k_floor = 0.16F;
inline constexpr float k_court = 0.42F;
inline constexpr float k_atrium_bed = 0.069F;
inline constexpr float k_atrium_fall = 0.225F;
inline constexpr float k_pergola = 1.135F;

// Each wing has its own eaves and pitch. The block reaches to the edge of
// the tiles, so a change of storey is in the same place for feet and eyes.
struct Wing {
  Block roof;
  bool along_z{false};
};
} // namespace RomanHomeLot

struct RomanHomeTraits {
  enum class Roof : std::uint8_t {
    GableZ,
    GableX,
    Compluvium,
    Loft,
    Garden,
    Gallery
  };
  Roof roof;
  float wall_top;
  std::array<RomanHomeLot::Wing, 4> wings{};
};

[[nodiscard]] constexpr auto roman_home_traits(int variant) -> RomanHomeTraits {
  using Roof = RomanHomeTraits::Roof;
  using Wing = RomanHomeLot::Wing;
  using RomanHomeLot::k_eaves;
  switch (variant) {
  case 1:
    // A broad workshop with a single span over the house and its shop.
    return {Roof::GableX, 1.25F, {Wing{{0, 0, k_eaves, k_eaves, 1.25F, 0.33F}}}};
  case 2:
    // All four slopes drain inwards. The centre is open down to the pool.
    return {Roof::Compluvium, 1.36F - RomanHomeLot::k_atrium_bed};
  case 3:
    // An upper room on one side of the plot, a drying roof beside it.
    return {Roof::Loft,
            1.08F,
            {Wing{{-0.64F, 0, 0.38F, k_eaves, 1.77F, 0.175F}, true},
             Wing{{0.38F, -0.37F, 0.64F, 0.65F, 1.08F, 0.255F}},
             Wing{{0.38F, 0.65F, 0.64F, 0.37F, 1.08F}}}};
  case 4:
    // The two ranges flank a planted court, with a pergola at its gate.
    return {Roof::Garden,
            1.05F,
            {Wing{{-0.72F, 0, 0.30F, k_eaves, 1.05F, 0.15F}, true},
             Wing{{0.72F, 0, 0.30F, k_eaves, 1.05F, 0.15F}, true},
             Wing{{0, -0.72F, 0.42F, 0.30F, 1.26F, 0.155F}},
             Wing{{0, 0.72F, 0.42F, 0.30F, RomanHomeLot::k_pergola}}}};
  case 5:
    // The street gallery is a whole storey above the kitchen behind it.
    return {Roof::Gallery,
            1.12F,
            {Wing{{0, 0.56F, k_eaves, 0.46F, 1.73F, 0.205F}},
             Wing{{0, -0.46F, k_eaves, 0.56F, 1.12F, 0.245F}}}};
  default:
    // A tall central hall with light above the lower rooms on either side.
    return {Roof::GableZ,
            1.065F,
            {Wing{{0, 0, 0.50F, k_eaves, 1.425F, 0.18F}, true},
             Wing{{-0.76F, 0, 0.26F, k_eaves, 1.065F, 0.11F}, true},
             Wing{{0.76F, 0, 0.26F, k_eaves, 1.065F, 0.11F}, true}}};
  }
}

// The flat roof of a Punic house in mesh units, from the middle of the house and
// up from its deck.
namespace TerraceLot {
inline constexpr float k_walls = 1.02F;
inline constexpr float k_deck_line = 0.29F;
inline constexpr float k_parapet = 0.206F;
inline constexpr float k_parapet_width = 0.125F;
inline constexpr Block k_stair_head{0.48F, -0.46F, 0.27F, 0.27F, 0.385F};
inline constexpr Block k_upper_room{-0.40F, -0.48F, 0.38F, 0.33F, 0.605F};
inline constexpr Block k_cistern{0.66F, 0.10F, 0.165F, 0.165F, 0.225F};
// A lattice lies over the light well, or somebody would be down it within the week.
inline constexpr Block k_light_well{-0.26F, -0.35F, 0.36F, 0.27F, 0.040F};

inline constexpr float k_shade_x = -0.35F;
inline constexpr float k_awning_half_x = 0.40F;
inline constexpr float k_awning_top = 0.357F;
inline constexpr float k_pergola_half_x = 0.43F;
inline constexpr float k_pergola_top = 0.485F;
} // namespace TerraceLot

struct TerraceTraits {
  enum class Feature : std::uint8_t {
    None,
    UpperRoom,
    Cistern,
    LightWell
  };
  float wall_height{0.90F};
  // The awning or the pergola to sit under: its middle and half its depth.
  float shade_z{-0.08F};
  float shade_half_z{0.43F};
  bool pergola{false};
  Feature feature{Feature::None};

  [[nodiscard]] constexpr auto shade() const -> Block {
    return {.x = TerraceLot::k_shade_x,
            .z = shade_z,
            .half_x =
                pergola ? TerraceLot::k_pergola_half_x : TerraceLot::k_awning_half_x,
            .half_z = shade_half_z,
            .top = pergola ? TerraceLot::k_pergola_top : TerraceLot::k_awning_top};
  }
  [[nodiscard]] constexpr auto feature_block() const -> Block {
    switch (feature) {
    case Feature::UpperRoom:
      return TerraceLot::k_upper_room;
    case Feature::Cistern:
      return TerraceLot::k_cistern;
    case Feature::LightWell:
      return TerraceLot::k_light_well;
    default:
      return {};
    }
  }
};

[[nodiscard]] constexpr auto terrace_traits(int variant) -> TerraceTraits {
  using Feature = TerraceTraits::Feature;
  switch (variant) {
  case 1:
    return {.shade_half_z = 0.46F, .pergola = true};
  case 2:
    return {.shade_z = 0.17F, .shade_half_z = 0.18F, .feature = Feature::UpperRoom};
  case 3:
    return {.wall_height = 1.0F,
            .shade_z = 0.04F,
            .shade_half_z = 0.31F,
            .feature = Feature::Cistern};
  case 4:
    return {.shade_z = 0.21F, .shade_half_z = 0.21F, .feature = Feature::LightWell};
  case 5:
    return {.wall_height = 0.98F, .shade_z = 0.02F, .shade_half_z = 0.33F};
  default:
    return {};
  }
}

namespace TenementLot {
inline constexpr float k_half_width = 1.192F;
inline constexpr float k_front = 1.08F;
inline constexpr float k_rear = -1.20F;
inline constexpr float k_mid_z = (k_front + k_rear) * 0.5F;
inline constexpr float k_half_depth = (k_front - k_rear) * 0.5F;

inline constexpr float k_wall = 0.08F;
inline constexpr float k_pavement_reach = 1.50F;
inline constexpr float k_pavement_top = 0.035F;
inline constexpr float k_ground_storey = 1.00F;
inline constexpr float k_upper_storey = 0.72F;

// Its flat roof, up from the deck: a parapet all round and, on a terrace, a room and a
// shade. The other Punic roofs carry a vaulted chamber.
inline constexpr float k_deck_line = 0.022F;
inline constexpr float k_parapet_width = 0.07F;
inline constexpr float k_parapet = 0.18F;
inline constexpr Block k_roof_room{-0.67F, k_rear + 0.435F, 0.39F, 0.385F, 0.53F};
inline constexpr Block k_roof_shade{
    0.52F, (k_mid_z + k_front - 0.10F) * 0.5F, 0.54F, 0.50F, 0.372F};
// It lies along one half of the back, so that two neighbours need not look alike.
[[nodiscard]] constexpr auto roof_vault(int variant) -> Block {
  return {
      variant % 2 == 0 ? -0.50F : 0.50F, k_rear + 0.44F, 0.56F, 0.33F, 0.27F, 0.13F};
}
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

  // Never the one over a shop, whose cloth hangs there.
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
         .balcony_storey = 2,
         .roof_rise = 0.44F},
        {.storeys = 3, .ground = TenementGround::Door, .roof_rise = 0.40F},
        {.storeys = 3,
         .ground = TenementGround::Shop,
         .roof = TenementRoof::Terrace,
         .balcony_storey = 2},
        {.storeys = 4,
         .ground = TenementGround::Shop,
         .balcony_storey = 2,
         .roof_rise = 0.46F},
        {.storeys = 4,
         .ground = TenementGround::Passage,
         .balcony_storey = 1,
         .roof_rise = 0.42F},
    }};

[[nodiscard]] constexpr auto tenement_traits(int variant) -> const TenementTraits& {
  return k_tenement_traits[static_cast<std::size_t>(
      variant < 0 || variant >= k_tenement_variant_count ? 0 : variant)];
}

// Where the floor of a storey lies. The one above the last is the top of the walls.
[[nodiscard]] constexpr auto tenement_floor(int storey) -> float {
  return TenementLot::k_pavement_top +
         (storey > 0 ? TenementLot::k_ground_storey + (static_cast<float>(storey - 1) *
                                                       TenementLot::k_upper_storey)
                     : 0.0F);
}

[[nodiscard]] constexpr auto tenement_wall_top(const TenementTraits& traits) -> float {
  return tenement_floor(traits.storeys);
}

// A slanted cover fixed to a wall: from where to where it runs along it, how high it
// is at the wall and at its edge, and how far out that edge is.
struct Canopy {
  float x0{0.0F};
  float x1{0.0F};
  float wall_y{0.0F};
  float edge_y{0.0F};
  float reach{0.0F};
};

// The cloth over a shop.
[[nodiscard]] constexpr auto shop_awning(int variant, bool punic) -> Canopy {
  constexpr std::array<float, k_tenement_variant_count> k_punic_lift{
      0.0F, 0.09F, -0.015F, 0.13F, 0.04F, -0.01F, 0.11F, 0.06F};
  constexpr std::array<float, k_tenement_variant_count> k_punic_reach{
      0.38F, 0.52F, 0.30F, 0.46F, 0.42F, 0.28F, 0.50F, 0.34F};
  constexpr std::array<float, k_tenement_variant_count> k_roman_lift{
      0.0F, 0.08F, -0.04F, 0.12F, 0.03F, -0.02F, 0.10F, 0.05F};
  constexpr std::array<float, k_tenement_variant_count> k_roman_reach{
      0.40F, 0.54F, 0.32F, 0.48F, 0.44F, 0.30F, 0.52F, 0.36F};
  constexpr float p = TenementLot::k_pavement_top;
  auto const look = static_cast<std::size_t>(variant % k_tenement_variant_count);
  if (punic) {
    float const lift = k_punic_lift[look];
    return {.x0 = -1.02F,
            .x1 = 0.18F,
            .wall_y = p + 0.92F + lift,
            .edge_y = p + 0.76F + (lift * 0.8F),
            .reach = k_punic_reach[look]};
  }
  float const lift = k_roman_lift[look];
  return {.x0 = -1.06F,
          .x1 = 0.34F,
          .wall_y = p + 0.95F + lift,
          .edge_y = p + 0.75F + (lift * 0.8F),
          .reach = k_roman_reach[look]};
}

// A barred bay or a railed balcony: how far it goes to either side of the middle,
// from where to where over the floor of its storey, and how far out.
struct StreetBalcony {
  float half_x{0.0F};
  float below{0.0F};
  float above{0.0F};
  float reach{0.0F};
};
inline constexpr StreetBalcony k_punic_bay{
    .half_x = 0.32F, .below = 0.11F, .above = 0.65F, .reach = 0.22F};
inline constexpr StreetBalcony k_roman_balcony{
    .half_x = 0.93F, .below = -0.058F, .above = 0.31F, .reach = 0.29F};

[[nodiscard]] constexpr auto mix_lot(std::uint32_t value) -> std::uint32_t {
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

[[nodiscard]] constexpr auto lot_fraction(std::uint32_t hash) -> float {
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
inline constexpr std::array k_columns{-0.94F, 0.0F, 0.94F};
inline constexpr float k_column_radius = 0.056F;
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
// The keeper stands on the walk before his right-hand door.
inline constexpr float k_keeper_x = 0.62F;
inline constexpr float k_keeper_z = k_shop_front + 0.16F;
inline constexpr float k_clerestory = 0.62F;
inline constexpr float k_hall_roof_front = k_shop_front + 0.07F;
} // namespace MarketLot

namespace DockLot {
inline constexpr Block k_fire_stand{
    -1.24F, 1.14F, 0.095F, 0.095F, MarketLot::k_quay + 0.575F};
inline constexpr Block k_bollard{
    0.80F, MarketLot::k_half - 0.20F, 0.07F, 0.07F, MarketLot::k_quay + 0.16F};
inline constexpr Block k_mast{1.06F, 0.86F, 0.035F, 0.035F, MarketLot::k_quay + 1.36F};
inline constexpr Block k_net_rack{
    0.08F, 1.10F, 0.38F, 0.016F, MarketLot::k_quay + 0.50F};
} // namespace DockLot

// The square is authored facing +z, then turned to face -x.
namespace MarketSquareLot {
inline constexpr Block k_booth{0.86F, 0.42F, 0.28F, 0.42F, 0.70F, 0.20F};
inline constexpr Block k_pillar{0.50F, 1.14F, 0.105F, 0.105F, 0.82F, 0.10F};
inline constexpr float k_well_z = 0.30F;
inline constexpr float k_well_radius = 0.215F;
inline constexpr float k_rim_height = 0.165F;
inline constexpr float k_beam = 0.62F;
} // namespace MarketSquareLot

// Both temples have the same six treads in the frame used by the sculptor.
namespace TempleStair {
inline constexpr float k_mesh_scale = 2.0F;
inline constexpr int k_count = 6;
inline constexpr float k_first = -1.70F;
inline constexpr float k_run = 0.078F;
inline constexpr float k_rise = 0.082F;
inline constexpr float k_nosing = 0.043F;
inline constexpr float k_roman_half = 0.805F;
inline constexpr float k_punic_half = 0.665F;
} // namespace TempleStair

// The Punic temple in mesh units: a shrine and its porch on a stepped podium,
// with the forecourt and the stair before them.
namespace PunicTempleLot {
inline constexpr float k_pillar_x = -1.16F;
inline constexpr float k_pillar_z = 0.62F;
inline constexpr float k_pillar_height = 1.86F;
inline constexpr float k_podium = 0.98F;
inline constexpr float k_roof = 3.82F;
inline constexpr float k_porch_front = -1.77F;
inline constexpr float k_ledge = 0.38F;
// The porch stands lower than the shrine behind it, and an attic rises from
// the shrine's roof.
inline constexpr float k_shrine_front = -0.60F;
inline constexpr float k_porch_top = 3.06F;
inline constexpr float k_porch_half_z = 1.36F;
// A wall closes the porch on either side and stands higher than its roof.
inline constexpr float k_side_wall_z = 1.60F;
inline constexpr float k_side_wall_half_z = 0.24F;
inline constexpr float k_side_wall_top = 3.34F;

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
// Its middle line, and the gap the cart goes through on the side of +x.
inline constexpr float k_edge = 0.94F;
inline constexpr float k_gap_from = 0.18F;
inline constexpr float k_gap_to = 0.44F;
inline constexpr Store k_punic{
    .x = 0.50F, .z = 0.68F, .half_x = 0.33F, .half_z = 0.23F, .top = 0.47F};
inline constexpr Store k_roman{
    .x = 0.50F, .z = 0.70F, .half_x = 0.35F, .half_z = 0.24F, .top = 0.50F};
} // namespace FarmLot

// The Roman temple in the units it is authored in, half the mesh's: a cella
// behind a deep columned porch on a podium, all under one gabled roof.
namespace RomanTempleLot {
inline constexpr float k_mesh_scale = TempleStair::k_mesh_scale;
inline constexpr std::array k_porch_x{-1.10F, -0.56F};
inline constexpr std::array k_porch_z{-0.76F, -0.26F, 0.26F, 0.76F};
inline constexpr float k_column_half = 0.128F;
inline constexpr float k_pole_x = -1.33F;
inline constexpr float k_pole_z = 0.60F;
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

// The stock yard is drawn in world metres, independent of the scale of the hall.
namespace StockYardLot {
inline constexpr float k_center_x = 5.20F;
inline constexpr float k_center_z = 0.0F;
inline constexpr float k_half_width = 1.45F;
inline constexpr float k_half_depth = 2.10F;
inline constexpr float k_floor = 0.07F;
inline constexpr float k_wall_half = 0.11F;
inline constexpr float k_rear_x = k_center_x - k_half_width + k_wall_half;
inline constexpr float k_side_z = k_half_depth - k_wall_half - 0.02F;
inline constexpr float k_open_x = k_center_x + k_half_width - 0.17F;
inline constexpr float k_part_z = 0.66F;
inline constexpr float k_part_half = 0.085F;
inline constexpr float k_part_end = k_center_x + 0.02F;

template <typename Wall, typename Pillar>
void for_each_boundary(Wall&& wall, Pillar&& pillar) {
  constexpr float k_wall_top = 0.62F;
  constexpr float k_part_top = 0.44F;
  wall(2,
       k_rear_x,
       k_center_z - k_side_z,
       k_center_z + k_side_z,
       k_wall_half,
       k_wall_top);
  for (const float side : {-1.0F, 1.0F}) {
    const float z = k_center_z + side * k_side_z;
    wall(0, z, k_rear_x, k_open_x, k_wall_half, k_wall_top);
    const float part = k_center_z + side * k_part_z;
    wall(0, part, k_rear_x, k_part_end, k_part_half, k_part_top);
    pillar(k_part_end, part, 0.115F, 0.46F);
    pillar(k_open_x, z, 0.145F, 0.74F);
    pillar(k_rear_x, z, 0.145F, 0.68F);
  }
}

enum class StockLoad : std::uint8_t {
  Wood,
  Stone,
  Iron,
  Food
};
inline constexpr std::array k_stock_loads{
    StockLoad::Wood, StockLoad::Stone, StockLoad::Iron, StockLoad::Food};

// So many pieces of it lie there when the stores are full.
[[nodiscard]] constexpr auto stock_pieces(StockLoad load) -> int {
  switch (load) {
  case StockLoad::Wood:
  case StockLoad::Iron:
    return 9;
  case StockLoad::Stone:
    return 10;
  case StockLoad::Food:
    return 6;
  }
  return 0;
}

// The renderer and whoever bumps into the stores count the same pieces, even while
// a deposit is settling.
using StockCounts = std::array<std::uint8_t, k_stock_loads.size()>;

inline constexpr StockCounts k_full_stores = [] {
  StockCounts counts{};
  for (auto const load : k_stock_loads) {
    counts.at(static_cast<std::size_t>(load)) =
        static_cast<std::uint8_t>(stock_pieces(load));
  }
  return counts;
}();

[[nodiscard]] inline auto pieces_lying(StockLoad load, float fill) -> std::uint8_t {
  if (!(fill > 0.01F)) {
    return 0;
  }
  const int full = stock_pieces(load);
  const auto count = std::lround(std::min(fill, 1.0F) * static_cast<float>(full));
  return static_cast<std::uint8_t>(std::max(1L, count));
}

[[nodiscard]] inline auto counts_of(const auto& stores) -> StockCounts {
  return {pieces_lying(StockLoad::Wood, stores.wood_fill),
          pieces_lying(StockLoad::Stone, stores.stone_fill),
          pieces_lying(StockLoad::Iron, stores.iron_fill),
          pieces_lying(StockLoad::Food, stores.food_fill)};
}

inline constexpr float k_bay_x = (k_rear_x + k_wall_half + k_part_end) * 0.5F;
inline constexpr float k_bay_z =
    (k_part_z + k_part_half + k_side_z - k_wall_half) * 0.5F;

// Stock is laid in the turned frame of the yard. Keep the small irregularities
// reproducible with the same integer hash as the lots.
struct Piece {
  float x;
  float y;
  float z;
  float half_x;
  float half_y;
  float half_z;
  float yaw{0.0F};
};

constexpr auto variation(int seed) -> float {
  return lot_fraction(mix_lot(static_cast<std::uint32_t>(seed)));
}

inline constexpr auto k_logs = [] {
  std::array<Piece, stock_pieces(StockLoad::Wood)> logs{};
  int laid = 0;
  for (int row = 0; row < 3; ++row) {
    const int count = 4 - row;
    for (int i = 0; i < count; ++i, ++laid) {
      const float across = static_cast<float>(i) - static_cast<float>(count - 1) * 0.5F;
      const float radius = 0.105F * (0.91F + 0.12F * variation(laid + 3));
      logs.at(static_cast<std::size_t>(laid)) = {
          k_bay_x + across * 0.224F,
          k_floor + 0.105F + static_cast<float>(row) * 0.184F,
          k_center_z - k_bay_z + 0.07F * (variation(laid + 31) - 0.5F),
          radius,
          radius,
          0.50F};
    }
  }
  return logs;
}();

inline constexpr auto k_stones = [] {
  std::array<Piece, stock_pieces(StockLoad::Stone)> stones{};
  int laid = 0;
  for (int row = 0; row < 4; ++row) {
    const int count = 4 - row;
    for (int i = 0; i < count; ++i, ++laid) {
      const float across = static_cast<float>(i) - static_cast<float>(count - 1) * 0.5F;
      stones.at(static_cast<std::size_t>(laid)) = {
          k_bay_x + 0.05F * (variation(laid + 7) - 0.5F),
          k_floor + 0.077F + static_cast<float>(row) * 0.158F,
          k_center_z + across * 0.262F,
          0.250F,
          0.077F,
          0.123F,
          5.0F * (variation(laid + 41) - 0.5F)};
    }
  }
  return stones;
}();

struct Vessel {
  float x;
  float base;
  float z;
  float radius;
  float height;
};

[[nodiscard]] constexpr auto ore_heap(int pieces) -> Vessel {
  const float share =
      static_cast<float>(pieces) / static_cast<float>(stock_pieces(StockLoad::Iron));
  return {k_bay_x,
          k_floor,
          k_center_z + k_bay_z,
          0.32F + 0.20F * share,
          0.13F + 0.27F * share};
}

inline constexpr auto k_sacks = [] {
  constexpr auto sack = [](int i, float x, float y, float z) -> Vessel {
    return {k_open_x - 0.62F + x,
            k_floor + y * 0.35F,
            k_center_z - 1.42F + z,
            0.165F * (0.94F + 0.12F * variation(i + 71)),
            0.35F * (0.92F + 0.16F * variation(i + 83))};
  };
  return std::array{sack(0, -0.18F, 0.0F, -0.16F),
                    sack(1, 0.19F, 0.0F, -0.13F),
                    sack(2, 0.02F, 0.0F, 0.17F),
                    sack(3, -0.36F, 0.0F, 0.16F),
                    sack(4, 0.39F, 0.0F, 0.18F),
                    sack(5, 0.02F, 0.72F, -0.02F)};
}();
static_assert(k_sacks.size() == stock_pieces(StockLoad::Food));

inline constexpr std::array k_jars{
    Vessel{k_open_x - 0.50F, k_floor, k_center_z + 1.62F, 0.185F, 0.56F},
    Vessel{k_open_x - 0.92F, k_floor, k_center_z + 1.67F, 0.165F, 0.48F},
    Vessel{k_open_x - 0.40F, k_floor, k_center_z + 1.20F, 0.150F, 0.44F}};
} // namespace StockYardLot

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
inline constexpr float k_yard_ground = 0.02F;

// For the drawing to check itself against the lot it is drawn on.
[[nodiscard]] constexpr auto same_measure(float a, float b) noexcept -> bool {
  return a - b < 0.001F && b - a < 0.001F;
}

namespace MercenaryCampLot {
inline constexpr Block k_pavilion{0.0F, -2.45F, 1.55F, 1.05F, 1.55F, 1.0F};
inline constexpr Block k_gallic_tent{-3.05F, -2.55F, 0.95F, 1.0F, 1.0F};
inline constexpr Block k_numidian_tent{3.05F, -2.6F, 0.85F, 1.15F, 0.9F};
inline constexpr Block k_iberian_tent{3.25F, 0.55F, 0.9F, 0.9F, 0.9F};
} // namespace MercenaryCampLot

namespace ElephantStablesLot {
inline constexpr float k_fence = 0.5F;
inline constexpr float k_fence_top = 1.1F;
inline constexpr Block k_hall{0.0F, -3.35F, 5.30F, 1.65F, 3.30F};
// The loft over the middle stall.
inline constexpr Block k_loft{0.0F, -4.05F, 1.50F, 0.80F, 4.86F};
inline constexpr Block k_steps{-4.68F, -0.75F, 0.60F, 0.70F, 1.62F};
inline constexpr Block k_trough{4.98F, 0.55F, 0.30F, 1.45F, 0.56F};
inline constexpr Block k_gate{0.0F, 4.9F, 1.30F, 0.6F, k_yard_ground};
} // namespace ElephantStablesLot

namespace CastraLot {
// The rampart's centre line, its half width and the palisade on it.
inline constexpr float k_half = 3.35F;
inline constexpr float k_rampart_half_width = 0.36F;
inline constexpr float k_palisade_top = 1.45F;
inline constexpr Block k_gate{0.0F, 3.6F, 0.85F, 0.7F, k_yard_ground};
inline constexpr Block k_tower{1.25F, 3.35F, 0.45F, 0.45F, 2.05F};
inline constexpr Block k_praetorium{0.0F, -1.75F, 1.0F, 0.9F, 1.6F};
} // namespace CastraLot

namespace FabricaLot {
inline constexpr Block k_hall{0.0F, -1.725F, 3.4F, 1.175F, 2.30F, 0.85F};
// The low wall round the yard before it, and the way in.
inline constexpr float k_fence = 0.36F;
inline constexpr float k_fence_top = 0.62F;
inline constexpr Block k_gate{0.0F, 2.8F, 1.05F, 0.45F, k_yard_ground};
} // namespace FabricaLot

// The fighting platform of a tower: where its deck stands and how far the
// crown reaches from the centre, both in the tower's own measure.
namespace TowerLot {
struct Deck {
  float top;
  float half;
  float parapet;
  // The block on each corner, from its middle to its face, and how high it stands.
  float corner_half;
  float corner_top;
};
inline constexpr float k_punic_shaft_top = 2.24F;
inline constexpr float k_punic_cornice = 0.26F;
inline constexpr float k_punic_top = k_punic_shaft_top + k_punic_cornice + 0.07F;
inline constexpr Deck k_punic{.top = k_punic_top,
                              .half = 0.91F,
                              .parapet = 0.30F,
                              .corner_half = 0.165F,
                              .corner_top = k_punic_top + 0.33F};
inline constexpr float k_roman_shaft_top = 2.90F;
inline constexpr float k_roman_crown = 1.04F;
inline constexpr float k_roman_top = k_roman_shaft_top + 0.17F;
inline constexpr float k_roman_parapet = 0.30F;

// The tiled roof over the Roman lookout. Whoever comes over the parapet stands clear
// of it.
struct Shelter {
  float bottom;
  float eave;
  float rise;
  float half;
};
inline constexpr float k_shelter_bottom = k_roman_top + k_roman_parapet + 0.60F;
inline constexpr Shelter k_roman_shelter{.bottom = k_shelter_bottom,
                                         .eave = k_shelter_bottom + 0.075F,
                                         .rise = 0.42F,
                                         .half = 1.15F};
// A post that carries it stands inside each corner.
inline constexpr Deck k_roman{.top = k_roman_top,
                              .half = k_roman_crown,
                              .parapet = k_roman_parapet,
                              .corner_half = 0.17F,
                              .corner_top = k_shelter_bottom};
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
inline constexpr float k_pier_half = 0.19F;
inline constexpr float k_bowl_radius = 0.52F;
inline constexpr float k_bowl_top = 1.04F;
} // namespace FountainLot

// A city's stable in lot units: a row of stalls behind half-doors along the back, and
// the yard where its horses stand ready, their noses to the street.
namespace StableLot {
inline constexpr float k_yard = 0.025F;
inline constexpr Block k_stalls{
    0.0F, -0.9125F, MarketLot::k_half, 0.4925F, 0.94F, 0.30F};
inline constexpr Block k_trough{1.26F, 0.88F, 0.11F, 0.36F, 0.22F};
inline constexpr Block k_hay{-1.17F, 0.27F, 0.19F, 0.19F, 0.32F};

struct Stand {
  float x;
  float z;
  // Degrees from the way the stable faces.
  float yaw;
};
inline constexpr std::array<Stand, 3> k_stands{
    {{-0.70F, 0.32F, -13.0F}, {0.02F, 0.24F, 5.0F}, {0.70F, 0.34F, 11.0F}}};
} // namespace StableLot

[[nodiscard]] inline auto portico_run_variant(std::uint32_t run_seed) -> int {
  return static_cast<int>(run_seed %
                          static_cast<std::uint32_t>(k_portico_walk_variants));
}

} // namespace Game::Visuals::Town
