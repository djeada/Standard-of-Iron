#pragma once

#include <cstdint>

namespace Render::Wildlife {

// The shader treats the numbers from the face on like those of the other animals.
enum class SheepRole : std::uint8_t {
  Wool = 1,
  WoolLight,
  Face = 5,
  Hoof,
  Nose,
  Eye,
  Count = Eye
};

} // namespace Render::Wildlife
