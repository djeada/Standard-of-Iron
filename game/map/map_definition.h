#pragma once

#include <QString>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <span>
#include <utility>
#include <variant>
#include <vector>

#include "../systems/nation_id.h"
#include "../systems/resource_types.h"
#include "../units/spawn_type.h"
#include "../wildlife/wildlife_config.h"
#include "biome_settings.h"
#include "bridge_geometry.h"
#include "environment_lighting.h"
#include "terrain_features.h"
#include "world_prop_geometry.h"

namespace Game::Map {

struct GridDefinition {
  int width = 50;
  int height = 50;
  float tile_size = 1.0F;
};

struct CameraDefinition {
  QVector3D center{0.0F, 0.0F, 0.0F};
  float distance = 15.0F;
  float tilt_deg = 45.0F;
  float fov_y = 45.0F;

  float near_plane = 1.0F;
  float far_plane = 200.0F;

  float yaw_deg = 225.0F;
};

struct UnitSpawn {
  Game::Units::SpawnType type = Game::Units::SpawnType::Archer;
  QString id;

  QString group;
  float x = 0.0F;
  float z = 0.0F;
  int player_id = 0;
  int team_id = 0;
  int max_population = 60;
  std::optional<Game::Systems::NationID> nation;
  QString behavior;
  float guard_radius = 10.0F;
  std::vector<QVector3D> patrol_waypoints;

  bool on_wall = false;

  QString commander_id;

  std::optional<float> rotation;
  QString mod_troop_id{};
};

struct PointStructureGeometry {
  QVector3D position;
};

struct LineStructureGeometry {
  QVector3D start;
  QVector3D end;
  float width = 2.0F;
};

using StructureGeometry = std::variant<PointStructureGeometry, LineStructureGeometry>;

struct StructureEntry {
  Game::Units::SpawnType type = Game::Units::SpawnType::Barracks;
  StructureGeometry geometry = PointStructureGeometry{};
  QString id;

  QString group;
  int player_id = 0;
  int team_id = 0;
  int max_population = 60;
  float rotation = 0.0F;
  QString nation;

  QString style;
};

struct WorldProp {
  enum class Type : std::uint8_t {
    FireCamp = 0,
    Tent,
    SupplyCart,
    WeaponRack,
    Ruins,
    DeadTree,
    Boulder,
    PineTree,
    OliveTree,
    CypressTree,
    PalmTree,
    Plant,
    IronOre,
    MagicShrine,
    AbandonedHome,
    Statue,
    CursedGoldVein,
    Graves,
    Mausoleum
  };

  std::uint64_t id = 0;
  Type type = Type::Tent;
  float x = 0.0F;
  float z = 0.0F;
  float scale = 1.0F;
  float rotation = 0.0F;
  float intensity = 1.0F;
  float radius = 3.0F;
  bool persistent = true;
};

// A named place such as a hamlet or a shrine, in world coordinates. Its
// buildings and props are authored separately; this is where the place is.
struct Landmark {
  QString id;
  float x = 0.0F;
  float z = 0.0F;
};

struct UndeadWaveUnitSpawn {
  Game::Units::SpawnType type = Game::Units::SpawnType::SkeletonSwordsman;
  int count = 1;
  // A distant shrine can supply part of a rising until it is purified.
  QString source_zone;
};

struct UndeadWave {
  QString trigger = "initial";
  std::vector<UndeadWaveUnitSpawn> units;
};

struct Forest {
  QString id;
  float x = 0.0F;
  float z = 0.0F;
  float radius = 8.0F;
  float outline_seed = 0.0F;
};

// Tilled country: a turned rectangle of plots in world coordinates. The ground
// draws the plots themselves (strips of wheat, vines, fallow and garden rows);
// nothing here blocks movement or building.
struct Farmland {
  QString id;
  float x = 0.0F;
  float z = 0.0F;
  float width = 40.0F;
  float depth = 40.0F;
  float rotation_deg = 0.0F;
};

inline constexpr float k_undead_zone_default_fog_density = 0.16F;
inline constexpr float k_undead_zone_default_wave_timeout = 45.0F;
inline constexpr float k_undead_zone_default_wave_delay = 1.5F;

struct UndeadZone {
  QString id;
  QString name;
  WorldProp::Type anchor_type = WorldProp::Type::Ruins;
  float x = 0.0F;
  float z = 0.0F;
  float radius = 8.0F;
  float leash_radius = 14.0F;
  int owner_id = 99;
  int team_id = 0;

  float fog_density = k_undead_zone_default_fog_density;

  float wave_timeout_seconds = k_undead_zone_default_wave_timeout;
  float wave_delay_seconds = k_undead_zone_default_wave_delay;
  std::vector<QString> awaken_on;
  std::vector<UndeadWave> waves;

  Game::Systems::ResourceAmounts clear_reward;
};

enum class RockfallTriggerMode : std::uint8_t {

  Zone,

