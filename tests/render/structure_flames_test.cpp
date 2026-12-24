#include <algorithm>
#include <gtest/gtest.h>
#include <ranges>
#include <variant>
#include <vector>

#define private public
#include "render/scene/scene_renderer.h"
#undef private

#include "game/core/component.h"
#include "render/entity/structure_flames.h"
#include "render/frame/draw_commands.h"

namespace {

using Render::GL::EffectBatchCmd;

auto flames_on(Game::Units::SpawnType type, int health) -> std::vector<EffectBatchCmd> {
  Render::GL::Renderer renderer;
  Engine::Core::UnitComponent unit;
  unit.spawn_type = type;
  unit.max_health = 1000;
  unit.health = health;
  Engine::Core::TransformComponent transform;
  transform.position = {12.0F, 0.0F, -7.0F};

  Render::GL::render_structure_flames(renderer, unit, transform, nullptr, 1.0F, 3.0F);

  std::vector<EffectBatchCmd> flames;
  for (auto const& item : renderer.m_active_queue->items()) {
    if (auto const* effect = std::get_if<EffectBatchCmd>(&item);
        effect != nullptr && effect->kind == EffectBatchCmd::Kind::BuildingFlame) {
      flames.push_back(*effect);
    }
  }
  return flames;
}

auto highest(const std::vector<EffectBatchCmd>& flames) -> float {
  float top = 0.0F;
  for (auto const& flame : flames) {
    top = std::max(top, flame.position.y());
  }
  return top;
}

TEST(StructureFlames, StandOnTheRoofAndClimbTheWalls) {
  auto const flames = flames_on(Game::Units::SpawnType::DefenseTower, 1000);

  ASSERT_GE(flames.size(), 3U);
  EXPECT_GT(highest(flames), 2.0F) << "a burning tower burns at its top";
  EXPECT_TRUE(std::any_of(flames.begin(), flames.end(), [](auto const& flame) {
    return flame.position.y() < 0.05F;
  })) << "and at its foot";
}

TEST(StructureFlames, SpreadFurtherOverALargerBuilding) {
  EXPECT_GT(flames_on(Game::Units::SpawnType::Barracks, 1000).size(),
            flames_on(Game::Units::SpawnType::DefenseTower, 1000).size());
}

TEST(StructureFlames, ComeDownWithTheWalls) {
  float const whole = highest(flames_on(Game::Units::SpawnType::DefenseTower, 1000));
  float const ruined = highest(flames_on(Game::Units::SpawnType::DefenseTower, 50));

  EXPECT_LT(ruined, whole * 0.5F);
}

} // namespace
