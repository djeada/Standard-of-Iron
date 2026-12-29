#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <gtest/gtest.h>
#include <string>
#include <vector>

#include "game/core/component_structures.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/building_roof.h"
#include "game/systems/nation_id.h"
#include "game/units/building_body.h"
#include "game/visuals/town_layout.h"
#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_state.h"
#include "render/entity/nations/carthage/home_authoring.h"
#include "render/entity/nations/carthage/tenement_authoring.h"
#include "render/entity/nations/roman/defense_tower_authoring.h"
#include "render/entity/nations/roman/home_authoring.h"
#include "render/entity/nations/roman/tenement_authoring.h"
#include "render/geom/mesh.h"

namespace {

namespace Town = Game::Visuals::Town;
using Game::Systems::BuildingCollisionRegistry;
using Game::Systems::NationID;
using Render::GL::BuildingArchetypeDesc;
using Render::GL::BuildingState;

template <typename Fn>
void for_each_triangle(const Render::GL::RenderArchetype& archetype, Fn&& fn) {
  for (auto const& draw :
       archetype.lods[static_cast<std::size_t>(Render::GL::RenderArchetypeLod::Full)]
           .draws) {
    if (draw.mesh == nullptr) {
      continue;
    }
    auto const& vertices = draw.mesh->get_vertices();
    auto const& indices = draw.mesh->get_indices();
    auto const corner = [&](std::size_t index) {
      auto const& at = vertices[indices[index]].position;
      return draw.local_model.map(QVector3D(at[0], at[1], at[2]));
    };
    for (std::size_t i = 0; i + 2 < indices.size(); i += 3) {
      fn(corner(i), corner(i + 1), corner(i + 2));
    }
  }
}

// The highest thing drawn over each spot of a building, in the units it is drawn in.
class HeightMap {
public:
  static constexpr int k_cells = 80;
  static constexpr float k_half = 1.25F;
  static constexpr float k_cell = 2.0F * k_half / k_cells;

  explicit HeightMap(const Render::GL::RenderArchetype& archetype) {
    m_top.fill(0.0F);
    for_each_triangle(
        archetype, [this](const QVector3D& a, const QVector3D& b, const QVector3D& c) {
          cover(a, b, c);
        });
  }

  static auto middle_of(int cell) -> float {
    return ((static_cast<float>(cell) + 0.5F) * k_cell) - k_half;
  }
  [[nodiscard]] auto at(int column, int row) const -> float {
    return m_top[static_cast<std::size_t>((row * k_cells) + column)];
  }
  // The highest within a palm's breadth: between the slats of a pergola is the pergola.
  [[nodiscard]] auto around(int column, int row) const -> float {
    float top = 0.0F;
    for (int z = std::max(0, row - 2); z <= std::min(k_cells - 1, row + 2); ++z) {
      for (int x = std::max(0, column - 2); x <= std::min(k_cells - 1, column + 2);
           ++x) {
        top = std::max(top, at(x, z));
      }
    }
    return top;
  }

private:
  static auto cell_of(float at) -> int {
    return std::clamp(
        static_cast<int>(std::floor((at + k_half) / k_cell)), 0, k_cells - 1);
  }

  void cover(const QVector3D& a, const QVector3D& b, const QVector3D& c) {
    float const area =
        ((b.x() - a.x()) * (c.z() - a.z())) - ((c.x() - a.x()) * (b.z() - a.z()));
    if (std::abs(area) < 1.0e-9F) {
      return;
    }
    for (int row = cell_of(std::min({a.z(), b.z(), c.z()}));
         row <= cell_of(std::max({a.z(), b.z(), c.z()}));
         ++row) {
      for (int column = cell_of(std::min({a.x(), b.x(), c.x()}));
           column <= cell_of(std::max({a.x(), b.x(), c.x()}));
           ++column) {
        float const x = middle_of(column) - a.x();
        float const z = middle_of(row) - a.z();
        float const v = ((x * (c.z() - a.z())) - ((c.x() - a.x()) * z)) / area;
        float const w = (((b.x() - a.x()) * z) - (x * (b.z() - a.z()))) / area;
        if (v < 0.0F || w < 0.0F || v + w > 1.0F) {
          continue;
        }
        float& top = m_top[static_cast<std::size_t>((row * k_cells) + column)];
        top = std::max(top, a.y() + (v * (b.y() - a.y())) + (w * (c.y() - a.y())));
      }
    }
  }

