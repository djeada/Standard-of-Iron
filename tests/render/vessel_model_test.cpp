#include <QVector3D>

#include <algorithm>
#include <gtest/gtest.h>
#include <limits>

#include "game/visuals/vessels.h"
#include "render/entity/building_archetype_desc.h"
#include "render/entity/dock_authoring.h"
#include "render/entity/dock_ship.h"
#include "render/geom/mesh.h"

namespace {

namespace Vessels = Game::Visuals::Vessels;
using Render::GL::BuildingState;

struct Bounds {
  QVector3D low{1.0e9F, 1.0e9F, 1.0e9F};
  QVector3D high{-1.0e9F, -1.0e9F, -1.0e9F};
};

auto bounds_of(const Render::GL::BuildingArchetypeDesc& desc) -> Bounds {
  Bounds bounds;
  const auto archetype =
      Render::GL::build_building_archetype(desc, BuildingState::Normal);
  for (const auto& draw :
       archetype.lods[static_cast<std::size_t>(Render::GL::RenderArchetypeLod::Full)]
           .draws) {
    if (draw.mesh == nullptr) {
      continue;
    }
    for (const auto& vertex : draw.mesh->get_vertices()) {
      const QVector3D point = draw.local_model.map(
          QVector3D(vertex.position[0], vertex.position[1], vertex.position[2]));
      for (int axis = 0; axis < 3; ++axis) {
        bounds.low[axis] = std::min(bounds.low[axis], point[axis]);
        bounds.high[axis] = std::max(bounds.high[axis], point[axis]);
      }
    }
  }
  return bounds;
}

class VesselModel : public ::testing::TestWithParam<Vessels::Kind> {};

TEST_P(VesselModel, IsDrawnWithinTheRoomTheHarbourKeepsForIt) {
  const auto kind = GetParam();
  const auto lines = Vessels::lines_of(kind);
  for (const auto* look :
       {&Render::GL::roman_dock_look(), &Render::GL::carthage_dock_look()}) {
    SCOPED_TRACE(look->vessel_prefix);
    const auto drawn = bounds_of(Render::GL::build_vessel_desc(*look, kind, false));
    EXPECT_LE(drawn.high.x(), lines.half_length + lines.past_bow);
    EXPECT_GE(drawn.low.x(), -(lines.half_length + lines.past_stern));
    EXPECT_LE(drawn.high.z(), lines.half_beam + lines.past_sea_side);
    EXPECT_GE(drawn.low.z(), -(lines.half_beam + lines.past_quay_side));
    EXPECT_LT(drawn.low.y(), 0.0F) << "the hull goes down into the water";
  }
}

TEST_P(VesselModel, LiesOnItsLinesWithoutTakingRoomFromItsNeighbours) {
  const auto kind = GetParam();
  const auto lines = Vessels::lines_of(kind);
  for (const auto* look :
       {&Render::GL::roman_dock_look(), &Render::GL::carthage_dock_look()}) {
    SCOPED_TRACE(look->vessel_prefix);
    const auto afloat = bounds_of(Render::GL::build_vessel_desc(*look, kind, false));
    const auto moored = bounds_of(Render::GL::build_vessel_desc(*look, kind, true));
    EXPECT_LT(moored.low.z(), afloat.low.z()) << "its lines go ashore";
    EXPECT_FLOAT_EQ(moored.high.z(), afloat.high.z());
    EXPECT_LE(moored.high.x(), lines.half_length + lines.past_bow);
    EXPECT_GE(moored.low.x(), -(lines.half_length + lines.past_stern));
  }
}

INSTANTIATE_TEST_SUITE_P(EveryKind, VesselModel, ::testing::ValuesIn(Vessels::k_kinds));

} // namespace