  AiDefender,

  Scripted,

  Claimable,
};

struct RockfallTrap {
  QString id;
  float release_x = 0.0F;
  float release_z = 0.0F;
  float target_x = 0.0F;
  float target_z = 0.0F;
  float zone_radius = 8.0F;
  RockfallTriggerMode trigger = RockfallTriggerMode::Zone;
  int owner_id = -1;
  int boulder_count = 5;
  float boulder_radius = 0.55F;
  float release_spread = 6.0F;
  float release_interval = 0.4F;
  int damage = 40;
  float casualty_fraction = 0.22F;
  float rearm_seconds = 0.0F;
  int ai_min_targets = 2;
};

struct RaftCrossing {
  QString id;
  float x = 0.0F;
  float z = 0.0F;
  float speed = 1.6F;
};

[[nodiscard]] inline auto default_undead_waves() -> std::vector<UndeadWave> {
  UndeadWave wave;
  wave.trigger = QStringLiteral("initial");
  wave.units = {{Game::Units::SpawnType::SkeletonSwordsman, 2},
                {Game::Units::SpawnType::SkeletonArcher, 1},
                {Game::Units::SpawnType::GravePriest, 1}};
  return {wave};
}

[[nodiscard]] constexpr auto
is_settlement_world_prop_type(WorldProp::Type type) -> bool {
  return type == WorldProp::Type::AbandonedHome || type == WorldProp::Type::Statue ||
         type == WorldProp::Type::Graves || type == WorldProp::Type::Mausoleum;
}

[[nodiscard]] constexpr auto
is_cursed_gold_vein_world_prop_type(WorldProp::Type type) -> bool {
  return type == WorldProp::Type::CursedGoldVein;
}

[[nodiscard]] constexpr auto is_tree_world_prop_type(WorldProp::Type type) -> bool {
  return type == WorldProp::Type::PineTree || type == WorldProp::Type::OliveTree ||
         type == WorldProp::Type::CypressTree || type == WorldProp::Type::PalmTree;
}

[[nodiscard]] constexpr auto is_boulder_world_prop_type(WorldProp::Type type) -> bool {
  return type == WorldProp::Type::Boulder;
}

[[nodiscard]] constexpr auto is_iron_ore_world_prop_type(WorldProp::Type type) -> bool {
  return type == WorldProp::Type::IronOre;
}

[[nodiscard]] constexpr auto
is_harvestable_world_prop_type(WorldProp::Type type) -> bool {
  return is_tree_world_prop_type(type) || is_boulder_world_prop_type(type) ||
         is_iron_ore_world_prop_type(type);
}

[[nodiscard]] constexpr auto is_solid_world_prop_type(WorldProp::Type type) -> bool {
  switch (type) {

  case WorldProp::Type::Plant:
  case WorldProp::Type::Graves:
    return false;
  case WorldProp::Type::Mausoleum:
  case WorldProp::Type::FireCamp:
  case WorldProp::Type::Tent:
  case WorldProp::Type::SupplyCart:
  case WorldProp::Type::WeaponRack:
  case WorldProp::Type::Ruins:
  case WorldProp::Type::DeadTree:
  case WorldProp::Type::Boulder:
  case WorldProp::Type::PineTree:
  case WorldProp::Type::OliveTree:
  case WorldProp::Type::CypressTree:
  case WorldProp::Type::PalmTree:
  case WorldProp::Type::IronOre:
  case WorldProp::Type::MagicShrine:
  case WorldProp::Type::AbandonedHome:
  case WorldProp::Type::Statue:
  case WorldProp::Type::CursedGoldVein:
    return true;
  }
  return true;
}

[[nodiscard]] inline auto
world_prop_type_to_string(WorldProp::Type type) -> QLatin1String {
  switch (type) {
  case WorldProp::Type::FireCamp:
    return QLatin1String("firecamp");
  case WorldProp::Type::Tent:
    return QLatin1String("tent");
  case WorldProp::Type::SupplyCart:
    return QLatin1String("supply_cart");
  case WorldProp::Type::WeaponRack:
    return QLatin1String("weapon_rack");
  case WorldProp::Type::Ruins:
    return QLatin1String("ruins");
  case WorldProp::Type::DeadTree:
    return QLatin1String("dead_tree");
  case WorldProp::Type::Boulder:
    return QLatin1String("boulder");
  case WorldProp::Type::PineTree:
    return QLatin1String("pine_tree");
  case WorldProp::Type::OliveTree:
    return QLatin1String("olive_tree");
  case WorldProp::Type::CypressTree:
    return QLatin1String("cypress_tree");
  case WorldProp::Type::PalmTree:
    return QLatin1String("palm_tree");
  case WorldProp::Type::Plant:
    return QLatin1String("plant");
  case WorldProp::Type::IronOre:
    return QLatin1String("iron_ore");
  case WorldProp::Type::MagicShrine:
    return QLatin1String("magic_shrine");
  case WorldProp::Type::AbandonedHome:
    return QLatin1String("abandoned_home");
  case WorldProp::Type::Statue:
    return QLatin1String("statue");
  case WorldProp::Type::CursedGoldVein:
    return QLatin1String("cursed_gold_vein");
  case WorldProp::Type::Graves:
    return QLatin1String("graves");
  case WorldProp::Type::Mausoleum:
    return QLatin1String("mausoleum");
  }
  Q_UNREACHABLE();
}

[[nodiscard]] inline auto world_prop_type_from_string(const QString& value,
                                                      WorldProp::Type& out) -> bool {
  if (value == QLatin1String("firecamp")) {
    out = WorldProp::Type::FireCamp;
    return true;
  }
  if (value == QLatin1String("tent")) {
    out = WorldProp::Type::Tent;
    return true;
  }
  if (value == QLatin1String("supply_cart")) {
    out = WorldProp::Type::SupplyCart;
    return true;
  }
  if (value == QLatin1String("weapon_rack")) {
    out = WorldProp::Type::WeaponRack;
    return true;
  }
  if (value == QLatin1String("ruins")) {
    out = WorldProp::Type::Ruins;
    return true;
  }
  if (value == QLatin1String("dead_tree")) {
    out = WorldProp::Type::DeadTree;
    return true;
  }
  if (value == QLatin1String("boulder")) {
    out = WorldProp::Type::Boulder;
    return true;
  }
  if (value == QLatin1String("pine_tree")) {
    out = WorldProp::Type::PineTree;
    return true;
  }
  if (value == QLatin1String("olive_tree")) {
    out = WorldProp::Type::OliveTree;
    return true;
  }
  if (value == QLatin1String("cypress_tree")) {
    out = WorldProp::Type::CypressTree;
    return true;
  }
  if (value == QLatin1String("palm_tree")) {
    out = WorldProp::Type::PalmTree;
    return true;
  }
  if (value == QLatin1String("plant")) {
    out = WorldProp::Type::Plant;
    return true;
  }
  if (value == QLatin1String("iron_ore")) {
    out = WorldProp::Type::IronOre;
    return true;
  }
  if (value == QLatin1String("magic_shrine")) {
    out = WorldProp::Type::MagicShrine;
    return true;
  }
  if (value == QLatin1String("abandoned_home")) {
    out = WorldProp::Type::AbandonedHome;
    return true;
  }
  if (value == QLatin1String("graves")) {
    out = WorldProp::Type::Graves;
    return true;
  }
  if (value == QLatin1String("mausoleum")) {
    out = WorldProp::Type::Mausoleum;
    return true;
  }
  if (value == QLatin1String("statue")) {
    out = WorldProp::Type::Statue;
    return true;
  }
  if (value == QLatin1String("cursed_gold_vein")) {
    out = WorldProp::Type::CursedGoldVein;
    return true;
  }
  return false;
}

[[nodiscard]] constexpr auto world_prop_render_scale(WorldProp::Type type) -> float {
  switch (type) {
  case WorldProp::Type::FireCamp:
    return 1.0F;
  case WorldProp::Type::Tent:
    return 3.0F;
  case WorldProp::Type::SupplyCart:
    return 1.28F;
  case WorldProp::Type::WeaponRack:
    return 0.68F;
  case WorldProp::Type::Ruins:
    return 2.90F;
  case WorldProp::Type::DeadTree:
    return 1.55F;
  case WorldProp::Type::Boulder:
    return 1.20F;
  case WorldProp::Type::PineTree:
    return 4.50F;
  case WorldProp::Type::OliveTree:
    return 4.00F;
  case WorldProp::Type::CypressTree:
    return 3.60F;
  case WorldProp::Type::PalmTree:
    return 4.20F;
  case WorldProp::Type::Plant:
    return 0.55F;
  case WorldProp::Type::IronOre:
    return 1.10F;
  case WorldProp::Type::MagicShrine:
    return 1.80F;
  case WorldProp::Type::AbandonedHome:
    return 1.90F;
  case WorldProp::Type::Statue:
    return 1.05F;
  case WorldProp::Type::CursedGoldVein:
    return 1.70F;
  case WorldProp::Type::Graves:
    return 1.55F;
  case WorldProp::Type::Mausoleum:
    return 2.30F;
  }
  return 1.0F;
}

struct WorldPropHalfExtents {
  float x{0.0F};
  float z{0.0F};
};

[[nodiscard]] constexpr auto
world_prop_model_half_extents(WorldProp::Type type) -> WorldPropHalfExtents {
  switch (type) {
  case WorldProp::Type::Ruins:
    return {0.94F, 0.70F};
  case WorldProp::Type::AbandonedHome:
    return {1.16F, 0.82F};
  case WorldProp::Type::SupplyCart:
    return {0.90F, 1.42F};
  case WorldProp::Type::WeaponRack:
    return {0.88F, 0.54F};
  case WorldProp::Type::MagicShrine:
    return {0.86F, 0.86F};
  case WorldProp::Type::Graves:
    return {1.05F, 1.08F};
  case WorldProp::Type::Mausoleum:
    return {1.0F, 1.16F};
  case WorldProp::Type::CursedGoldVein:
    return {0.92F, 0.92F};
  case WorldProp::Type::Statue:
    return {0.55F, 0.55F};
  case WorldProp::Type::Tent:
    return {0.69F, 0.90F};
  case WorldProp::Type::FireCamp:
    return {0.90F, 0.90F};
  case WorldProp::Type::Boulder:
    return {0.60F, 0.55F};
  case WorldProp::Type::IronOre:
    return {0.82F, 0.56F};
  case WorldProp::Type::DeadTree:
    return {1.34F, 0.35F};
  case WorldProp::Type::PineTree:
  case WorldProp::Type::OliveTree:
  case WorldProp::Type::CypressTree:
  case WorldProp::Type::PalmTree:
    return {1.0F, 1.0F};
  case WorldProp::Type::Plant:
    break;
  }
  return {0.55F, 0.55F};
}

[[nodiscard]] constexpr auto
world_prop_model_half_extent(WorldProp::Type type) -> float {
  const WorldPropHalfExtents extents = world_prop_model_half_extents(type);
  return extents.x > extents.z ? extents.x : extents.z;
}

[[nodiscard]] constexpr auto
world_prop_blocks_only_its_stem(WorldProp::Type type) -> bool {
  switch (type) {
  case WorldProp::Type::PineTree:
  case WorldProp::Type::OliveTree:
  case WorldProp::Type::CypressTree:
  case WorldProp::Type::PalmTree:
    return true;
  default:
    break;
  }
  return false;
}

// How much ground a tree's stem takes, as a share of its model unit: the
// radius of the bole the tree mesh draws at body height (render/backend/
// tree_mesh.cpp), the olive's with its lean. One wide figure for every
// species made a 1.6 m block of each olive, and an orchard two metres apart
// a wall that companies walked through and their soldiers could not.
[[nodiscard]] constexpr auto world_prop_stem_fraction(WorldProp::Type type) -> float {
  switch (type) {
  case WorldProp::Type::PineTree:
    return 0.09F;
  case WorldProp::Type::OliveTree:
    return 0.17F;
  case WorldProp::Type::CypressTree:
    return 0.065F;
  case WorldProp::Type::PalmTree:
    return 0.10F;
  default:
    break;
  }
  return 0.22F;
}

inline constexpr float k_world_prop_min_ground_half_extent = 0.5F;
inline constexpr float k_world_prop_min_stem_half_extent = 0.25F;

[[nodiscard]] constexpr auto world_prop_ground_fraction(WorldProp::Type type) -> float {
  return world_prop_blocks_only_its_stem(type) ? world_prop_stem_fraction(type)
                                               : world_prop_model_half_extent(type);
}

[[nodiscard]] constexpr auto
world_prop_ground_half_extents(WorldProp::Type type,
                               float authored_scale) -> WorldPropHalfExtents {
  float const scale = world_prop_render_scale(type) * authored_scale;
  WorldPropHalfExtents extents = world_prop_model_half_extents(type);
  bool const stem = world_prop_blocks_only_its_stem(type);
  if (stem) {
    extents = {world_prop_stem_fraction(type), world_prop_stem_fraction(type)};
  }
  float const least =
      stem ? k_world_prop_min_stem_half_extent : k_world_prop_min_ground_half_extent;
  extents.x *= scale;
  extents.z *= scale;
  extents.x = extents.x > least ? extents.x : least;
  extents.z = extents.z > least ? extents.z : least;
  return extents;
}

// The ground a prop denies to a whole company's centre, which is planned and
// moved over navigation cells. A tree keeps the wide berth it always had here:
// only single soldiers, who are placed to the centimetre, pass by the trunk
// itself. Narrowing both let routes thread gaps a company's body cannot.
inline constexpr float k_world_prop_navigation_stem_fraction = 0.22F;

[[nodiscard]] constexpr auto
world_prop_navigation_half_extents(WorldProp::Type type,
                                   float authored_scale) -> WorldPropHalfExtents {
  if (!world_prop_blocks_only_its_stem(type)) {
    return world_prop_ground_half_extents(type, authored_scale);
  }
  float const stem = k_world_prop_navigation_stem_fraction *
                     world_prop_render_scale(type) * authored_scale;
  float const half = stem > k_world_prop_min_ground_half_extent
                         ? stem
                         : k_world_prop_min_ground_half_extent;
  return {half, half};
}

[[nodiscard]] constexpr auto world_prop_model_height(WorldProp::Type type) -> float {
  switch (type) {
  case WorldProp::Type::Ruins:
    return 2.04F;
  case WorldProp::Type::AbandonedHome:
    return 1.63F;
  case WorldProp::Type::SupplyCart:
    return 1.35F;
  case WorldProp::Type::WeaponRack:
    return 1.88F;
  case WorldProp::Type::MagicShrine:
    return 1.96F;
  case WorldProp::Type::CursedGoldVein:
    return 1.26F;
  case WorldProp::Type::Statue:
    // The head of a standing figure. Raised wings and a spear reach higher, but
    // nobody is hidden behind those.
    return 2.76F;
  case WorldProp::Type::Graves:
    return 0.84F;
  case WorldProp::Type::Mausoleum:
    return 1.98F;
  case WorldProp::Type::Tent:
    return 0.88F;
  case WorldProp::Type::FireCamp:
    return 0.55F;
  case WorldProp::Type::Boulder:
    return 0.70F;
  case WorldProp::Type::IronOre:
    return 0.78F;
  case WorldProp::Type::DeadTree:
    // The trunk. Its roots stand higher, but one sees between those.
    return 0.50F;
  case WorldProp::Type::PineTree:
    return 1.42F;
  case WorldProp::Type::OliveTree:
    return 1.25F;
  case WorldProp::Type::CypressTree:
    return 1.64F;
  case WorldProp::Type::PalmTree:
    return 1.40F;
  case WorldProp::Type::Plant:
    break;
  }
  return 0.50F;
}

[[nodiscard]] constexpr auto world_prop_occluder_height(WorldProp::Type type,
                                                        float authored_scale) -> float {
  return world_prop_model_height(type) * world_prop_render_scale(type) * authored_scale;
}

[[nodiscard]] constexpr auto world_prop_ground_radius(WorldProp::Type type,
                                                      float authored_scale) -> float {
  const WorldPropHalfExtents extents =
      world_prop_ground_half_extents(type, authored_scale);
  return extents.x > extents.z ? extents.x : extents.z;
}

[[nodiscard]] inline auto
world_prop_ground_bounding_radius(WorldProp::Type type, float authored_scale) -> float {
  const WorldPropHalfExtents extents =
      world_prop_ground_half_extents(type, authored_scale);
  return std::hypot(extents.x, extents.z);
}

// The ground frame a prop is drawn in. Every prop shader turns its model by
// `rotation` as world = [[c, s], [-s, c]] * local, so a world offset comes into
// the model's frame as local = (c*dx + s'*dz, -s'*dx + c*dz) with s' = -sin.
// Collision, camera and clearance all build their boxes from this one frame;
// each once used +sin and turned the box against the canvas it stood for.
struct WorldPropFrame {
  float cosine{1.0F};
  float sine{0.0F};
};

[[nodiscard]] inline auto world_prop_frame(float rotation) -> WorldPropFrame {
  return {std::cos(rotation), -std::sin(rotation)};
}

[[nodiscard]] inline auto world_prop_overlap_depth(WorldProp::Type type,
                                                   float authored_scale,
                                                   float prop_x,
                                                   float prop_z,
                                                   float rotation,
                                                   float x,
                                                   float z,
                                                   float radius) -> float {
  const WorldPropHalfExtents extents =
      world_prop_ground_half_extents(type, authored_scale);
  float const dx = x - prop_x;
  float const dz = z - prop_z;
  if (world_prop_blocks_only_its_stem(type)) {
    // A stem is round, whichever way the tree was turned.
    return radius + extents.x - std::hypot(dx, dz);
  }
  auto const [cosine, sine] = world_prop_frame(rotation);

  float const local_x = (cosine * dx) + (sine * dz);
  float const local_z = (-sine * dx) + (cosine * dz);
  float const gap_x = std::abs(local_x) - extents.x;
  float const gap_z = std::abs(local_z) - extents.z;
  if (gap_x <= 0.0F && gap_z <= 0.0F) {
    return radius - (gap_x > gap_z ? gap_x : gap_z);
  }
  float const outside_x = gap_x > 0.0F ? gap_x : 0.0F;
  float const outside_z = gap_z > 0.0F ? gap_z : 0.0F;
  return radius - std::hypot(outside_x, outside_z);
}

struct WorldPropSolidBox {
  float min_x{0.0F};
  float min_z{0.0F};
  float max_x{0.0F};
  float max_z{0.0F};
  // Zero keeps a narrow post or an unmodelled top solid at every height.
  float top{0.0F};
};

inline constexpr std::array<WorldPropSolidBox, 7> k_ruin_solids{{
    {-0.66F, -0.52F, 0.24F, -0.28F},
    {0.12F, 0.14F, 0.52F, 0.52F, Props::k_ruin_cap},
    {-0.76F, -0.23F, -0.33F, 0.16F},
    {0.33F, -0.17F, 0.72F, 0.16F},
    {-0.34F, 0.26F, -0.06F, 0.56F},
    {-0.90F, 0.40F, -0.70F, 0.55F},
    {0.62F, 0.32F, 0.82F, 0.46F},
}};

// The parts of a model that stand taller than a step, for a body that is walked
// by hand. Steps, rubble and the gaps between columns are open to it, where the
// one box around the whole model would stop it on empty ground. Props without an
// entry are compact enough that their box is the model.
[[nodiscard]] inline auto
world_prop_walker_boxes(WorldProp::Type type) -> std::span<const WorldPropSolidBox> {
  static constexpr std::array<WorldPropSolidBox, 1> k_magic_shrine{
      {{-0.70F, -0.70F, 0.70F, 0.70F}}};
  static constexpr std::array<WorldPropSolidBox, 1> k_mausoleum{
      {{-0.74F, -0.94F, 0.74F, 0.80F}}};
  static constexpr std::array<WorldPropSolidBox, 1> k_dead_tree{
      {{-1.10F, -0.22F, 1.10F, 0.22F}}};
  switch (type) {
  case WorldProp::Type::Ruins:
    return k_ruin_solids;
  case WorldProp::Type::MagicShrine:
    return k_magic_shrine;
  case WorldProp::Type::Mausoleum:
    return k_mausoleum;
  case WorldProp::Type::DeadTree:
    return k_dead_tree;
  default:
    return {};
  }
}

// Keep the full cart footprint for orders. In direct control the load, rear
// canvas, shafts and wheels have different heights and there is room between them.
[[nodiscard]] inline auto
world_prop_footing_boxes(WorldProp::Type type) -> std::span<const WorldPropSolidBox> {
  if (type == WorldProp::Type::Ruins) {
    // Split the long wall only for height queries. Orders still meet one face.
    static constexpr auto k_terraces = [] {
      auto const& wall = k_ruin_solids.front();
      std::array<WorldPropSolidBox, k_ruin_solids.size() + 2> boxes{{
          {wall.min_x, wall.min_z, -0.18F, wall.max_z, Props::k_ruin_high_wall},
          {-0.18F, wall.min_z, 0.12F, wall.max_z, Props::k_ruin_broken_wall},
          {0.12F, wall.min_z, wall.max_x, wall.max_z, Props::k_ruin_low_wall},
      }};
      std::copy(k_ruin_solids.begin() + 1, k_ruin_solids.end(), boxes.begin() + 3);
      return boxes;
    }();
    return k_terraces;
  }
  if (type != WorldProp::Type::SupplyCart) {
    return world_prop_walker_boxes(type);
  }
  static constexpr std::array<WorldPropSolidBox, 7> k_cart{{
      {-0.66F,
       -0.64F,
       0.66F,
       Props::k_cart_cover_front,
       Props::k_cart_deck + Props::k_cart_amphora},
      {-0.66F,
       Props::k_cart_cover_front,
       0.66F,
       0.60F,
       Props::k_cart_hoop_base + Props::k_cart_cover_rise},
      {-0.22F, -1.42F, 0.22F, -0.64F, 0.46F},
      {-0.86F, -0.76F, -0.72F, -0.24F, 0.52F},
      {0.72F, -0.76F, 0.86F, -0.24F, 0.52F},
      {-0.90F, 0.10F, -0.75F, 0.78F, 0.68F},
      {0.75F, 0.10F, 0.90F, 0.78F, 0.68F},
  }};
  return k_cart;
}

// How a body led by hand meets a prop: how deep it stands in the parts it can
// neither step over nor stand on, and the height it can stand at there.
struct WorldPropFooting {
  float depth{0.0F};
  float top{0.0F};
};

[[nodiscard]] inline auto
world_prop_box_footing(std::span<const WorldPropSolidBox> boxes,
                       float scale,
                       float rotation,
                       float dx,
                       float dz,
                       float radius,
                       float reach) -> WorldPropFooting {
  auto const [cosine, sine] = world_prop_frame(rotation);
  float const local_x = (cosine * dx) + (sine * dz);
  float const local_z = (-sine * dx) + (cosine * dz);
  WorldPropFooting found;
  for (auto const& box : boxes) {
    float const gap_x =
        std::max((box.min_x * scale) - local_x, local_x - (box.max_x * scale));
    float const gap_z =
        std::max((box.min_z * scale) - local_z, local_z - (box.max_z * scale));
    float const depth =
        gap_x <= 0.0F && gap_z <= 0.0F
            ? radius - std::max(gap_x, gap_z)
            : radius - std::hypot(std::max(gap_x, 0.0F), std::max(gap_z, 0.0F));
    float const top = box.top * scale;
    if (top <= 0.0F || top > reach) {
      found.depth = std::max(found.depth, depth);
    } else if (depth >= radius) {
      // A shoulder can clear a lip before the feet cross its edge.
      found.top = std::max(found.top, top);
    }
  }
  return found;
}

[[nodiscard]] inline auto world_prop_walker_overlap_depth(WorldProp::Type type,
                                                          float authored_scale,
                                                          float prop_x,
                                                          float prop_z,
                                                          float rotation,
                                                          float x,
                                                          float z,
                                                          float radius) -> float {
  auto const boxes = world_prop_walker_boxes(type);
  if (boxes.empty()) {
    return world_prop_overlap_depth(
        type, authored_scale, prop_x, prop_z, rotation, x, z, radius);
  }
  float const scale = world_prop_render_scale(type) * authored_scale;
  return world_prop_box_footing(
             boxes, scale, rotation, x - prop_x, z - prop_z, radius, 0.0F)
      .depth;
}

// Low, rounded things he can step over, vault or land on, in model units. A
// stone is sunk into the ground it lies in, so its top is below the model's. Of
// a campfire only the flames stop him: its ring of stones is ankle high.
struct WorldPropMound {
  float half_x{0.0F};
  float half_z{0.0F};
  float top{0.0F};
};

[[nodiscard]] constexpr auto
world_prop_mound(WorldProp::Type type) -> std::optional<WorldPropMound> {
  switch (type) {
  case WorldProp::Type::Boulder:
    return WorldPropMound{0.60F, 0.55F, 0.52F};
  case WorldProp::Type::IronOre:
    return WorldPropMound{0.62F, 0.42F, 0.45F};
  case WorldProp::Type::DeadTree:
    return WorldPropMound{1.12F, 0.22F, 0.36F};
  case WorldProp::Type::FireCamp:
    return WorldPropMound{0.40F, 0.40F, 0.55F};
  default:
    return std::nullopt;
  }
}

// The navigation stem is a broad one. At the height of his shoulders the bole
// the tree mesh draws is about three quarters of it.
inline constexpr float k_world_prop_drawn_stem = 0.75F;

// `reach` is how high above the ground he can set his foot from where his feet
// are now; a mound lower than that is ground to him, not an obstacle.
[[nodiscard]] inline auto world_prop_footing(const WorldProp& prop,
                                             float x,
                                             float z,
                                             float radius,
                                             float reach) -> WorldPropFooting {
  float const scale = world_prop_render_scale(prop.type) * prop.scale;
  float const dx = x - prop.x;
  float const dz = z - prop.z;
  if (world_prop_blocks_only_its_stem(prop.type)) {
    float const bole =
        world_prop_stem_fraction(prop.type) * k_world_prop_drawn_stem * scale;
    return {.depth = radius + bole - std::hypot(dx, dz)};
  }
  auto const mound = world_prop_mound(prop.type);
  if (!mound.has_value()) {
    auto const boxes = world_prop_footing_boxes(prop.type);
    if (!boxes.empty()) {
      return world_prop_box_footing(boxes, scale, prop.rotation, dx, dz, radius, reach);
    }
    return {.depth = world_prop_overlap_depth(
                prop.type, prop.scale, prop.x, prop.z, prop.rotation, x, z, radius)};
  }
  auto const [cosine, sine] = world_prop_frame(prop.rotation);
  float const local_x = (cosine * dx) + (sine * dz);
  float const local_z = (-sine * dx) + (cosine * dz);
  // How far out from the middle, where 1 is the edge of the stone grown by `margin`.
  const auto spread = [&](float margin) {
    return std::hypot(local_x / ((mound->half_x * scale) + margin),
                      local_z / ((mound->half_z * scale) + margin));
  };
  float const top = mound->top * scale;
  if (top > reach) {
    float const out = spread(0.0F);
    return {.depth = radius + (out > 1.0e-3F
                                   ? std::hypot(dx, dz) * ((1.0F / out) - 1.0F)
                                   : std::min(mound->half_x, mound->half_z) * scale)};
  }
  // His toes meet the stone before he is over it, so it rises under him from a
  // little outside its edge.
  constexpr float k_toe = 0.2F;
  float const out = spread(k_toe);
  WorldPropFooting footing;
  footing.top = top * std::max(0.0F, 1.0F - (out * out));
  return footing;
}

[[nodiscard]] inline auto
world_prop_navigation_bounding_radius(WorldProp::Type type,
                                      float authored_scale) -> float {
  const WorldPropHalfExtents extents =
      world_prop_navigation_half_extents(type, authored_scale);
  return std::hypot(extents.x, extents.z);
}

// True when a point lies on the ground a prop denies to navigation.
[[nodiscard]] inline auto world_prop_blocks_navigation_at(WorldProp::Type type,
                                                          float authored_scale,
                                                          float rotation,
                                                          float offset_x,
                                                          float offset_z) -> bool {
  const WorldPropHalfExtents extents =
      world_prop_navigation_half_extents(type, authored_scale);
  auto const [cosine, sine] = world_prop_frame(rotation);
  float const local_x = (cosine * offset_x) + (sine * offset_z);
  float const local_z = (-sine * offset_x) + (cosine * offset_z);
  return std::abs(local_x) < extents.x && std::abs(local_z) < extents.z;
}

enum class CoordSystem {
  Grid,
  World
};

struct UndeadObjective {
  QString type;
  QString zone_id;
  int wave_count = 1;
};

struct VictoryConfig {
  QString victory_type = "elimination";
  std::vector<QString> key_structures = {"barracks"};
  float survive_time_duration = 0.0F;
  std::vector<QString> defeat_conditions = {"no_commander", "only_commander_remaining"};
  int required_key_structures = 0;
  std::vector<UndeadObjective> undead_objectives;
};

enum class WeatherType {
  Rain,
  Snow
};

inline constexpr float k_weather_intensity_light = 0.3F;
inline constexpr float k_weather_intensity_medium = 0.6F;
inline constexpr float k_weather_intensity_heavy = 0.9F;

struct RainSettings {
  bool enabled = false;
  WeatherType type = WeatherType::Rain;
  float cycle_duration = 300.0F;
  float active_duration = 60.0F;
  float intensity = 0.5F;
  float fade_duration = 5.0F;
  float wind_strength = 0.0F;

