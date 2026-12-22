#pragma once

#include <cstdint>

namespace Render::Wildlife {

// A Barbary macaque: stocky, tailless, thick golden-grey coat, bare pink face.
enum class MonkeyRole : std::uint8_t {
  Fur = 1,
  Back,
  Pale,
  Face,
  Hand,
  Lip,
  Eye,
  Iris,
  Count = Iris
};

} // namespace Render::Wildlife
