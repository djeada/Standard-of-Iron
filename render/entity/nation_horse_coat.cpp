#include "render/entity/nation_horse_coat.h"

#include <QVector3D>

#include "render/creature/horse/dimensions.h"
#include "render/math/creature_math_utils.h"

namespace Render::GL {

void apply_nation_horse_coat(Game::Systems::NationID nation,
                             std::uint32_t seed,
                             HorseVariant& variant) {
  const float tone = Render::Creature::hash01(seed ^ 0xC047U);
  if (nation != Game::Systems::NationID::Carthage) {
    variant.coat_color *= 0.72F + tone * 1.28F;
    variant.muzzle_color *= 0.85F + tone * 0.55F;
    return;
  }
  variant.coat_kind = HorseCoatKind::DappleGrey;
  variant.coat_color = QVector3D(0.70F, 0.66F, 0.58F) * (0.78F + tone * 0.38F);
  variant.mane_color = QVector3D(0.20F, 0.18F, 0.16F) * (0.72F + tone * 0.56F);
  variant.tail_color = variant.mane_color;
  variant.muzzle_color = QVector3D(0.34F, 0.30F, 0.27F);
}

} // namespace Render::GL
