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

// The march the player laid out with Shift: a fine ring on the ground at each of its
// stops, for as long as the troops are selected.
void render_queued_stops(FrameSubmitter* renderer,
                         Engine::Core::World& world,
                         std::span<const Engine::Core::EntityID> selected);

void render_commander_rally_flags(
    FrameSubmitter* renderer,
    const DrawResources* resources,
    Engine::Core::World* world,
    int preview_owner_id,
    const std::optional<QVector3D>& preview_pos = std::nullopt);

} // namespace Render::GL
