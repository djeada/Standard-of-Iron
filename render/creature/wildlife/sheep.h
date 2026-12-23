#pragma once

#include <cstdint>

namespace Render::Wildlife {

enum class SheepRole : std::uint8_t {
  Wool = 1,
  WoolLight,
  WoolShade,
  WoolGrubby,
  Face,
  Hoof,
  Nose,
  Eye,
  Count = Eye
};

} // namespace Render::Wildlife
