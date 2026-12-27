#pragma once

#include <QVector3D>

#include "render/entity/armoury.h"
#include "render/entity/building_state.h"

namespace Render::GL {

class BuildingArchetypeDesc;

struct BarracksGrounds {
  QVector3D parade_centre{-2.85F, 0.0F, 0.20F};
  float parade_half_x{0.92F};
  float parade_half_z{1.30F};
  QVector3D smithy_centre{-0.20F, 0.0F, -2.25F};
};

// The sand the recruits drill on.
inline constexpr float k_parade_floor = 0.077F;

// Where things stand in the smithy, measured from its middle. The smith works behind
// his anvil with his back to the open.
namespace BarracksSmithy {
inline constexpr float k_forge_scale = 0.45F;
inline constexpr float k_anvil_scale = 0.574F;
inline constexpr QVector3D k_forge{-0.34F, 0.0F, 0.02F};
inline constexpr QVector3D k_bellows{-0.80F, 0.10F, 0.02F};
inline constexpr QVector3D k_anvil{0.16F, 0.0F, -0.10F};
inline constexpr QVector3D k_smith{0.16F, 0.0F, -0.50F};
inline constexpr QVector3D k_tub{0.52F, 0.0F, 0.06F};
inline constexpr float k_tub_height = 0.30F;
inline constexpr float k_hearth = Armoury::k_forge_bed * k_forge_scale;
inline constexpr float k_anvil_face = Armoury::k_anvil_top * k_anvil_scale;
inline constexpr float k_flue_top = 1.42F;
} // namespace BarracksSmithy

void add_barracks_grounds(BuildingArchetypeDesc& desc,
                          const Dress::Style& style,
                          const BarracksGrounds& grounds,
                          BuildingState state);

} // namespace Render::GL
