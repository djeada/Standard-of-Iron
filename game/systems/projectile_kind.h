#pragma once

#include <cstdint>

namespace Game::Systems {

enum class ProjectileKind : std::uint8_t {
  Arrow = 0,
  Fireball,
  CursedArrow,
  Stone,
  FlamingStone,
  SlingStone,
  Javelin,
  // A philosopher's: a spark thrown by hand, and the sky answers where it lands.
  Thunderbolt
};

[[nodiscard]] constexpr auto
is_shieldable_missile(ProjectileKind kind) noexcept -> bool {
  return kind == ProjectileKind::Arrow || kind == ProjectileKind::CursedArrow ||
         kind == ProjectileKind::SlingStone || kind == ProjectileKind::Javelin;
}

[[nodiscard]] constexpr auto
is_cast_projectile_kind(ProjectileKind kind) noexcept -> bool {
  switch (kind) {
  case ProjectileKind::Fireball:
  case ProjectileKind::Thunderbolt:
    return true;
  case ProjectileKind::SlingStone:
  case ProjectileKind::Javelin:
  case ProjectileKind::Arrow:
  case ProjectileKind::CursedArrow:
  case ProjectileKind::Stone:
  case ProjectileKind::FlamingStone:
    return false;
  }
  return false;
}

[[nodiscard]] constexpr auto
is_incendiary_projectile_kind(ProjectileKind kind) noexcept -> bool {
  switch (kind) {
  case ProjectileKind::Fireball:
  case ProjectileKind::FlamingStone:
    return true;
  case ProjectileKind::Thunderbolt:
  case ProjectileKind::SlingStone:
  case ProjectileKind::Javelin:
  case ProjectileKind::Arrow:
  case ProjectileKind::CursedArrow:
  case ProjectileKind::Stone:
    return false;
  }
  return false;
}

// Bursts where it lands instead of finding one body.
[[nodiscard]] constexpr auto is_area_spell_kind(ProjectileKind kind) noexcept -> bool {
  return kind == ProjectileKind::Fireball || kind == ProjectileKind::Thunderbolt;
}

} // namespace Game::Systems