  float wind_direction_deg = 45.0F;
};

[[nodiscard]] inline auto parse_weather_intensity(const QString& value,
                                                  float fallback) -> float {
  const QString normalized = value.trimmed().toLower();
  if (normalized == QStringLiteral("light")) {
    return k_weather_intensity_light;
  }
  if (normalized == QStringLiteral("medium")) {
    return k_weather_intensity_medium;
  }
  if (normalized == QStringLiteral("heavy")) {
    return k_weather_intensity_heavy;
  }
  bool parsed = false;
  const float numeric = normalized.toFloat(&parsed);
  return parsed ? std::clamp(numeric, 0.0F, 1.0F) : fallback;
}

[[nodiscard]] inline auto weather_intensity_name(float intensity) -> const char* {
  const float midpoint_light_medium =
      (k_weather_intensity_light + k_weather_intensity_medium) * 0.5F;
  const float midpoint_medium_heavy =
      (k_weather_intensity_medium + k_weather_intensity_heavy) * 0.5F;
  if (intensity < midpoint_light_medium) {
    return "light";
  }
  if (intensity < midpoint_medium_heavy) {
    return "medium";
  }
  return "heavy";
}

[[nodiscard]] inline auto
weather_wind_vector(float wind_direction_deg) noexcept -> QVector3D {
  const float radians = wind_direction_deg * std::numbers::pi_v<float> / 180.0F;
  return {std::sin(radians), 0.0F, std::cos(radians)};
}

struct FogZone {
  float x = 0.0F;
  float z = 0.0F;

