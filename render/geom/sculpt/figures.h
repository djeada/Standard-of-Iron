#pragma once

#include <QVector3D>

#include <functional>
#include <utility>
#include <vector>

#include "render/geom/sculpt/mesh.h"
#include "render/geom/sculpt/plinth.h"

// The monuments a map's statues are carved as. Every figure stands on y = 0,
// looks along +x and has its right hand at +z.
namespace Render::GL::Sculpt {

struct Figure {
  std::vector<Carving> carvings;
  // Thin or sharp pieces that are laid out by hand.
  std::function<void(Mesh&, const Field&)> fittings;
  Plinth plinth;
  // Statue units per figure unit; figures are described life-size.
  float size{1.0F};

  void add(Field shape,
           const QVector3D& low,
           const QVector3D& high,
           float grain,
           int triangles,
           Material material = Material::Stone,
           float least = 0.0F) {
    carvings.push_back(
        {std::move(shape), low, high, grain, triangles, material, least});
  }

  // A rough shape for one of the fittings, so that it throws some shade.
  void stand_in(Field shape, const QVector3D& low, const QVector3D& high) {
    add(std::move(shape), low, high, 0.01F, 0);
  }
};

[[nodiscard]] auto orator_figure() -> Figure;
[[nodiscard]] auto minerva_figure() -> Figure;
[[nodiscard]] auto guardian_figure() -> Figure;
[[nodiscard]] auto victory_figure() -> Figure;
[[nodiscard]] auto wolf_figure() -> Figure;
[[nodiscard]] auto baal_figure() -> Figure;
[[nodiscard]] auto priest_figure() -> Figure;
[[nodiscard]] auto tanit_figure() -> Figure;
[[nodiscard]] auto stela_figure() -> Figure;
[[nodiscard]] auto lion_figure() -> Figure;
[[nodiscard]] auto elephant_figure() -> Figure;
[[nodiscard]] auto colossus_figure() -> Figure;

} // namespace Render::GL::Sculpt
