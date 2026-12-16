#pragma once

#include <QVector3D>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

#include "render/geom/mesh.h"

namespace Render::GL {

class RenderArchetypeBuilder;

// Paths are measured on the horse in bind space. The resulting mesh is local
// to the attachment frame, shared by static baking and direct submission.
auto make_tack_strap(std::span<const QVector3D> path,
                     const QVector3D& origin,
                     const QVector3D& width_axis,
                     float width,
                     float thickness,
                     std::size_t fixed_segments = 0U) -> std::unique_ptr<Mesh>;

auto bridle_ring(float side) -> QVector3D;

auto make_breastcollar(float width) -> std::unique_ptr<Mesh>;
auto make_girth(float side) -> std::unique_ptr<Mesh>;

void add_saddle_seat(RenderArchetypeBuilder& builder,
                     std::uint8_t slot,
                     float half_width,
                     float half_length,
                     float arch_height);

} // namespace Render::GL
