#include "render/entity/nations/roman/tenement_authoring.h"

#include "render/entity/plaza_authoring.h"
#include "render/entity/tenement_authoring.h"
#include "render/entity/town_dress.h"

namespace Render::GL::Roman {

auto build_tenement_desc(BuildingState state, int variant) -> BuildingArchetypeDesc {
  static const TenementLook k_look{
      .name_prefix = "roman_tenement_variant_",
      .dress = Dress::roman_style(),
      .goods = roman_plaza_look().goods,
  };
  return Render::GL::build_tenement_desc(k_look, state, variant);
}

auto tenement_vent(int variant) -> QVector3D {
  return Render::GL::tenement_vent(Dress::roman_style(), variant);
}

} // namespace Render::GL::Roman
