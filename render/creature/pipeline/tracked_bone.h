#pragma once

#include <QVector3D>

#include <cstdint>
#include <optional>

namespace Render::Creature::Pipeline {

// Where one bone of an entity, a caster's hand say, was last drawn. Asking for
// it starts the tracking; a bone nobody asks for any more is forgotten. The
// first answer therefore comes one frame after the first question.
[[nodiscard]] auto tracked_bone(std::uint32_t entity_id,
                                std::uint16_t bone_index) -> std::optional<QVector3D>;

// Called once per rendered world, after all the questions of that frame.
void forget_unwatched_bones();

// The bone being tracked on this entity, if any.
[[nodiscard]] auto
watched_bone(std::uint32_t entity_id) -> std::optional<std::uint16_t>;
void place_tracked_bone(std::uint32_t entity_id, const QVector3D& world);

} // namespace Render::Creature::Pipeline
