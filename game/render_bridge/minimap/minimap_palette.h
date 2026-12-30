#pragma once

#include <QColor>

#include <algorithm>

namespace Game::Map::Minimap {

struct Pigment {
  float r = 0.0F;
  float g = 0.0F;
  float b = 0.0F;

  constexpr void lay(const Pigment& over, float amount) {
    r += (over.r - r) * amount;
    g += (over.g - g) * amount;
    b += (over.b - b) * amount;
  }

  [[nodiscard]] constexpr auto under(const Pigment& over,
                                     float amount) const -> Pigment {
    Pigment result = *this;
    result.lay(over, amount);
    return result;
  }

  [[nodiscard]] constexpr auto rgb() const -> QRgb {
    return qRgb(static_cast<int>(r + 0.5F),
                static_cast<int>(g + 0.5F),
                static_cast<int>(b + 0.5F));
  }

  [[nodiscard]] auto ink(int alpha = 255) const -> QColor {
    QColor color = QColor::fromRgb(rgb());
    color.setAlpha(alpha);
    return color;
  }
};

// The minimap is a picture painted on bare plaster. Land in sight has its full
// colour, land that is remembered is a thin wash of it, and what nobody has seen
// yet is still plaster. The light falls from the upper left.
namespace Palette {

constexpr Pigment PLASTER{178, 164, 134};

constexpr Pigment GRASS_LUSH{138, 156, 96};
constexpr Pigment GRASS_DRY{158, 164, 82};
constexpr Pigment GRASS_FERTILE{142, 160, 91};
constexpr Pigment GRASS_ALPINE{147, 161, 118};
constexpr Pigment GROUND_ROCKY{175, 150, 109};
constexpr Pigment ARENA_SAND{214, 184, 128};

constexpr Pigment FIELD{205, 181, 108};
constexpr Pigment ROCK{168, 156, 140};
constexpr Pigment SNOW{222, 225, 222};
constexpr Pigment WOOD{94, 119, 57};
constexpr Pigment WOOD_LIT{128, 150, 78};
constexpr Pigment WATER_DEEP{63, 135, 147};
constexpr Pigment WATER_SHALLOW{125, 183, 178};
constexpr Pigment ROAD{216, 202, 166};
constexpr Pigment CURSED{112, 96, 132};

constexpr Pigment SUNLIGHT{255, 246, 220};
constexpr Pigment SHADOW{62, 74, 80};

constexpr Pigment ROOF{216, 161, 124};
constexpr Pigment STONE{230, 219, 198};
constexpr Pigment NEUTRAL{207, 197, 178};

constexpr Pigment RIM_FRIEND{255, 252, 242};
constexpr Pigment RIM_FOE{31, 26, 28};
constexpr Pigment RIM_COVER{190, 226, 132};
constexpr Pigment RIM_SELECTED{255, 221, 92};
constexpr Pigment CONTESTED{214, 122, 32};
constexpr Pigment FIRE_EDGE{112, 34, 14};
constexpr Pigment FIRE{240, 112, 28};
constexpr Pigment FIRE_HEART{255, 224, 130};

} // namespace Palette

// All widths are given in this unit, a 240th of the picture, so that the minimap
// looks the same on every screen.
[[nodiscard]] constexpr auto stroke_unit(int image_width) -> float {
  return std::max(1.0F, static_cast<float>(image_width) / 240.0F);
}

} // namespace Game::Map::Minimap
