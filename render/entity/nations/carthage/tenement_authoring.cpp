#include "render/entity/nations/carthage/tenement_authoring.h"

#include "render/entity/plaza_authoring.h"
#include "render/entity/tenement_authoring.h"
#include "render/entity/town_dress.h"

namespace Render::GL::Carthage {

auto build_tenement_desc(BuildingState state, int variant) -> BuildingArchetypeDesc {
  static const TenementLook k_look{
      .name_prefix = "carthage_tenement_variant_",
      .dress = Dress::carthage_style(),
      .goods = carthage_plaza_look().goods,
  };
  return Render::GL::build_tenement_desc(k_look, state, variant);
}

auto tenement_vent(int variant) -> QVector3D {
  return Render::GL::tenement_vent(Dress::carthage_style(), variant);
}

} // namespace Render::GL::Carthage
