#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <map>
#include <tuple>
#include <utility>

#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_cloth.h"
#include "render/entity/town_dress.h"
#include "render/geom/mesh.h"

namespace {

using namespace Render::GL;

constexpr Dress::Awning k_awning{.x0 = -0.5F,
                                 .x1 = 0.7F,
                                 .back = {0.0F, 1.0F},
                                 .front = {0.5F, 0.8F},
                                 .sag = 0.08F,
                                 .fall = 0.07F,
                                 .ties = 3,
                                 .seed = 4};

auto place_of(const Vertex& vertex) -> QVector3D {
  return {vertex.position[0], vertex.position[1], vertex.position[2]};
}

auto looseness(const Vertex& vertex) -> float {
  return std::floor((vertex.tex_coord[0] + 8.0F) / 16.0F) / 15.0F;
}

} // namespace

TEST(BuildingCloth, SinksBetweenItsPolesInsteadOfLyingFlat) {
  const BuildingSheet sheet = Dress::awning_sheet(k_awning);
  const Mesh* mesh = building_sheet_mesh(sheet, {}, false);
  float lowest = 0.0F;
  for (const Vertex& vertex : mesh->get_vertices()) {
    const QVector3D at = place_of(vertex);
    const float share = std::clamp(at.z() / 0.5F, 0.0F, 1.0F);
    if (at.z() < 0.45F) {
      lowest = std::max(lowest, 1.0F - (0.2F * share) - at.y());
    }
  }
  EXPECT_GT(lowest, 0.06F) << "a board, not a cloth";
}

TEST(BuildingCloth, StaysWhereItIsTiedAndMovesInBetween) {
  const BuildingSheet sheet = Dress::awning_sheet(k_awning);
  const Mesh* mesh = building_sheet_mesh(sheet, {}, false);
  float loosest = 0.0F;
  for (const Vertex& vertex : mesh->get_vertices()) {
    loosest = std::max(loosest, looseness(vertex));
    if (place_of(vertex).z() < 0.004F) {
      EXPECT_LT(looseness(vertex), 0.05F) << "the pegged edge would tear off the wall";
    }
  }
  EXPECT_GT(loosest, 0.6F) << "the wind would not move it";
  for (const QVector3D& tie : building_sheet_ties(sheet)) {
    float nearest = 1.0F;
    float loose = 1.0F;
    for (const Vertex& vertex : mesh->get_vertices()) {
      const float away = (place_of(vertex) - tie).length();
      if (away < nearest) {
        nearest = away;
        loose = looseness(vertex);
      }
    }
    EXPECT_LT(nearest, 0.01F);
    EXPECT_LT(loose, 0.05F) << "the cloth would pull away from its pole";
  }
}

TEST(BuildingCloth, HasNoHolesAndFacesOutwards) {
  const Mesh* mesh = building_sheet_mesh(Dress::awning_sheet(k_awning), {}, false);
  const auto& vertices = mesh->get_vertices();
  const auto& indices = mesh->get_indices();
  using Key = std::tuple<long, long, long>;
  const auto key = [&](unsigned index) {
    const QVector3D at = place_of(vertices[index]) * 20000.0F;
    return Key{std::lround(at.x()), std::lround(at.y()), std::lround(at.z())};
  };
  std::map<std::pair<Key, Key>, int> open;
  int turned_in = 0;
  for (std::size_t i = 0; i + 2U < indices.size(); i += 3U) {
    const QVector3D a = place_of(vertices[indices[i]]);
    const QVector3D facing =
        QVector3D::crossProduct(place_of(vertices[indices[i + 1U]]) - a,
                                place_of(vertices[indices[i + 2U]]) - a);
    const auto& way = vertices[indices[i]].normal;
    if (QVector3D::dotProduct(facing, {way[0], way[1], way[2]}) < 0.0F) {
      ++turned_in;
    }
    for (std::size_t corner = 0; corner < 3U; ++corner) {
      const Key from = key(indices[i + corner]);
      const Key to = key(indices[i + ((corner + 1U) % 3U)]);
      ++open[{from, to}];
      --open[{to, from}];
    }
  }
  EXPECT_EQ(turned_in, 0);
  EXPECT_TRUE(std::all_of(open.begin(), open.end(), [](const auto& edge) {
    return edge.second == 0;
  })) << "light falls through the edge of the cloth";
}

TEST(BuildingCloth, KeepsItsPlaceWhenABuildingIsTurnedAndScaled) {
  BuildingArchetypeDesc desc("cloth");
  desc.add_palette_cloth(Dress::awning_sheet(k_awning), 3);
  const QVector3D middle = desc.parts()[0].point_a;
  const QVector3D edge = middle + desc.parts()[0].sheet.front_to;
  desc.turn_to_minus_x();
  desc.scale_uniformly(2.0F);
  const auto& part = desc.parts()[0];
  const QVector3D now = part.point_a + part.sheet.front_to;
  EXPECT_LT((now - (QVector3D(-edge.z(), edge.y(), edge.x()) * 2.0F)).length(),
            1.0e-4F);
  EXPECT_NEAR(part.sheet.fall, k_awning.fall * 2.0F, 1.0e-5F);
}
