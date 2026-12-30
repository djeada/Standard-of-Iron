#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <string>

#include "render/entity/building_archetype_catalog.h"
#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_state.h"
#include "render/entity/city_landmark_authoring.h"
#include "render/entity/nation_motifs.h"

namespace {

using Render::GL::BuildingArchetypeDesc;
using Render::GL::BuildingState;
using Render::GL::BuildingStateMask;
namespace Motif = Render::GL::Motif;

} // namespace

TEST(NationMotifSurface, FindsTheTopOfWhateverStandsUnderAPoint) {
  BuildingArchetypeDesc desc("surface_probe");
  desc.add_box(QVector3D(0.0F, 0.1F, 0.0F), QVector3D(1.0F, 0.1F, 1.0F), {});
  desc.add_box(QVector3D(0.5F, 0.6F, 0.0F), QVector3D(0.2F, 0.4F, 0.2F), {});

  desc.add_rotated_box(QVector3D(0.0F, 2.0F, 0.0F),
                       QVector3D(1.0F, 0.02F, 0.5F),
                       QVector3D(30.0F, 0.0F, 0.0F),
                       {});
  desc.add_cylinder(
      QVector3D(-0.6F, 0.2F, -0.6F), QVector3D(-0.6F, 0.9F, -0.6F), 0.1F, {});

  desc.add_box(QVector3D(0.0F, 3.0F, 0.0F),
               QVector3D(0.3F, 0.3F, 0.3F),
               {},
               BuildingStateMask::Damaged);

  EXPECT_FLOAT_EQ(Motif::surface_top(desc, -0.9F, 0.9F), 0.2F) << "the slab";
  EXPECT_FLOAT_EQ(Motif::surface_top(desc, 5.0F, 5.0F), 0.0F) << "nothing: the ground";
  EXPECT_FLOAT_EQ(Motif::surface_top(desc, -0.6F, -0.6F, 1.5F), 0.9F) << "the post";

  EXPECT_GT(Motif::surface_top(desc, 0.5F, 0.0F), 1.9F);
  EXPECT_FLOAT_EQ(Motif::surface_top(desc, 0.5F, 0.0F, 1.5F), 1.0F) << "the pier";

  const float high = Motif::surface_top(desc, 0.0F, 0.3F);
  const float low = Motif::surface_top(desc, 0.0F, -0.3F);
  EXPECT_NEAR(std::abs(high - low), 2.0F * 0.3F * std::tan(30.0F * 0.0174533F), 0.01F);

  const Motif::Setter whole(desc, BuildingState::Normal);
  const Motif::Setter damaged(desc, BuildingState::Damaged);
  EXPECT_LT(whole.at(0.0F, 0.0F).y(), 2.5F);
  EXPECT_FLOAT_EQ(damaged.at(0.0F, 0.0F).y(), 3.3F)
      << "an ornament is set down on the building as it stands in that state";
  EXPECT_GT(whole.highest(-1.0F, 1.0F, -1.0F, 1.0F).y(), 2.0F);
}

TEST(NationMotifs, EveryNationKeepsItsOwnFireAtItsOwnBuildings) {
  struct Expectation {
    const char* name;
    bool soul;
  };
  for (const Expectation& building : {Expectation{"roman_home", false},
                                      Expectation{"roman_barracks", false},
                                      Expectation{"roman_defense_tower", false},
                                      Expectation{"roman_marketplace", false},
                                      Expectation{"roman_temple", false},
                                      Expectation{"roman_dock_variant_0", false},
                                      Expectation{"carthage_home", true},
                                      Expectation{"carthage_barracks", true},
                                      Expectation{"carthage_defense_tower", true},
                                      Expectation{"carthage_marketplace", true},
                                      Expectation{"carthage_temple", true},
                                      Expectation{"carthage_dock_variant_0", true}}) {
    bool found = false;
    for (const auto& entry : Render::GL::building_archetype_catalog()) {
      if (entry.name != building.name) {
        continue;
      }
      found = true;
      const BuildingArchetypeDesc desc = entry.build(BuildingState::Normal);
      EXPECT_FALSE(desc.fires().empty())
          << building.name << " has lost its nation's fire";
      for (const auto& fire : desc.fires()) {
        EXPECT_EQ(fire.soul, building.soul)
            << building.name << " burns the other nation's fire";
      }
    }
    EXPECT_TRUE(found) << building.name << " is not in the bake catalog";
  }
}

TEST(NationMotifs, ColosseumBraziersMarkBothSidesOfEachIntactGate) {
  for (const auto& bay : Render::GL::k_colosseum_bays) {
    const auto desc = Render::GL::build_colosseum_desc(BuildingState::Normal, bay);
    if (bay.gate_side == 0) {
      EXPECT_TRUE(desc.fires().empty());
      continue;
    }
    ASSERT_EQ(desc.fires().size(), 1U);
    const auto& fire = desc.fires().front();
    EXPECT_FALSE(fire.soul);
    EXPECT_LT(fire.at.z(), 0.0F) << "the flame faces the sand";
    EXPECT_GT(fire.at.x() * static_cast<float>(bay.gate_side), fire.radius);
    for (const auto state : {BuildingState::Damaged, BuildingState::Destroyed}) {
      EXPECT_TRUE(Render::GL::build_colosseum_desc(state, bay).fires().empty());
    }
  }
}

TEST(NationMotifs, AFireIsAsBigAsItsBowl) {
  BuildingArchetypeDesc desc("fires");
  Motif::add_roman_tripod_fire(desc, QVector3D(0.0F, 0.0F, 0.0F), 2.0F);
  Motif::add_punic_incense_stand(desc, QVector3D(1.0F, 0.0F, 0.0F), 0.5F);
  ASSERT_EQ(desc.fires().size(), 2U);
  const auto& tripod = desc.fires()[0];
  const auto& stand = desc.fires()[1];
  EXPECT_FALSE(tripod.soul);
  EXPECT_TRUE(stand.soul);
  EXPECT_GT(tripod.at.y(), 0.5F) << "the flame starts at the rim of the bowl";
  EXPECT_GT(tripod.radius, 3.0F * stand.radius);

  desc.scale_uniformly(2.0F);
  desc.turn_to_minus_x();
  EXPECT_NEAR(desc.fires()[1].at.z(), 2.0F, 1.0e-4F) << "a fire goes with its stand";
}
