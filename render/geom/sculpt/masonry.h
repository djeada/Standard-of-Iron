#pragma once

#include <QVector3D>

#include <functional>

#include "render/geom/sculpt/field.h"
#include "render/geom/sculpt/mesh.h"

// The parts broken buildings are put together from.
namespace Render::GL::Sculpt {

// A round fluted column on its base, standing at `foot` and `height` tall
// including the capital. `lean` tilts it.
struct Column {
  QVector3D foot;
  float height{1.45F};
  float radius{0.125F};
  bool capital{true};
  // Broken off at `height`, with a slanting fracture.
  bool broken{false};
  QVector3D lean{0.0F, 1.0F, 0.0F};
};

[[nodiscard]] auto column(const QVector3D& p, const Column& column) -> float;

// A drum of a fallen column lying on the ground, from `a` to `b`.
[[nodiscard]] auto fallen_drum(const QVector3D& p,
                               const QVector3D& a,
                               const QVector3D& b,
                               float radius) -> float;

// A slope laid with flat tiles and a round one over every joint. `origin` is
// where the ridge starts; `across` runs along it and `down` to the eaves.
struct TiledSlope {
  QVector3D origin;
  QVector3D across;
  QVector3D down;
  int columns{8};
  int rows{4};
  float width{0.130F};
  float course{0.210F};
  Material material{Material::Clay};
  // Whether the tile in a column and a row is still there. Empty means all are.
  std::function<bool(int column, int row)> laid;
};

void append_tiles(Mesh& mesh, const TiledSlope& slope);

// The round tiles that close a ridge from `a` to `b`.
void append_ridge_tiles(Mesh& mesh,
                        const QVector3D& a,
                        const QVector3D& b,
                        float radius,
                        int pieces,
                        Material material);

} // namespace Render::GL::Sculpt
