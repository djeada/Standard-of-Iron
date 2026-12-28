#pragma once

#include <cstdint>

namespace Render::Wildlife {

// A Barbary macaque: stocky, tailless, thick golden-grey coat, bare pink face. Coat and
// skin are one surface. Its tone runs from the darkest fur at 0 over the pale fur of
// the belly and the cheeks to bare skin at 1, and the shader finds the colour of the
// skin where every creature keeps its first one.
enum class MonkeyRole : std::uint8_t {
  Skin = 1,
  Coat,
  Dark,
  Eye,
  Iris,
  Glint,
  Count = Glint
};

} // namespace Render::Wildlife
