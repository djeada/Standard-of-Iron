#pragma once

#include <QMatrix4x4>
#include <QVector3D>

#include "game/units/spawn_type.h"

namespace Render::GL {
class ISubmitter;

void submit_upgrade_effect(ISubmitter& out,
                           const QMatrix4x4& view,
                           const QVector3D& ground,
                           Game::Units::SpawnType type,
                           float radius,
                           float progress,
                           bool reduced_motion);

} // namespace Render::GL
