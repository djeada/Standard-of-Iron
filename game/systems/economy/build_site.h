#pragma once

#include <QVector3D>

#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "core/entity.h"
#include "systems/ground_verdict.h"
#include "systems/navigation/wall_network_service.h"
#include "systems/site_keep_out.h"

namespace Engine::Core {
class World;
}

namespace Game::Systems {

enum class SiteAccess : std::uint8_t {
  Reachable,

  CutOff,

  Unknown,
};

[[nodiscard]] auto site_access_on_foot(float from_x,
                                       float from_z,
                                       float site_x,
                                       float site_z) -> SiteAccess;

using SiteAcceptor = std::function<bool(float x, float z)>;

[[nodiscard]] auto
assess_ground(const Engine::Core::World& world,
              const std::string& building_type,
              float x,
              float z,
              Engine::Core::EntityID ignore_entity_id = 0,
              float facing_degrees = 0.0F,
              std::span<const Engine::Core::EntityID> crew = {}) -> GroundVerdict;

struct FortificationSite {
  WallAppearance appearance;
  std::vector<Engine::Core::EntityID> replaced;
  GroundVerdict verdict = GroundVerdict::Occupied;
  bool blocked_by_troops = false;

  [[nodiscard]] auto valid() const -> bool {
    return verdict == GroundVerdict::Clear && !blocked_by_troops;
  }
};

[[nodiscard]] auto
assess_fortification_site(Engine::Core::World& world,
                          int owner_id,
                          NationID nation_id,
                          WallGridPosition target,
                          bool gate,
                          float rotation_y,
                          std::span<const Engine::Core::EntityID> crew,
                          Engine::Core::EntityID site_id = 0) -> FortificationSite;

[[nodiscard]] auto
find_clear_site(const Engine::Core::World& world,
                const std::string& building_type,
                const QVector3D& wanted,
                float search_radius,
                float facing_degrees = 0.0F,
                std::span<const Engine::Core::EntityID> crew = {},
                std::span<const SiteKeepOut> keep_out = {},
                bool clear_of_troops = false,
                const SiteAcceptor& acceptable = {}) -> std::optional<QVector3D>;

// True when troops stand on the footprint. Troops of `yielding_owner` that can
// walk do not count: the builder's own men step aside when the work is ordered
// (see troops_to_step_aside / step_aside_point) instead of refusing the site.
[[nodiscard]] auto troops_stand_on(const Engine::Core::World& world,
                                   const std::string& building_type,
                                   float x,
                                   float z,
                                   float facing_degrees,
                                   std::span<const Engine::Core::EntityID> crew,
                                   bool replacing_walls = false,
                                   int yielding_owner = -1) -> bool;

// The walking troops of `owner_id` standing on the footprint, crew excluded.
[[nodiscard]] auto
troops_to_step_aside(const Engine::Core::World& world,
                     const std::string& building_type,
                     float x,
                     float z,
                     float facing_degrees,
                     std::span<const Engine::Core::EntityID> crew,
                     int owner_id) -> std::vector<Engine::Core::EntityID>;

// Where a troop at `from` should walk to clear the footprint: straight out
// through the nearest edge, its own clearance plus a margin beyond it.
[[nodiscard]] auto step_aside_point(const Engine::Core::World& world,
                                    const std::string& building_type,
                                    float x,
                                    float z,
                                    float facing_degrees,
                                    Engine::Core::EntityID unit_id) -> QVector3D;

[[nodiscard]] auto wall_ground_probe(const Engine::Core::World& world) -> GroundProbe;

} // namespace Game::Systems
