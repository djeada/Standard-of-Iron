#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <gtest/gtest.h>
#include <variant>
#include <vector>

#include "game/core/component_presentation.h"
#include "game/core/entity.h"
#include "game/units/iron_dragon_geometry.h"
#include "render/creature/iron_dragon/rig.h"
#include "render/creature/iron_dragon/sculpt.h"
#include "render/entity/iron_dragon_renderer.h"
#include "render/entity/registry.h"
#include "render/frame/draw_queue.h"
#include "render/frame/submitter.h"

namespace {
using namespace Render::GL;
using IronDragon::Bone;

// Where a corner of the mesh is once its bones have moved.
auto skinned(const RiggedVertex& vertex, const QMatrix4x4* bones) -> QVector3D {
  auto const& p = vertex.position_bone_local;
  QVector3D const rest(p[0], p[1], p[2]);
  QVector3D moved;
  for (std::size_t i = 0; i < vertex.bone_indices.size(); ++i) {
    if (vertex.bone_weights[i] > 0.F) {
      moved += bones[vertex.bone_indices[i]].map(rest) * vertex.bone_weights[i];
    }
  }
  return moved;
}

// One corner in so many is enough to know where the whole of it is.
void each_corner(const std::function<void(const RiggedVertex&)>& look) {
  constexpr std::size_t k_step = 13;
  auto const& vertices = IronDragon::dragon_mesh().get_vertices();
  for (std::size_t i = 0; i < vertices.size(); i += k_step) {
    look(vertices[i]);
  }
}

auto the_dragon(const DrawQueue& queue) -> const RiggedCreatureCmd* {
  for (auto const& item : queue.items()) {
    if (auto const* body = std::get_if<RiggedCreatureCmd>(&item)) {
      return body;
    }
  }
  return nullptr;
}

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
    ctx.animation_time = i * .14F;
    queue.clear();
    draw(ctx, out);
    EXPECT_TRUE(queue.local_lights().empty());
    auto const* body = the_dragon(queue);
    ASSERT_NE(body, nullptr);
    ASSERT_EQ(body->mesh, &IronDragon::dragon_mesh());
    each_corner([&](const RiggedVertex& corner) {
      auto const world = body->world.map(skinned(corner, body->bone_palette));
      ASSERT_GT(world.y(), ground);
      extent = std::max(extent, (world - QVector3D(0, ground, 0)).length());
      if (std::abs(world.x()) > 2.5F) {
        low = std::min(low, world.y());
        high = std::max(high, world.y());
      }
    });
  }
  EXPECT_GT(high - low, 1.5F);
  EXPECT_LT(extent, Dragon::k_cull_radius);

  queue.clear();
  pose->authored_action_running = true;
  pose->authored_action_phase = Dragon::k_breath_release;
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

TEST(IronDragonRendererTest, EveryCornerHangsOnTheSkeleton) {
  for (auto const& vertex : IronDragon::dragon_mesh().get_vertices()) {
    float held = 0.F;
    for (std::size_t i = 0; i < vertex.bone_indices.size(); ++i) {
      ASSERT_LT(vertex.bone_indices[i], IronDragon::k_bones);
      held += vertex.bone_weights[i];
    }
    ASSERT_NEAR(held, 1.F, .001F);
    for (float const value : vertex.position_bone_local) {
      ASSERT_TRUE(std::isfinite(value));
    }
    ASSERT_GE(vertex.color_role, 1U);
    ASSERT_LE(vertex.color_role, static_cast<unsigned>(IronDragon::Role::Count));
  }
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
        auto const rig = articulate(sample(flight), 0.F, 27.F);
        for (std::size_t i = 0; i < k_wings.size(); ++i) {
          auto const& hand = rig[wing_bone(i, WingBone::Hand)];
          for (std::size_t j = 0; j < k_finger_count; ++j) {
            auto const& finger = k_wings[i].fingers[j];
            auto const& inner = rig[finger_bone(i, j, false)];
            auto const& outer = rig[finger_bone(i, j, true)];
            V const wrist = k_wings[i].wrist;
            EXPECT_LT((hand.map(wrist) - inner.map(wrist)).length(), .0001F);
            EXPECT_LT((inner.map(finger.middle) - outer.map(finger.middle)).length(),
                      .0001F);
            if (flight.death == 0) {
              EXPECT_GT(outer.map(finger.tip).y(), .05F);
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
      Flight const flight{
          .time = t * 2.4F, .speed = 4.F, .turn = -1.F, .attack = t, .wounded = true};
      auto const rig = articulate(sample(flight), 0.F, aim);
      float const height = rig[Bone::Chest].map(V{}).y();
      // Archers aim there, so it has to be somewhere on the beast.
      float const face = rig[Bone::Skull].map(k_throat).y();
      EXPECT_GT(Dragon::flight_height(t), std::min(height, face) - .5F);
      EXPECT_LT(Dragon::flight_height(t), std::max(height, face) + .5F);
      EXPECT_NEAR(height, previous, .3F);
      previous = height;
      if (tick == 46) {
        V const mouth{0, Dragon::k_mouth_height, Dragon::k_mouth_forward};
        EXPECT_LT((rig[Bone::Skull].map(k_throat) - mouth).length(), .002F);
        EXPECT_LT(height, Dragon::k_flight_height - 2.F);
      }
      for (std::size_t i = 0; i < k_wings.size(); ++i) {
        for (std::size_t j = 0; j < k_finger_count; ++j) {
          auto const tip = rig[finger_bone(i, j, true)].map(k_wings[i].fingers[j].tip);
          EXPECT_GT(tip.y(), .1F);
        }
      }
    }
    EXPECT_NEAR(previous, Dragon::k_flight_height, .4F);
  }
}

TEST(IronDragonRendererTest, LiesStillOnTheGroundOnceItIsDead) {
  using namespace IronDragon;
  Flight flight{.time = 1.F, .death = 1.F};
  auto const still = articulate(sample(flight), 0.F, 18.F);
  flight.time = 8.F;
  auto const later = articulate(sample(flight), 0.F, 18.F);
  for (std::size_t bone = 0; bone < k_bones; ++bone) {
    V const at{0, .5F, 1};
    EXPECT_LT((still.bones[bone].map(at) - later.bones[bone].map(at)).length(), .0001F);
  }
  float low = 100.F;
  each_corner([&](const RiggedVertex& corner) {
    low = std::min(low, skinned(corner, still.bones.data()).y());
  });
  EXPECT_LT(std::abs(low), .35F) << "neither in the ground nor above it";
}

TEST(IronDragonRendererTest, IsMadeOfLessTheFartherAwayItIs) {
  auto const& levels = IronDragon::dragon_mesh().levels();
  ASSERT_GE(levels.count(), 3U);
  for (std::size_t i = 1; i < levels.count(); ++i) {
    EXPECT_GT(levels[i].index_count, 0U);
    EXPECT_LT(levels[i].index_count * 3U, levels[i - 1].index_count * 2U);
  }
}
} // namespace
