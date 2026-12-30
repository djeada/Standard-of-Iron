#pragma once

#include <QVector3D>

#include <cstdint>
#include <span>
#include <string_view>

namespace Game::Map {
class TerrainService;
}

namespace Render::GL {

struct DrawContext;
class ISubmitter;

enum class AmbientRole : std::uint8_t {
  Stand,
  Weave,
  Kneel,
  Haggle,
  Stroll,
  Porter,
  Spectator,
};

struct AmbientPerson {
  AmbientRole role{AmbientRole::Stand};
  std::span<const QVector3D> route;
  QVector3D facing{0.0F, 0.0F, 0.0F};

  AmbientRole linger{AmbientRole::Stand};

  bool priest{false};
  // The player deals with him, so he is there at every quality.
  bool serves{false};
  // Every point lies on a built floor or tier. A sidestep or a terrain
  // adjustment could put this person through the masonry.
  bool on_structure{false};
};

struct WalkSurface {
  float min_x{0.0F};
  float max_x{0.0F};
  float min_z{0.0F};
  float max_z{0.0F};
  float top{0.0F};
};

// The building's footing in its local frame (mesh units), from the
// foundation table. Callers name their own building type, so villagers off
// the footing stand on the terrain without the renderer reading the entity.
struct AmbientFooting {
  bool known{false};
  float center_x{0.0F};
  float center_z{0.0F};
  float half_width{0.0F};
  float half_depth{0.0F};

  [[nodiscard]] auto contains(const QVector3D& local) const -> bool;
};

// The world height a villager's feet rest on. A building sits at the terrain
// height under its centre, so on a slope the ground beside it rises above that
// plane on the uphill side and falls away downhill: villagers placed on the
// plane sank to the shins or hung in the air. Off the footing they stand on
// the terrain; on it, on the floor or on terrain poking through it, whichever
// is higher. `local` is the point in the building's frame, `on_plane` the
// same point on the building's ground plane in world space.
[[nodiscard]] auto ambient_ground_height(const Game::Map::TerrainService* terrain,
                                         const AmbientFooting& footing,
                                         const QVector3D& local,
                                         const QVector3D& on_plane) -> float;

// Only the first step is supported by the threshold. Beyond it use the
// street below the actor, even when it falls away from the building.
[[nodiscard]] auto doorstep_ground_height(const Game::Map::TerrainService* terrain,
                                          const QVector3D& point,
                                          float building_base,
                                          float distance_out) -> float;

void submit_ambient_people(const DrawContext& ctx,
                           ISubmitter& out,
                           bool carthage,
                           std::span<const AmbientPerson> people,
                           std::span<const WalkSurface> surfaces = {},
                           std::string_view building_type = {});

void submit_arena_spectators(const DrawContext& ctx,
                             ISubmitter& out,
                             std::uint32_t bay_seed);

} // namespace Render::GL