  float y = 0.0F;
  float width = 10.0F;
  float height = 10.0F;
  float density = 0.6F;
};

[[nodiscard]] inline auto
undead_zone_fog(float world_x, float world_z, float radius, float density) -> FogZone {
  FogZone fog;
  fog.x = world_x;
  fog.z = world_z;
  fog.width = std::max(1.0F, radius * 2.0F);
  fog.height = fog.width;
  fog.density = std::clamp(density, 0.0F, 1.0F);
  return fog;
}

struct ScoutedArea {
  float x = 0.0F;
  float z = 0.0F;
  float radius = 0.0F;
};

struct AmbienceZone {
  QString id;
  QString bed;
  QString night_bed;
  float x = 0.0F;
  float z = 0.0F;
  float radius = 25.0F;
  float fade = 10.0F;
  std::vector<std::pair<float, float>> polygon;
};

struct MapDefinition {
  QString name;
  GridDefinition grid;
  CameraDefinition camera;
  std::vector<UnitSpawn> spawns;
  std::vector<TerrainFeature> terrain;
  std::vector<RiverSegment> rivers;
  std::vector<Lake> lakes;
  std::vector<RoadSegment> roads;
  std::vector<Bridge> bridges;
  std::vector<StructureEntry> structures;
  std::vector<WorldProp> world_props;
  std::vector<UndeadZone> undead_zones;
  std::vector<RockfallTrap> rockfall_traps;
  std::vector<RaftCrossing> rafts;

  std::vector<FordCrossing> fords;

  bool hill_rockfall_caches = true;
  bool field_defences = false;
  bool arena_games = false;
  std::vector<Forest> forests;
  std::vector<Farmland> farmland;
  std::vector<Landmark> landmarks;
  std::vector<FogZone> fog_zones;
  std::vector<AmbienceZone> ambience_zones;
  std::vector<ScoutedArea> scouted_areas;
  BiomeSettings biome;
  CoordSystem coordSystem = CoordSystem::Grid;
  int max_troops_per_player = 250;
  VictoryConfig victory;
  RainSettings rain;
  Game::Wildlife::WildlifeSettings wildlife;
  TimeOfDay time_of_day = TimeOfDay::Day;
  EnvironmentDefinition environment;
  Game::Systems::ResourceAmounts starting_resources{};
};

} // namespace Game::Map
