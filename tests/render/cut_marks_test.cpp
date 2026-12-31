#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <vector>

#include "game/core/component.h"
#include "game/core/world.h"
#include "render/creature/cut_marks.h"
#include "render/entity/combat_dust_renderer.h"
#include "render/scene/scene_renderer.h"

namespace {

using Cuts = Engine::Core::CutMarksPresentationComponent;
using Engine::Core::RpgContactOutcome;
using Engine::Core::StruckMatter;
using Render::Creature::packed_cut;
using Render::Creature::packed_cuts;

// What assets/shaders/include/body_cuts.glsl makes of a packed cut.
auto unpacked(float packed) -> Cuts::Cut {
  float const drawn = (std::fmod(packed, 16.0F) - 1.0F) / 14.0F;
  float rest = std::floor(packed / 16.0F);
  float const slant = std::fmod(rest, 32.0F) * 180.0F / 32.0F;
  rest = std::floor(rest / 32.0F);
  float const height = std::fmod(rest, 128.0F) * 2.2F / 127.0F;
  return {.bearing_degrees = std::floor(rest / 128.0F) * 360.0F / 128.0F,
          .height = height,
          .slant_degrees = slant,
          .drawn = drawn};
}

auto apart(float one, float other, float round) -> float {
  float const gap = std::abs(std::remainder(one - other, round));
  return gap;
}

TEST(CutMarks, TheShaderReadsBackWhatWasPacked) {
  for (float bearing = -180.0F; bearing <= 180.0F; bearing += 22.5F) {
    for (float slant = -180.0F; slant <= 180.0F; slant += 30.0F) {
      for (float const height : {0.4F, 1.1F, 1.9F}) {
        for (float const drawn : {0.0F, 0.6F, 1.0F}) {
          Cuts::Cut const cut{.bearing_degrees = bearing,
                              .height = height,
                              .slant_degrees = slant,
                              .drawn = drawn};
          float const packed = packed_cut(cut);
          ASSERT_GE(packed, 1.0F) << "nought means that there is no cut";
          ASSERT_LT(packed, 16777216.0F) << "a float cannot hold this one exactly";
          ASSERT_FLOAT_EQ(packed, std::floor(packed));
          auto const read = unpacked(packed);
          EXPECT_LT(apart(read.bearing_degrees, bearing, 360.0F), 1.5F);
          EXPECT_LT(apart(read.slant_degrees, slant, 180.0F), 3.0F);
          EXPECT_NEAR(read.height, height, 0.01F);
          EXPECT_NEAR(read.drawn, drawn, 0.04F);
        }
      }
    }
  }
}

TEST(CutMarks, AnUnhurtManHasNoneAndThePlacesFillInTurn) {
  EXPECT_TRUE(packed_cuts(nullptr).isNull());
  Cuts marks;
  EXPECT_TRUE(packed_cuts(&marks).isNull());
  marks.add({.height = 1.0F, .drawn = 1.0F});
  marks.add({.height = 1.4F, .drawn = 1.0F});
  auto const packed = packed_cuts(&marks);
  EXPECT_GT(packed.x(), 0.0F);
  EXPECT_GT(packed.y(), 0.0F);
  EXPECT_EQ(packed.z(), 0.0F);
  EXPECT_EQ(packed.w(), 0.0F);
}

struct LooseningCapture final : Render::GL::Renderer {
  std::vector<QVector3D> pieces;
  int sparks{0};

  void spatter(const QVector3D&,
               const QVector3D& color,
               float,
               float,
               float,
               const QVector3D&,
               float) override {
    pieces.push_back(color);
  }
  void metal_spark(const QVector3D&,
                   const QVector3D&,
                   float,
                   float,
                   float,
                   const QVector3D&) override {
    ++sparks;
  }
};

void draw_contact(LooseningCapture& renderer,
                  StruckMatter matter,
                  RpgContactOutcome outcome) {
  Engine::Core::World world;
  world.create_entity()
      ->add_component<Engine::Core::RpgContactPresentationComponent>()
      ->add({.y = 1.0F,
             .way_x = 1.0F,
             .height = 1.0F,
             .age = 0.02F,
             .outcome = outcome,
             .matter = matter});
  Render::GL::render_combat_dust(&renderer, nullptr, &world);
}

TEST(WeaponContacts, NobodyBleedsAndOnlyStruckMetalThrowsSparks) {
  LooseningCapture man;
  draw_contact(man, StruckMatter::Flesh, RpgContactOutcome::Damage);
  ASSERT_EQ(man.pieces.size(), 1U);
  EXPECT_LT(man.pieces.front().x(), 1.5F * man.pieces.front().y())
      << "a man loses plaster and paint, and nothing red";
  EXPECT_EQ(man.sparks, 0) << "a body does not glow";

  LooseningCapture bone;
  draw_contact(bone, StruckMatter::Bone, RpgContactOutcome::Damage);
  ASSERT_EQ(bone.pieces.size(), 1U);
  EXPECT_EQ(bone.sparks, 0);

  LooseningCapture shield;
  draw_contact(shield, StruckMatter::Flesh, RpgContactOutcome::Block);
  EXPECT_TRUE(shield.pieces.empty()) << "nobody was hit";
  EXPECT_EQ(shield.sparks, 1);

  LooseningCapture iron;
  draw_contact(iron, StruckMatter::Iron, RpgContactOutcome::Damage);
  EXPECT_TRUE(iron.pieces.empty());
  EXPECT_EQ(iron.sparks, 1);

  LooseningCapture wall;
  draw_contact(wall, StruckMatter::Scenery, RpgContactOutcome::Block);
  EXPECT_EQ(wall.pieces.size(), 1U) << "stone gives up chips";
  EXPECT_EQ(wall.sparks, 1);

  LooseningCapture air;
  draw_contact(air, StruckMatter::Flesh, RpgContactOutcome::Dodge);
  EXPECT_TRUE(air.pieces.empty());
  EXPECT_EQ(air.sparks, 0);
}

} // namespace
