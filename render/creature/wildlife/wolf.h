#pragma once

#include <cstdint>

namespace Render::Wildlife {

enum class WolfRole : std::uint8_t {
  Fur = 1,
  Saddle,
  Pale,
  Cream,
  Limb,
  Paw,
  Nose,
  Eye,
  Iris,
  Count = Iris
};

} // namespace Render::Wildlife
