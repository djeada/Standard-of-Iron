#pragma once

#include <QVector2D>
#include <QVector3D>

#include <cstdint>
#include <deque>
#include <initializer_list>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "render/frame/render_archetype.h"
#include "render/geom/mesh.h"

namespace Render::GL {

// One cut across a part: where its middle lies, how far it reaches to either
// side in the plane the weapon is seen flat in, and how deep it is through it.
struct ForgeCut {
  QVector3D at;
  float reach{0.0F};
  float depth{0.0F};
};

enum class ForgeStock : std::uint8_t {
  Round, // grips, shafts, pommels, bow limbs
  Blade, // four bevels that meet in a ridge
  Band,  // flat on both faces, laid along the ridge of a blade
};

// A part as it is seen from the side: x across the weapon, y along it.
struct ForgedOutline {
  std::uint8_t slot{0};
  std::vector<QVector2D> points;
};

// A finished weapon: what the soldier holds, what lies on the ground and what
// the armoury draws flat are all read from here.
struct ForgedWeapon {
  std::vector<std::unique_ptr<Mesh>> meshes;
  RenderArchetype archetype;
  std::vector<ForgedOutline> outlines;
};

// Draws parts out of a row of cuts and welds those of one colour together.
// Every part is a closed solid whose faces look outwards.
class WeaponForge {
public:
  // `through` is the axis the weapon is seen flat along.
  explicit WeaponForge(const QVector3D& through)
      : m_through(through) {}

  void draw_out(std::uint8_t slot, ForgeStock stock, std::span<const ForgeCut> cuts);
  void
  draw_out(std::uint8_t slot, ForgeStock stock, std::initializer_list<ForgeCut> cuts) {
    draw_out(slot, stock, std::span<const ForgeCut>(cuts.begin(), cuts.size()));
  }
  // A round bead, flattened if its three half sizes differ.
  void bead(std::uint8_t slot, const QVector3D& at, const QVector3D& half_size);
  // Adds a mesh made elsewhere, moved by `offset`.
  void weld(std::uint8_t slot, const Mesh& mesh, const QVector3D& offset = {});

  [[nodiscard]] auto finish(const std::string& name) && -> ForgedWeapon;

private:
  struct Part {
    std::vector<Vertex> vertices;
    std::vector<unsigned int> indices;
  };

  QVector3D m_through;
  std::map<std::uint8_t, Part> m_parts;
  std::vector<ForgedOutline> m_outlines;
};

// Weapons are forged once per pattern and then shared by all who carry them.
template <typename Pattern, typename Smith>
auto forged_once(const Pattern& pattern, Smith smith) -> const ForgedWeapon& {
  static std::deque<std::pair<Pattern, ForgedWeapon>> armoury;
  for (const auto& [known, weapon] : armoury) {
    if (known == pattern) {
      return weapon;
    }
  }
  return armoury.emplace_back(pattern, smith(pattern)).second;
}

} // namespace Render::GL
