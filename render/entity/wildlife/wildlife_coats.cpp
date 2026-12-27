#include "render/entity/wildlife/wildlife_coats.h"

#include <initializer_list>
#include <utility>

#include "render/creature/wildlife/monkey.h"
#include "render/creature/wildlife/sheep.h"
#include "render/creature/wildlife/wolf.h"
#include "render/entity/wildlife/wildlife_draw_state.h"

namespace Render::GL::Wildlife {

namespace {

using Render::Creature::Pipeline::CreatureKind;
using Render::Wildlife::MonkeyRole;
using Render::Wildlife::SheepRole;
using Render::Wildlife::WolfRole;

template <typename Role>
auto coat_of(std::initializer_list<std::pair<Role, QVector3D>> colours)
    -> WildlifeVariant {
  WildlifeVariant coat;
  for (auto const& [role, colour] : colours) {
    coat.roles[static_cast<std::size_t>(role) - 1U] = colour;
  }
  coat.role_count = static_cast<std::uint8_t>(Role::Count);
  return coat;
}

auto sheep_wool(const QVector3D& base, float breed) -> QVector3D {
  if (breed > 0.88F) {
    return mixed(
        mixed(base, {0.24F, 0.21F, 0.20F}, 0.72F), {0.73F, 0.69F, 0.61F}, 0.36F);
  }
  if (breed > 0.70F) {
    return mixed(
        mixed(base, {0.50F, 0.42F, 0.33F}, 0.42F), {0.73F, 0.69F, 0.61F}, 0.36F);
  }
  float const value = QVector3D::dotProduct(base, {0.299F, 0.587F, 0.114F});
  return mixed(
      mixed({value, value, value}, {0.94F, 0.85F, 0.70F}, 0.28F + (breed * 0.46F)),
      {0.83F, 0.83F, 0.82F},
      0.36F);
}

auto sheep_coat(const QVector3D& base, std::uint32_t seed) -> WildlifeVariant {
  float const breed = hash_unit_float(seed, 17U);
  bool const coloured = breed > 0.70F;
  QVector3D const wool = sheep_wool(base, breed);
  QVector3D const shade =
      mixed(tinted(wool, 0.66F),
            coloured ? QVector3D(0.32F, 0.28F, 0.24F) : QVector3D(0.44F, 0.40F, 0.35F),
            0.34F);
  QVector3D const face = coloured || hash_unit_float(seed, 23U) < 0.50F
                             ? mixed({0.19F, 0.16F, 0.15F},
                                     {0.30F, 0.25F, 0.21F},
                                     hash_unit_float(seed, 29U))
                             : mixed(wool, {0.40F, 0.33F, 0.27F}, 0.82F);
  return coat_of<SheepRole>(
      {{SheepRole::Wool, wool},
       {SheepRole::WoolLight, mixed(tinted(wool, 1.10F), {0.97F, 0.97F, 0.96F}, 0.16F)},
       {SheepRole::WoolShade, mixed(wool, shade, 0.62F)},
       {SheepRole::WoolGrubby, mixed(shade, {0.46F, 0.39F, 0.28F}, 0.60F)},
       {SheepRole::Face, face},
       {SheepRole::Hoof, mixed(face, {0.15F, 0.13F, 0.12F}, 0.62F)},
       {SheepRole::Nose, mixed(face, {0.08F, 0.07F, 0.07F}, 0.65F)},
       {SheepRole::Eye, {0.07F, 0.06F, 0.05F}}});
}

auto wolf_fur(const QVector3D& base, float morph) -> QVector3D {
  if (morph < 0.30F) {
    return mixed(base, {0.42F, 0.36F, 0.30F}, 0.50F);
  }
  return morph > 0.86F ? mixed(base, {0.21F, 0.21F, 0.22F}, 0.60F) : base;
}

auto wolf_coat(const QVector3D& base, std::uint32_t seed) -> WildlifeVariant {
  QVector3D const fur = wolf_fur(base, hash_unit_float(seed, 31U));
  return coat_of<WolfRole>(
      {{WolfRole::Fur, fur},
       {WolfRole::Saddle, mixed(fur, {0.15F, 0.15F, 0.16F}, 0.46F)},
       {WolfRole::Pale, mixed(fur, {0.80F, 0.78F, 0.73F}, 0.58F)},
       {WolfRole::Cream, mixed(fur, {0.88F, 0.86F, 0.80F}, 0.62F)},
       {WolfRole::Limb, mixed(fur, {0.70F, 0.64F, 0.55F}, 0.34F)},
       {WolfRole::Paw, mixed(fur, {0.26F, 0.25F, 0.24F}, 0.40F)},
       {WolfRole::Nose, {0.07F, 0.065F, 0.07F}},
       {WolfRole::Eye, {0.09F, 0.07F, 0.05F}},
       {WolfRole::Iris, {0.86F, 0.64F, 0.16F}}});
}

auto monkey_coat(const QVector3D& base, std::uint32_t seed) -> WildlifeVariant {
  QVector3D const fur = mixed(
      base,
      mixed({0.73F, 0.53F, 0.27F}, {0.47F, 0.42F, 0.34F}, hash_unit_float(seed, 41U)),
      0.82F);
  QVector3D const face =
      mixed({0.92F, 0.65F, 0.51F}, {0.73F, 0.47F, 0.38F}, hash_unit_float(seed, 43U));
  return coat_of<MonkeyRole>(
      {{MonkeyRole::Fur, fur},
       {MonkeyRole::Back, mixed(fur, {0.27F, 0.21F, 0.14F}, 0.45F)},
       {MonkeyRole::Pale, mixed(fur, {0.86F, 0.80F, 0.68F}, 0.60F)},
       {MonkeyRole::Face, face},
       {MonkeyRole::Hand, mixed(face, {0.24F, 0.18F, 0.16F}, 0.62F)},
       {MonkeyRole::Lip, {0.23F, 0.10F, 0.09F}},
       {MonkeyRole::Eye, {0.036F, 0.024F, 0.018F}},
       {MonkeyRole::Iris, {0.65F, 0.36F, 0.10F}},
       {MonkeyRole::Ruff, mixed(fur, {0.97F, 0.89F, 0.71F}, 0.74F)},
       {MonkeyRole::Brow, mixed(fur, {0.20F, 0.13F, 0.09F}, 0.66F)},
       {MonkeyRole::Nose, mixed(face, {0.50F, 0.18F, 0.16F}, 0.48F)},
       {MonkeyRole::Glint, {1.0F, 0.96F, 0.86F}}});
}

} // namespace

auto wildlife_coat(CreatureKind kind,
                   const QVector3D& base,
                   std::uint32_t seed) -> WildlifeVariant {
  switch (kind) {
  case CreatureKind::Wolf:
    return wolf_coat(base, seed);
  case CreatureKind::Monkey:
    return monkey_coat(base, seed);
  default:
    return sheep_coat(base, seed);
  }
}

} // namespace Render::GL::Wildlife
