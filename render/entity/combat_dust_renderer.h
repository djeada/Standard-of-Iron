#pragma once
#include <QVector3D>

#include <unordered_map>
#include <vector>

#include "game/core/component_combat.h"
#include "game/core/entity.h"

namespace Engine::Core {
class World;
}

namespace Render::GL {
class FrameSubmitter;
class DrawResources;

void render_combat_dust(FrameSubmitter* renderer,
                        const DrawResources* resources,
                        Engine::Core::World* world);

void render_blood_stains(FrameSubmitter* renderer,
                         const DrawResources* resources,
                         Engine::Core::World* world);

} // namespace Render::GL
