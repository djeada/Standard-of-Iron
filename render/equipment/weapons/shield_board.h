#pragma once

#include <QVector2D>
#include <QVector3D>

#include <cstdint>
#include <functional>

#include "render/equipment/weapons/shield_inlay.h"
#include "render/equipment/weapons/weapon_forge.h"

namespace Render::GL {

// A wooden shield: an oval board that bulges towards the enemy, and what is
// nailed to it. The face looks along z.
class ShieldBoard {
public:
  // How far forward the board lies at a point of it.
  using Depth = std::function<float(float x, float y)>;

  // `squareness` is 2 for an ellipse and grows as its corners fill out.
  ShieldBoard(const QVector2D& half_size, float squareness, Depth front, Depth back);

  [[nodiscard]] auto half_width_at(float y) const -> float;
  [[nodiscard]] auto face_point(float x, float y, float lift = 0.0F) const -> QVector3D;
  // A pen that paints on the face.
  [[nodiscard]] auto paint() const -> ShieldInlay;

  void forge_planks(WeaponForge& forge, std::uint8_t face, std::uint8_t back) const;
  // An edge binding from one angle round to another, in radians.
  void forge_rim(WeaponForge& forge,
                 std::uint8_t slot,
                 float thickness,
                 float from,
                 float to) const;
  // The barleycorn rib that runs from top to bottom.
  void forge_spine(WeaponForge& forge, std::uint8_t slot) const;
  // An iron strap across the rib, bent over the hollow for the hand.
  void forge_winged_boss(WeaponForge& forge,
                         std::uint8_t slot,
                         const QVector2D& half_size) const;

private:
  QVector2D m_half_size;
  float m_squareness;
  Depth m_front;
  Depth m_back;
};

} // namespace Render::GL
