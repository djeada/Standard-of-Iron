#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <variant>

#include "game/core/component_presentation.h"
#include "game/core/entity.h"
#include "game/units/iron_dragon_geometry.h"
#include "render/entity/iron_dragon_renderer.h"
#include "render/entity/registry.h"
#include "render/frame/draw_queue.h"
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
        if (std::abs(world.x()) > 2.5F) {
          low = std::min(low, world.y());
          high = std::max(high, world.y());
        }
      }
    }
  }
  EXPECT_GT(high - low, 1.5F);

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
} // namespace
