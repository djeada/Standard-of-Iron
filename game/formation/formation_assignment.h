#pragma once

#include <QVector3D>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace Game::Formation::planning {

[[nodiscard]] auto
min_cost_assignment(const std::vector<std::vector<float>>& cost) -> std::vector<int>;

// The index of the place each troop should take so that the army walks little and
// nobody passes his neighbour. Troops only trade places with others of their kind.
[[nodiscard]] auto
nearest_places(const std::vector<QVector3D>& troops,
               const std::vector<QVector3D>& places,
               const std::vector<std::uint64_t>& kinds) -> std::vector<std::size_t>;

} // namespace Game::Formation::planning
