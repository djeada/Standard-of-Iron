#pragma once

#include <cstdint>

namespace Render::GL {
class Mesh;

enum class GatheredHair : std::uint8_t {
  Swept,
  Braided,
  Beaded,
  Tied,
  Wavy
};
} // namespace Render::GL

namespace Render::GL::Headwear {

auto hair_cap(bool minimal = false) -> Mesh*;
auto civilian_locks(bool wrapped, bool minimal = false) -> Mesh*;
auto gathered_hair(GatheredHair style, bool minimal = false) -> Mesh*;
auto hair_jewellery(bool beaded) -> Mesh*;
auto palla_veil(bool minimal = false) -> Mesh*;
auto palla_border() -> Mesh*;
auto turban_wraps(bool minimal = false) -> Mesh*;
auto turban_tail() -> Mesh*;

} // namespace Render::GL::Headwear
