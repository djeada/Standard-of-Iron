#include <algorithm>
#include <gtest/gtest.h>
#include <ranges>
#include <vector>

#include "game/systems/render_effects_frame.h"
#include "render/entity/spell_effects.h"
#include "render/frame/draw_resources.h"
#include "render/overlay/projectile_renderer.h"
#include "render/scene/scene_renderer.h"

using Render::GL::classify_projectile_relation;
using Render::GL::ProjectileRelation;
using Render::GL::ProjectileViewContext;

namespace {

struct FireCapture final : Render::GL::Renderer {
  std::vector<QVector3D> jet;
  std::vector<QVector3D> flames;
  int sparks{};

  void fireball(const QVector3D& at, const QVector3D&, float, float, float) override {
    jet.push_back(at);
  }
  void
  burning_flame(const QVector3D& at, const QVector3D&, float, float, float) override {
    flames.push_back(at);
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

TEST(FireballPresentationTest, HeavyFireFollowsTheArcFromTheMouthToTheMovingTip) {
  Game::Systems::RenderEffectsFrame frame;
  auto& shot = frame.projectiles.emplace_back();
  shot.kind = Game::Systems::ProjectileKind::Fireball;
  shot.scale = 3.4F;
  shot.start = {0.0F, 6.0F, 0.0F};
  shot.end = {8.0F, 0.0F, 0.0F};
  shot.arc_height = 0.2F;
  shot.progress = 0.5F;
  Render::GL::DrawResources resources;
  FireCapture renderer;
  Render::GL::render_projectiles(&renderer, &resources, frame);
  EXPECT_GT(renderer.sparks, 0);
  auto const full_size = renderer.jet.size();
  EXPECT_GT(full_size, 8U);
  EXPECT_NE(std::ranges::find(renderer.jet, shot.start), renderer.jet.end());
  EXPECT_NE(std::ranges::find(renderer.jet, QVector3D(4.0F, 3.2F, 0.0F)),
            renderer.jet.end());
  EXPECT_TRUE(
      std::ranges::all_of(renderer.jet, [](const auto& at) { return at.x() < 4.5F; }));

  ProjectileViewContext view;
  view.reduced_effects = true;
  renderer.sparks = 0;
  renderer.jet.clear();
  shot.progress = 0.95F;
  Render::GL::render_projectiles(&renderer, &resources, frame, &view);
  EXPECT_EQ(renderer.sparks, 0);
  EXPECT_LT(renderer.jet.size(), full_size);
  EXPECT_FALSE(renderer.jet.empty());
  EXPECT_TRUE(std::ranges::all_of(renderer.jet, [](const auto& at) {
    return at.x() > 4.0F;
  })) << "the jet should have detached from the jaws";
}

TEST(FireballPresentationTest, HeavyImpactFansOutInsideTheSplashBoundary) {
  Game::Systems::RenderEffectsFrame frame;
  auto& impact = frame.projectile_impacts.emplace_back();
  impact.kind = Game::Systems::ProjectileKind::Fireball;
  impact.position = {7.0F, 1.0F, 4.0F};
  impact.scale = 3.4F;
  impact.age = impact.lifetime * 0.5F;
  Render::GL::DrawResources resources;
  FireCapture renderer;
  Render::GL::render_projectiles(&renderer, &resources, frame);
  ASSERT_GE(renderer.flames.size(), 4U);
  for (auto const& flame : renderer.flames) {
    float const distance = (flame - impact.position).length();
    EXPECT_GT(distance, impact.scale * 0.5F);
    EXPECT_LT(distance, impact.scale);
  }
  renderer.flames.clear();
  impact.scale = 1.0F;
  Render::GL::render_projectiles(&renderer, &resources, frame);
  EXPECT_TRUE(renderer.flames.empty());
}

} // namespace

TEST(FireballPresentationTest, CastIsLoadedUntilTheProjectileLeavesTheHand) {
  using Render::GL::Spells::gather;
  EXPECT_FLOAT_EQ(gather(0.0F), 0.0F);
  EXPECT_FLOAT_EQ(gather(0.17F), 0.5F);
  EXPECT_FLOAT_EQ(gather(0.34F), 1.0F);
  EXPECT_FLOAT_EQ(gather(0.45F), 1.0F);
  EXPECT_FLOAT_EQ(gather(0.46F), 0.0F);
  EXPECT_FLOAT_EQ(gather(0.80F), 0.0F);
}

TEST(FireballPresentationTest, TrailSpacingStaysBoundedOnLongAndSteepShots) {
  using Render::GL::Spells::trail_step;
  for (float height : {0.0F, 8.0F, -8.0F}) {
    for (float range : {0.0F, 4.0F, 80.0F}) {
      QVector3D const delta(range, height, 0.0F);
      float const step = trail_step(delta, 3.0F);
      ASSERT_GT(step, 0.0F);
      for (float t : {0.0F, 0.5F, 1.0F - step}) {
        auto const point = [&](float u) {
          return delta * u + QVector3D(0.0F, 12.0F * u * (1.0F - u), 0.0F);
        };
        EXPECT_LE((point(t + step) - point(t)).length(), 0.1101F);
      }
    }
  }
}

TEST(FireballPresentationTest, ImpactKeepsItsFlashAndFadesToZeroBeforeRetirement) {
  using Render::GL::fireball_impact_envelope;
  EXPECT_FLOAT_EQ(fireball_impact_envelope(-0.1F), 1.0F);
  EXPECT_FLOAT_EQ(fireball_impact_envelope(0.0F), 1.0F);
  EXPECT_FLOAT_EQ(fireball_impact_envelope(0.25F), 1.0F);
  EXPECT_FLOAT_EQ(fireball_impact_envelope(1.0F), 0.0F);
  EXPECT_FLOAT_EQ(fireball_impact_envelope(1.1F), 0.0F);
  float previous = 1.0F;
  for (int frame = 1; frame <= 120; ++frame) {
    float const current = fireball_impact_envelope(frame / 120.0F);
    EXPECT_GE(current, 0.0F);
    EXPECT_LE(current, previous);
    EXPECT_LT(previous - current, 0.02F);
    previous = current;
  }
  EXPECT_LT(fireball_impact_envelope(0.99F), 0.001F);
}

TEST(ProjectileRelationTest, ArrowsShotByTheLocalPlayerAreOutgoing) {
  EXPECT_EQ(classify_projectile_relation(1, 1, 2), ProjectileRelation::Outgoing);
  EXPECT_EQ(classify_projectile_relation(1, 1, 0), ProjectileRelation::Outgoing);
}

TEST(ProjectileRelationTest, ArrowsAimedAtTheLocalPlayerAreIncoming) {
  EXPECT_EQ(classify_projectile_relation(1, 2, 1), ProjectileRelation::Incoming);
}

TEST(ProjectileRelationTest, EverythingElseIsNeutral) {
  EXPECT_EQ(classify_projectile_relation(1, 2, 3), ProjectileRelation::Neutral);
  EXPECT_EQ(classify_projectile_relation(1, 0, 0), ProjectileRelation::Neutral);
  EXPECT_EQ(classify_projectile_relation(0, 1, 2), ProjectileRelation::Neutral)
      << "spectators have no side";
}

TEST(ProjectileRelationTest, TheViewContextClassifiesOwnersResolvedAtPublishTime) {
  ProjectileViewContext view;
  view.local_owner_id = 1;

  EXPECT_EQ(view.relation_for_owners(1, 2), ProjectileRelation::Outgoing);
  EXPECT_EQ(view.relation_for_owners(2, 1), ProjectileRelation::Incoming);
  EXPECT_EQ(view.relation_for_owners(2, 3), ProjectileRelation::Neutral);
  EXPECT_EQ(view.relation_for_owners(0, 0), ProjectileRelation::Neutral)
      << "an unowned pair belongs to nobody";
}

TEST(ProjectileRelationTest, ASpectatorHasNoSide) {
  ProjectileViewContext spectator;
  spectator.local_owner_id = 0;
  EXPECT_EQ(spectator.relation_for_owners(1, 2), ProjectileRelation::Neutral)
      << "with no local owner the renderer must not guess";
}
