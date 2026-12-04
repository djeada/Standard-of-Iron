#pragma once

#include <QVector3D>

#include <cstdint>
#include <optional>
#include <span>

namespace Engine::Core {
class World;
using EntityID = std::uint64_t;
} // namespace Engine::Core
namespace Render::GL {
class FrameSubmitter;
class DrawResources;
} // namespace Render::GL

namespace Render::GL {

void render_patrol_flags(
    FrameSubmitter* renderer,
    const DrawResources* resources,
    Engine::Core::World& world,
    const std::optional<QVector3D>& preview_waypoint = std::nullopt);

// What a selected troop or builder still has to do when the player queued
// orders with Shift: a dashed line from it through its current goal (or build
// site) and every queued point, with a ring and a post at each queued stop.
void render_queued_marches(FrameSubmitter* renderer,
                           const DrawResources* resources,
                           Engine::Core::World& world,
                           std::span<const Engine::Core::EntityID> selected);

void render_commander_rally_flags(
    FrameSubmitter* renderer,
    const DrawResources* resources,
    Engine::Core::World* world,
    int preview_owner_id,
    const std::optional<QVector3D>& preview_pos = std::nullopt);

} // namespace Render::GL
