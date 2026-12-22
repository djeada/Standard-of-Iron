#pragma once

namespace Engine::Core {
struct BuildingComponent;
struct TransformComponent;
struct UnitComponent;
} // namespace Engine::Core

namespace Render::GL {

struct FrameSubmitter;

// Fire on a building that is alight: flames standing on its roof and licking up
// its walls, the smoke above them and the light they throw.
void render_structure_flames(FrameSubmitter& renderer,
                             const Engine::Core::UnitComponent& unit,
                             const Engine::Core::TransformComponent& transform,
                             const Engine::Core::BuildingComponent* building,
                             float strength,
                             float animation_time);

} // namespace Render::GL
