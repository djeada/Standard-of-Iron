#include <QMatrix4x4>
#include <QVector2D>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <map>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_extrusion.h"
#include "render/entity/building_outlines.h"
#include "render/entity/town_dress.h"
#include "render/frame/material_classification.h"
#include "render/frame/render_archetype.h"
#include "render/geom/mesh.h"

namespace {

using namespace Render::GL;

const QVector3D k_stone{0.84F, 0.82F, 0.74F};

using Place = std::tuple<long, long, long>;

auto place_of(const QVector3D& at) -> Place {
  const auto whole = [](float value) {
    return std::lround(value * 5000.0F);
  };
  return {whole(at.x()), whole(at.y()), whole(at.z())};
}

struct Facet {
  std::array<QVector3D, 3> corners;
  std::array<QVector3D, 3> normals;

  [[nodiscard]] auto facing() const -> QVector3D {
    return QVector3D::crossProduct(corners[1] - corners[0], corners[2] - corners[0]);
  }
};

auto facets_of(const BuildingArchetypeDesc& desc) -> std::vector<Facet> {
  const RenderArchetype archetype =
      build_building_archetype(desc, BuildingState::Normal);
  std::vector<Facet> facets;
  for (const auto& draw : archetype.lods[0].draws) {
    const auto& vertices = draw.mesh->get_vertices();
    const auto& indices = draw.mesh->get_indices();
    const QMatrix4x4 upright = draw.local_model.inverted().transposed();
    for (std::size_t i = 0; i + 2U < indices.size(); i += 3U) {
      Facet facet;
      for (std::size_t corner = 0; corner < 3U; ++corner) {
        const auto& vertex = vertices[indices[i + corner]];
        const auto& at = vertex.position;
        const auto& way = vertex.normal;
        facet.corners[corner] = draw.local_model.map(QVector3D(at[0], at[1], at[2]));
        facet.normals[corner] =
            upright.mapVector(QVector3D(way[0], way[1], way[2])).normalized();
      }
      facets.push_back(facet);
    }
  }
  return facets;
}

auto points_of(const BuildingArchetypeDesc& desc) -> std::vector<QVector3D> {
  std::vector<QVector3D> points;
  for (const Facet& facet : facets_of(desc)) {
    points.insert(points.end(), facet.corners.begin(), facet.corners.end());
  }
  return points;
}

auto has(const std::vector<QVector3D>& points, const QVector3D& at) -> bool {
  return std::any_of(points.begin(), points.end(), [&](const QVector3D& point) {
    return (point - at).lengthSquared() < 1.0e-6F;
  });
}

auto area_of(const BuildingOutline& outline) -> float {
  float twice = 0.0F;
  for (std::size_t i = 0; i < outline.size(); ++i) {
    const QVector2D& a = outline[i];
    const QVector2D& b = outline[(i + 1U) % outline.size()];
    twice += (a.x() * b.y()) - (a.y() * b.x());
  }
  return std::abs(twice) * 0.5F;
}

auto sections() -> std::vector<std::pair<std::string, BuildingOutline>> {
  const std::array ways{Outline::Opening{-0.8F, -0.2F, 0.7F},
                        Outline::Opening{0.1F, 0.7F, 0.7F}};
  return {
      {"steps",
       {{0.0F, 0.0F},
        {1.2F, 0.0F},
        {1.2F, 0.3F},
        {0.8F, 0.3F},
        {0.8F, 0.6F},
        {0.4F, 0.6F},
        {0.4F, 0.9F},
        {0.0F, 0.9F}}},
      {"arcade", Outline::wall(-1.0F, 1.0F, 0.0F, 1.0F, ways, Outline::Head::Arch)},
      {"battered",
       Outline::wall(-1.0F, 1.0F, 0.0F, 1.0F, ways, Outline::Head::Battered)},
      {"surround", Outline::surround(ways[0], 0.0F, 0.08F, Outline::Head::Arch)},
      {"cavetto", Outline::cavetto({.face = 0.5F, .foot = 1.0F, .height = 0.2F})},
      {"cavetto the other way",
       Outline::cavetto({.face = -0.5F, .out = -1.0F, .foot = 1.0F, .height = 0.2F})},
      {"cyma", Outline::cyma({.face = 0.5F, .foot = 1.0F, .height = 0.2F})},
      {"corbel", Outline::corbel(0.0F, 0.4F, 0.0F, 0.6F)},
      {"vault", Outline::heap({0.0F, 0.0F}, 0.5F, 0.2F)}};
}

TEST(BuildingExtrusion, NearbyProfilesKeepTheirOwnCorners) {
  const auto profile = [](float y) {
    const BuildingOutline outline{
        {-1.0F, -1.0F}, {1.0F, -1.0F}, {1.0F, 1.0F}, {0.0F, y}, {-1.0F, 1.0F}};
    return building_extrusion_mesh(outline, 2, {1.0F, 1.0F, 1.0F}, 0.0F);
  };
  const auto* first = profile(0.49998F);
  const auto* second = profile(0.50002F);
  ASSERT_NE(first, nullptr);
  ASSERT_NE(second, nullptr);
  EXPECT_EQ(first, profile(0.49998F));
  EXPECT_NE(first, second);
  const auto& corners = second->get_vertices();
  EXPECT_TRUE(std::any_of(corners.begin(), corners.end(), [](const auto& corner) {
    return std::abs(corner.position[1] - 0.50002F) < 1.0e-6F;
  }));
}

TEST(BuildingExtrusion, EverySectionMakesAClosedBodyThatFacesOutwards) {
  constexpr float k_length = 4.6F;
  struct Finish {
    std::string name;
    std::uint8_t material;
    float mitre;
  };
  const std::array finishes{Finish{"sharp", k_building_material_wood, 0.0F},
                            Finish{"worn", k_building_material_stone, 0.0F},
                            Finish{"mitred", k_building_material_stone, 1.0F},
                            Finish{"mitred inwards", k_building_material_stone, -1.0F}};
  for (const auto& [name, section] : sections()) {
    for (const int axis : {0, 1, 2}) {
      for (const Finish& finish : finishes) {
        SCOPED_TRACE(name + " along " + std::to_string(axis) + " " + finish.name);
        BuildingArchetypeDesc desc("extrusion");
        desc.set_material(finish.material);
        desc.add_extrusion(
            section, {axis, -0.5F, k_length - 0.5F, finish.mitre}, k_stone);

        std::map<std::pair<Place, Place>, int> edges;
        float volume = 0.0F;
        int turned_in = 0;
        for (const Facet& facet : facets_of(desc)) {
          const auto& [a, b, c] = facet.corners;
          volume += QVector3D::dotProduct(a, QVector3D::crossProduct(b, c)) / 6.0F;
          const QVector3D facing = facet.facing();
          for (std::size_t i = 0; i < 3U; ++i) {
            const Place from = place_of(facet.corners[i]);
            const Place to = place_of(facet.corners[(i + 1U) % 3U]);
            if (from != to) {
              ++edges[{from, to}];
              --edges[{to, from}];
            }
            // Not normalized(): Qt takes so small a facet for no facet at all.
            const float size = facing.length();
            if (size > 1.0e-6F &&
                QVector3D::dotProduct(facing, facet.normals[i]) < 0.35F * size) {
              ++turned_in;
            }
          }
        }
        EXPECT_EQ(turned_in, 0);
        EXPECT_TRUE(std::all_of(edges.begin(), edges.end(), [](const auto& edge) {
          return edge.second == 0;
        }));
        if (finish.mitre == 0.0F) {
          const float whole = area_of(section) * k_length;
          EXPECT_NEAR(volume, whole, whole * 0.05F);
        }
      }
    }
  }
}

TEST(BuildingExtrusion, ItMeasuresWhatItsSectionAndItsRunSay) {
  BuildingArchetypeDesc desc("measure");
  desc.set_material(k_building_material_stone);
  desc.add_extrusion({{2.0F, 1.0F}, {3.0F, 1.0F}, {3.0F, 1.5F}, {2.5F, 2.0F}},
                     {0, -4.0F, -1.0F},
                     k_stone);
  QVector3D low(100.0F, 100.0F, 100.0F);
  QVector3D high = -low;
  for (const Facet& facet : facets_of(desc)) {
    for (const QVector3D& corner : facet.corners) {
      for (int i = 0; i < 3; ++i) {
        low[i] = std::min(low[i], corner[i]);
        high[i] = std::max(high[i], corner[i]);
      }
    }
  }
  EXPECT_LT((low - QVector3D(-4.0F, 1.0F, 2.0F)).length(), 1.0e-3F);
  EXPECT_LT((high - QVector3D(-1.0F, 2.0F, 3.0F)).length(), 1.0e-3F);
}

TEST(BuildingExtrusion, TheFourSidesOfACrownMeetAtTheirCorners) {
  constexpr float k_half = 0.7F;
  for (const Outline::Head head : {Outline::Head::Arch, Outline::Head::Battered}) {
    BuildingArchetypeDesc desc("crown");
    Dress::add_crown(
        desc, head, {.foot = {}, .half_x = k_half, .half_z = k_half}, k_stone);
    const std::vector<QVector3D> points = points_of(desc);
    ASSERT_FALSE(points.empty());
    // At every height at which the moulding bends, it is a full square.
    for (const QVector3D& point : points) {
      const float reach = std::max(std::abs(point.x()), std::abs(point.z()));
      if (reach < k_half - 1.0e-3F) {
        continue;
      }
      for (const float x : {-reach, reach}) {
        for (const float z : {-reach, reach}) {
          EXPECT_TRUE(has(points, {x, point.y(), z})) << reach << " at " << point.y();
        }
      }
    }
  }
}

TEST(BuildingExtrusion, ATurnedDescriptionTakesAllItsPartsWithIt) {
  BuildingArchetypeDesc desc("turned");
  for (const int axis : {0, 1, 2}) {
    desc.add_extrusion(
        {{0.2F, 0.3F}, {0.9F, 0.3F}, {0.7F, 1.1F}}, {axis, 0.1F, 0.8F}, k_stone);
  }
  desc.add_extrusion(
      Outline::cavetto({.face = 0.5F, .foot = 1.0F}), {0, -0.4F, 0.6F, 1.0F}, k_stone);
  desc.add_box({0.5F, 0.1F, 1.2F}, {0.3F, 0.1F, 0.2F}, k_stone);
  desc.add_rotated_box(
      {-0.5F, 0.4F, 0.7F}, {0.3F, 0.1F, 0.2F}, {25.0F, 0.0F, 0.0F}, k_stone);
  desc.add_rotated_box(
      {-0.5F, 0.4F, -0.7F}, {0.3F, 0.1F, 0.2F}, {0.0F, 40.0F, 15.0F}, k_stone);
  const std::vector<QVector3D> before = points_of(desc);
  desc.turn_to_minus_x();
  const std::vector<QVector3D> after = points_of(desc);
  ASSERT_EQ(before.size(), after.size());
  for (const QVector3D& point : before) {
    EXPECT_TRUE(has(after, {-point.z(), point.y(), point.x()}))
        << point.x() << " " << point.y() << " " << point.z();
  }
}

} // namespace