  std::array<float, static_cast<std::size_t>(k_cells) * k_cells> m_top{};
};

struct House {
  const char* name;
  NationID nation;
  const char* style;
  int variants;
  int (*variant_at)(float x, float z);
  BuildingArchetypeDesc (*draw)(BuildingState, int);
};

auto home_variant_at(float x, float z) -> int {
  return Town::home_visual_variant(Town::home_placement_seed(x, z, 0));
}

const std::array<House, 4> k_houses{{
    {"punic house",
     NationID::Carthage,
     "",
     Town::k_home_visual_variant_count,
     &home_variant_at,
     &Render::GL::Carthage::build_home_desc},
    {"punic tenement",
     NationID::Carthage,
     "tenement",
     Town::k_tenement_variant_count,
     &Town::tenement_visual_variant,
     &Render::GL::Carthage::build_tenement_desc},
    {"roman house",
     NationID::RomanRepublic,
     "",
     Town::k_home_visual_variant_count,
     &home_variant_at,
     &Render::GL::Roman::build_home_desc},
    {"roman tenement",
     NationID::RomanRepublic,
     "tenement",
     Town::k_tenement_variant_count,
     &Town::tenement_visual_variant,
     &Render::GL::Roman::build_tenement_desc},
}};

// A lot on which this variant is built.
auto lot_with(const House& house, int variant) -> Game::Systems::BuildingFootprint {
  Engine::Core::BuildingComponent building;
  building.original_nation_id = house.nation;
  building.visual_style = house.style;
  for (float x = 0.0F; x < 4000.0F; x += 7.5F) {
    if (house.variant_at(x, 0.0F) == variant) {
      return BuildingCollisionRegistry::describe_building(
          "home", x, 0.0F, 0.0F, &building);
    }
  }
  ADD_FAILURE() << "no lot has " << house.name << " " << variant;
  return {0.0F, 0.0F, 0.0F, 0.0F, 0, 0};
}

} // namespace

// The commander runs, climbs and vaults on what the registry says of a roof. It has
// to be the roof that is drawn, its parapets, rooms and awnings with it.
TEST(DrawnRoof, HousesAreSolidWhereTheyAreDrawn) {
  constexpr auto scale = Game::Units::building_spawn_scale("home");
  constexpr float k_level = 0.12F;
  constexpr float k_step = 0.45F;
  for (auto const& house : k_houses) {
    for (int variant = 0; variant < house.variants; ++variant) {
      SCOPED_TRACE(std::string(house.name) + " " + std::to_string(variant));
      auto const lot = lot_with(house, variant);
      auto const walls = Game::Systems::walls_of(lot);
      HeightMap const drawn(Render::GL::build_building_archetype(
          house.draw(BuildingState::Normal, variant), BuildingState::Normal));
      int spots = 0;
      int agree = 0;
      int through = 0;
      int on_air = 0;
      for (int row = 0; row < HeightMap::k_cells; ++row) {
        for (int column = 0; column < HeightMap::k_cells; ++column) {
          float const x =
              lot.center_x + (HeightMap::middle_of(column) * scale.horizontal);
          float const z = lot.center_z + (HeightMap::middle_of(row) * scale.horizontal);
          if (walls.overlap_depth(x, z, 0.0F) < 0.0F) {
            continue;
          }
          float const solid = Game::Systems::building_roof_height(lot, x, z);
          float const seen = drawn.at(column, row) * scale.vertical;
          float const near = drawn.around(column, row) * scale.vertical;
          ++spots;
          agree += seen - solid <= k_level && solid - near <= k_level ? 1 : 0;
          through += seen - solid > k_step ? 1 : 0;
          on_air += solid - near > k_step ? 1 : 0;
        }
      }
      ASSERT_GT(spots, 1000);
      auto const share = [spots](int count) {
        return 100.0F * static_cast<float>(count) / static_cast<float>(spots);
      };
      EXPECT_GT(share(agree), 90.0F);

      EXPECT_LT(share(through), 2.5F) << "he walks through what is drawn";
      EXPECT_LT(share(on_air), 1.0F) << "he stands on air";
    }
  }
}

// Look down on the roofs from the map camera. A different dye, window or
// chimney alone must not count as a different house.
TEST(DrawnRoof, RomanHomesHaveDistinctProfilesAndOpenCourts) {
  using Roof = Town::RomanHomeTraits::Roof;
  std::vector<HeightMap> roofs;
  for (int variant = 0; variant < Town::k_home_visual_variant_count; ++variant) {
    SCOPED_TRACE(variant);
    const auto desc =
        Render::GL::Roman::build_home_desc(BuildingState::Normal, variant);
    roofs.emplace_back(
        Render::GL::build_building_archetype(desc, BuildingState::Normal));
    const auto& drawn = roofs.back();
    const auto shape = Town::roman_home_traits(variant).roof;
    constexpr int mid = HeightMap::k_cells / 2;
    if (shape == Roof::Compluvium || shape == Roof::Garden) {
      EXPECT_LT(drawn.around(mid, mid), Town::RomanHomeLot::k_floor + 0.12F);
    }
    if (shape == Roof::Compluvium) {
      // The four planes fall towards the pool, including at the mitres.
      for (int side : {-1, 1}) {
        int const lip = mid + side * 16;
        int const edge = mid + side * 29;
        EXPECT_LT(drawn.at(mid, lip), drawn.at(mid, edge));
        EXPECT_LT(drawn.at(lip, mid), drawn.at(edge, mid));
        EXPECT_LT(drawn.at(lip, lip), drawn.at(edge, edge));
      }
    }
    for (int other = 0; other < variant; ++other) {
      SCOPED_TRACE(other);
      const auto& previous = roofs[static_cast<std::size_t>(other)];
      int different = 0;
      // Compare only the central two metres of the lot, excluding its yard.
      constexpr int span = 64;
      for (int row = mid - span / 2; row < mid + span / 2; ++row) {
        for (int col = mid - span / 2; col < mid + span / 2; ++col) {
          if (std::abs(drawn.at(col, row) - previous.at(col, row)) > 0.15F) {
            ++different;
          }
        }
      }
      EXPECT_GT(different, span * span / 10);
    }
  }
}

