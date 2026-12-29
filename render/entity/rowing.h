#pragma once

#include <QMatrix4x4>

#include <array>

#include "game/visuals/vessels.h"

namespace Render::GL {

struct RiggedCreatureCmd;

// Distances along the shaft from the thole, in the oar mesh's local coordinates.
inline constexpr float k_rowing_tip = 0.72F;
inline constexpr float k_rowing_grip = 0.02F - Game::Visuals::Vessels::k_oar_loom;

// Both oars of a bench in world space, left hand first.
using BenchOars = std::array<QMatrix4x4, 2>;

[[nodiscard]] auto rowing_oar(const QMatrix4x4& boat,
                              float bench,
                              float side,
                              float phase,
                              float effort) -> QMatrix4x4;

[[nodiscard]] auto rower_seat(const QMatrix4x4& boat, float bench) -> QMatrix4x4;

// After the row and rest clips have blended, close the hands around the actual handles.
void fit_rower(RiggedCreatureCmd& rower, const BenchOars& oars);

} // namespace Render::GL
