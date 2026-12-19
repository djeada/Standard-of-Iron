#pragma once

#include <QVector3D>

// The Arena and the headless replay use the same pairs of lanes. Each lane
// fields one full-strength company of each participating troop type.
namespace Arena::FormationComparisons {

inline constexpr int k_duration_seconds = 8;

namespace Volley {
inline constexpr char k_id[] = "formation_compare_shield_wall";
inline constexpr QVector3D k_front{-7.0F, 0.0F, -3.5F};
inline constexpr QVector3D k_rear{7.0F, 0.0F, -3.5F};
inline constexpr QVector3D k_west_archers{-7.0F, 0.0F, 3.5F};
inline constexpr QVector3D k_east_archers{7.0F, 0.0F, 3.5F};
} // namespace Volley

namespace March {
inline constexpr char k_id[] = "formation_compare_testudo";
inline constexpr int k_start_seconds = 4;
inline constexpr QVector3D k_guarded_start{-7.0F, 0.0F, -8.0F};
inline constexpr QVector3D k_open_start{7.0F, 0.0F, -8.0F};
inline constexpr QVector3D k_guarded_goal{-7.0F, 0.0F, 8.0F};
inline constexpr QVector3D k_open_goal{7.0F, 0.0F, 8.0F};
} // namespace March

} // namespace Arena::FormationComparisons