// Whoever jumps up to an awning or climbs beside a balcony meets what the registry
// says hangs there. Nothing bigger than a shutter may be drawn without it.
TEST(DrawnRoof, WhatHangsOverTheStreetIsWhereItIsDrawn) {
  constexpr auto scale = Game::Units::building_spawn_scale("home");
  constexpr float k_shutter = 0.20F;
  // A pole, a lamp or a shop's sign is no hindrance to anybody.
  constexpr float k_slight = 0.04F;
  constexpr float k_overhead = 1.0F;
  constexpr float k_near = 0.13F;
  for (auto const& house : k_houses) {
    if (std::string(house.style).empty()) {
      continue;
    }
    for (int variant = 0; variant < house.variants; ++variant) {
      SCOPED_TRACE(std::string(house.name) + " " + std::to_string(variant));
      auto const lot = lot_with(house, variant);
      auto const& walls = lot.roof.walls;
      auto const outside = [&walls](const QVector3D& at) {
        return std::abs(at.z() - walls.z) - walls.half_z;
      };
      std::array<float, 3> furthest{};
      for_each_triangle(
          Render::GL::build_building_archetype(
              house.draw(BuildingState::Normal, variant), BuildingState::Normal),
          [&](const QVector3D& a, const QVector3D& b, const QVector3D& c) {
            QVector3D const grown(scale.horizontal, scale.vertical, scale.horizontal);
            QVector3D const at = (a + b + c) / 3.0F * grown;
            if (outside(at) <= 0.0F || at.y() < k_overhead || at.y() > lot.roof.eave) {
              return;
            }
            float const area =
                QVector3D::crossProduct((b - a) * grown, (c - a) * grown).length() *
                0.5F;
            bool described = outside(at) < k_shutter || area < k_slight;
            for (std::size_t i = 0; i < lot.roof.hangings.size(); ++i) {
              auto const& hanging = lot.roof.hangings[i];
              if (hanging.top > 0.0F &&
                  std::abs(at.x() - hanging.plan.x) < hanging.plan.half_x + k_near &&
                  std::abs(at.z() - hanging.plan.z) < hanging.plan.half_z + k_near &&
                  at.y() > hanging.bottom - k_near && at.y() < hanging.top + k_near) {
                described = true;
                furthest[i] = std::max(furthest[i], outside(at));
              }
            }
            EXPECT_TRUE(described) << at.x() << " " << at.y() << " " << at.z();
          });
      for (std::size_t i = 0; i < lot.roof.hangings.size(); ++i) {
        auto const& hanging = lot.roof.hangings[i];
        if (hanging.top > 0.0F) {
          EXPECT_GT(furthest[i], (2.0F * hanging.plan.half_z) - k_near)
              << "nothing is drawn where hanging " << i << " is";
        }
      }
    }
  }
}

TEST(DrawnRoof, TheLookoutRoofIsWhereItIsDrawn) {
  constexpr auto scale = Game::Units::building_spawn_scale("defense_tower");
  constexpr float k_near = 0.13F;
  Engine::Core::BuildingComponent building;
  building.original_nation_id = NationID::RomanRepublic;
  auto const lot = BuildingCollisionRegistry::describe_building(
      "defense_tower", 0.0F, 0.0F, 0.0F, &building);
  auto const& tiles = lot.roof.hangings.front();
  float lowest = 100.0F;
  float widest = 0.0F;
  for_each_triangle(Render::GL::build_building_archetype(
                        Render::GL::Roman::build_tower_desc(BuildingState::Normal),
                        BuildingState::Normal),
                    [&](const QVector3D& a, const QVector3D& b, const QVector3D& c) {
                      for (auto const& corner : {a, b, c}) {
                        if (std::abs(corner.x()) > Town::TowerLot::k_roman.half &&
                            corner.y() > Town::TowerLot::k_roman.top + 0.5F) {
                          lowest = std::min(lowest, corner.y() * scale.vertical);
                          widest =
                              std::max(widest, std::abs(corner.x()) * scale.horizontal);
                        }
                      }
                    });
  EXPECT_NEAR(tiles.bottom, lowest, k_near);
  EXPECT_NEAR(tiles.plan.half_x, widest, k_near);
}
