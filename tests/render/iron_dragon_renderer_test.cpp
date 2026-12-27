#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <variant>
#include <vector>

#include "game/core/component_presentation.h"
#include "game/core/entity.h"
#include "game/units/iron_dragon_geometry.h"
#include "render/creature/iron_dragon/rig.h"
#include "render/entity/iron_dragon_renderer.h"
#include "render/entity/registry.h"
#include "render/frame/draw_queue.h"
#include "render/frame/material_classification.h"
#include "render/frame/submitter.h"
#include "render/geom/mesh.h"

namespace {
using namespace Render::GL;

TEST(IronDragonRendererTest, WingsBeatAboveTerrainAndFireFollowsTheRelease) {
  namespace Dragon = Game::Units::IronDragonGeometry;
  EntityRendererRegistry registry;
  register_iron_dragon_renderer(registry);
  auto const draw = registry.get("troops/iron_sepulcher/iron_dragon");
  ASSERT_TRUE(draw);

  Engine::Core::StandaloneEntity dragon(1);
  auto* pose = dragon->add_component<Engine::Core::CreaturePresentationComponent>();
  pose->snapshot_valid = true;
  DrawContext ctx;
  ctx.entity = &dragon.entity();
  constexpr float ground = 4.F;
  ctx.model.translate(0, ground, 0);
  DrawQueue queue;
  QueueSubmitter out(&queue);

  // Sample a full flap. Only the wing tips reach this far out from the spine.
  float low = 100.F;
  float high = -100.F;
  float extent = 0.F;
  for (int i = 0; i < 12; ++i) {
    ctx.animation_time = i * .1F;
    queue.clear();
    draw(ctx, out);
    EXPECT_TRUE(queue.local_lights().empty());
    for (auto const& item : queue.items()) {
      auto const* part = std::get_if<MeshCmd>(&item);
      ASSERT_NE(part, nullptr);
      ASSERT_NE(part->mesh, nullptr);
      for (auto const& vertex : part->mesh->get_vertices()) {
        auto const& p = vertex.position;
        auto const world = part->model.map(QVector3D(p[0], p[1], p[2]));
        ASSERT_GT(world.y(), ground);
        extent = std::max(extent, (world - QVector3D(0, ground, 0)).length());
        if (std::abs(world.x()) > 2.5F) {
          low = std::min(low, world.y());
          high = std::max(high, world.y());
        }
      }
    }
  }
  EXPECT_GT(high - low, 1.5F);
  EXPECT_LT(extent, Dragon::k_cull_radius);

  queue.clear();
  pose->authored_action_running = true;
  pose->authored_action_phase = .46F;
  draw(ctx, out);
  ASSERT_FALSE(queue.local_lights().empty());
  QVector3D const muzzle(0, ground + Dragon::k_mouth_height, Dragon::k_mouth_forward);
  EXPECT_LT((queue.local_lights().front().position - muzzle).length(), .25F);

  queue.clear();
  pose->authored_action_running = false;
  draw(ctx, out);
  EXPECT_TRUE(queue.local_lights().empty());
}

TEST(IronDragonRendererTest, RingsCountDownOnTheCommittedGroundUntilRelease) {
  namespace Dragon = Game::Units::IronDragonGeometry;
  EntityRendererRegistry registry;
  register_iron_dragon_renderer(registry);
  auto const draw = registry.get("iron_dragon");
  ASSERT_TRUE(draw);
  Engine::Core::StandaloneEntity dragon(1);
  auto* pose = dragon->add_component<Engine::Core::CreaturePresentationComponent>();
  auto* breath = dragon->add_component<Engine::Core::SpecialAttackComponent>();
  breath->breath_target = QVector3D(15, 1, -7);
  breath->splash_radius = 2.8F;
  pose->snapshot_valid = true;
  pose->authored_action_running = true;
  DrawContext ctx;
  ctx.entity = &dragon.entity();
  ctx.model.translate(10, 2, -7);
  ctx.model.rotate(90, 0, 1, 0);
  DrawQueue queue;
  QueueSubmitter out(&queue);
  auto rings = [&](float phase) {
    queue.clear();
    pose->authored_action_phase = phase;
    draw(ctx, out);
    std::vector<GroundMarkerCmd> marks;
    for (auto const& item : queue.items()) {
      if (auto const* ring = std::get_if<GroundMarkerCmd>(&item)) {
        marks.push_back(*ring);
      }
    }
    return marks;
  };
  auto const warning = rings(Dragon::k_breath_release * .5F);
  ASSERT_EQ(warning.size(), 2U);
  EXPECT_EQ(warning[0].center, *breath->breath_target);
  EXPECT_FLOAT_EQ(warning[0].outer_radius, breath->splash_radius);
  EXPECT_FLOAT_EQ(warning[1].outer_radius, breath->splash_radius * .5F);
  EXPECT_TRUE(rings(Dragon::k_breath_release).empty());
  ASSERT_EQ(queue.local_lights().size(), 1U);
  auto const muzzle =
      ctx.model.map(QVector3D(0, Dragon::k_mouth_height, Dragon::k_mouth_forward));
  EXPECT_LT((queue.local_lights().front().position - muzzle).length(), .002F);
  pose->is_dying = true;
  pose->death_progress = .3F;
  EXPECT_TRUE(rings(.3F).empty());
  EXPECT_TRUE(queue.local_lights().empty());
}

TEST(IronDragonRendererTest, FingerJointsRemainJoinedThroughBankStrikeAndFall) {
  using namespace IronDragon;
  for (float turn : {-1.F, 0.F, 1.F}) {
    for (int tick = 0; tick <= 90; ++tick) {
      float const t = tick / 90.F;
      Flight flight{.time = t * 3.F, .speed = 4.5F, .turn = turn};
      for (int action = 0; action < 3; ++action) {
        flight.attack = action == 1 ? t : 0.F;
        flight.death = action == 2 ? t : 0.F;
        auto const pose = sample(flight);
        auto const frames = articulate(pose, 0.F, 27.F);
        for (unsigned i = 0; i < k_wings.size(); ++i) {
          auto const& w = k_wings[i];
          auto const& wing = frames.wings[i];
          for (unsigned j = 0; j < wing.sails.size(); ++j) {
            auto const& parent = j ? wing.sails[j - 1] : wing.arm;
            auto const& child = wing.sails[j];
            for (auto const point : {w.wrist, w.tips[j]}) {
              EXPECT_LT((parent.map(point) - child.map(point)).length(), .0001F);
            }
            if (flight.death == 0) {
              EXPECT_GT(child.map(w.tips[j + 1]).y(), .05F);
            }
          }
        }
      }
    }
  }
}

TEST(IronDragonRendererTest, DivesThroughTheFireSocketAndClimbsOutAboveGround) {
  using namespace IronDragon;
  namespace Dragon = Game::Units::IronDragonGeometry;
  for (float aim : {-10.F, 18.F, 54.F}) {
    float previous = Dragon::k_flight_height;
    for (int tick = 0; tick <= 100; ++tick) {
      float const t = tick / 100.F;
      Flight flight{
          .time = t * 2.4F, .speed = 4.F, .turn = -1.F, .attack = t, .wounded = true};
      auto const rig = articulate(sample(flight), 0.F, aim);
      float const height = rig.body.map(V{}).y();
      EXPECT_NEAR(height, Dragon::flight_height(t), .5F);
      EXPECT_NEAR(height, previous, .25F);
      previous = height;
      if (tick == 46) {
        V const mouth{0, Dragon::k_mouth_height, Dragon::k_mouth_forward};
        EXPECT_LT((rig.head.map(k_throat) - mouth).length(), .002F);
        EXPECT_LT(height, Dragon::k_flight_height - 2.F);
      }
      for (unsigned i = 0; i < k_wings.size(); ++i) {
        for (unsigned j = 0; j < rig.wings[i].sails.size(); ++j) {
          auto const tip = rig.wings[i].sails[j].map(k_wings[i].tips[j + 1]);
          EXPECT_GT(tip.y(), .2F);
        }
      }
    }
    EXPECT_NEAR(previous, Dragon::k_flight_height, .26F);
  }
}

TEST(IronDragonRendererTest, BothWingSkinsSampleTheSameTornMembrane) {
  using namespace IronDragon;
  auto hide = [](const Joint& sail) {
    std::vector<std::array<float, 3>> points;
    for (const auto& layer : sail) {
      if (layer.material == Render::k_material_leather) {
        for (const auto& vertex : layer.mesh->get_vertices()) {
          points.push_back(vertex.position);
        }
      }
    }
    return points;
  };

  // The distant mesh drops interior rows. Every remaining sample, including
  // the tips of the tears, should stay put when the camera crosses the threshold.
  for (unsigned i = 0; i < k_wings.size(); ++i) {
    const auto& close = skin(true).wings[i].sails;
    const auto& distant = skin(false).wings[i].sails;
    for (unsigned j = 0; j < close.size(); ++j) {
      const auto fine = hide(close[j]);
      const auto coarse = hide(distant[j]);
      ASSERT_FALSE(coarse.empty());
      EXPECT_LT(coarse.size(), fine.size());
      for (const auto& point : coarse) {
        EXPECT_TRUE(std::find(fine.begin(), fine.end(), point) != fine.end());
      }
    }
  }
}

TEST(IronDragonRendererTest, DistantSkinSimplifiesTheSameFlyingPose) {
  using namespace IronDragon;
  auto const& near_skin = skin(true);
  auto const& far_skin = skin(false);
  auto count = [](const Joint& part) {
    std::size_t triangles = 0;
    for (auto const& layer : part) {
      triangles += layer.mesh->get_indices().size() / 3;
    }
    return triangles;
  };
  EXPECT_LT(count(far_skin.head) * 2, count(near_skin.head));
  for (unsigned i = 0; i < k_wings.size(); ++i) {
    for (unsigned j = 0; j < 4; ++j) {
      EXPECT_GT(count(far_skin.wings[i].sails[j]), 0U);
      EXPECT_LT(count(far_skin.wings[i].sails[j]) * 2,
                count(near_skin.wings[i].sails[j]));
    }
  }
  Flight flight{.time = 1.F, .death = 1.F};
  auto const still = articulate(sample(flight), 0.F, 18.F);
  flight.time = 8.F;
  auto const later = articulate(sample(flight), 0.F, 18.F);
  EXPECT_LT(still.body.map(QVector3D()).y(), .5F);
  EXPECT_LT((still.head.map(k_throat) - later.head.map(k_throat)).length(), .0001F);
  EXPECT_LT((still.tail.back().map(QVector3D()) - later.tail.back().map(QVector3D()))
                .length(),
            .0001F);
}
} // namespace
