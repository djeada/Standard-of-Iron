#include <QVector3D>

#include <cstdint>
#include <gtest/gtest.h>
#include <vector>

#include "game/core/component.h"
#include "game/core/world.h"
#include "game/systems/combat_actions/combat_action_definition.h"
#include "game/systems/combat_actions/weapon_trace.h"
#include "render/entity/rpg_telegraph_renderer.h"
#include "render/scene/scene_renderer.h"

namespace {

namespace CA = Game::Systems::CombatActions;
using CA::CombatActionId;
using Engine::Core::Entity;
using Engine::Core::TransformComponent;

struct GlintCapture final : Render::GL::Renderer {
  std::vector<QVector3D> glints;

  void metal_spark(const QVector3D& position,
                   const QVector3D&,
                   float,
                   float,
                   float,
                   const QVector3D&) override {
    glints.push_back(position);
  }
};

// The player, and a man two metres off who draws back his sword against him.
class RpgTelegraphTest : public ::testing::Test {
protected:
  Engine::Core::World world;
  Entity& player = commander({0.0F, 0.0F, 0.0F}, 1);
  Entity& rival = commander({0.0F, 0.0F, 2.0F}, 2);

  auto commander(const QVector3D& at, int owner) -> Entity& {
    auto& man = *world.create_entity();
    auto* transform = man.add_component<TransformComponent>(at.x(), at.y(), at.z());
    transform->scale = {0.62F, 0.62F, 0.62F};
    transform->rotation.y = 180.0F;
    auto* unit = man.add_component<Engine::Core::UnitComponent>(3000, 3000, 3.0F);
    unit->owner_id = owner;
    unit->spawn_type = Game::Units::SpawnType::RomanVeteranConsul;
    man.add_component<Engine::Core::CommanderComponent>();
    man.add_component<Engine::Core::RpgCommanderActionComponent>();
    man.add_component<Engine::Core::CombatStateComponent>();
    return man;
  }

  void draws_back(CombatActionId id, float share_of_windup) {
    auto const& blow = *CA::find_combat_action_definition(id);
    auto* action = rival.get_component<Engine::Core::RpgCommanderActionComponent>();
    action->combat_action_id = static_cast<std::uint8_t>(id);
    action->action_running = true;
    action->active_target_id = player.get_id();
    action->action_duration = blow.duration_seconds;
    action->normalized_action_time = CA::action_timing(blow).strike * share_of_windup;
    auto* state = rival.get_component<Engine::Core::CombatStateComponent>();
    state->telegraph_cue = Engine::Core::TelegraphCue::Warning;
    state->telegraph_intensity = 0.8F;
  }

  auto glints() -> std::vector<QVector3D> {
    GlintCapture renderer;
    Render::GL::render_rpg_telegraphs(&renderer, &world, player.get_id());
    return renderer.glints;
  }
};

TEST_F(RpgTelegraphTest, TheGlintRidesOnTheWeaponHeDrawsBack) {
  QVector3D last;
  for (float const share : {0.5F, 0.75F, 0.95F}) {
    draws_back(CombatActionId::RpgSwordOverhead, share);
    auto const seen = glints();
    ASSERT_EQ(seen.size(), 1U);
    auto const blade = CA::weapon_of_his_blow(rival);
    ASSERT_TRUE(blade.valid);
    EXPECT_LT(
        seen.front().distanceToLine(
            blade.current_base, (blade.current_tip - blade.current_base).normalized()),
        1.0e-3F);
    EXPECT_LT(seen.front().distanceToPoint(blade.current_tip),
              seen.front().distanceToPoint(blade.current_base));
    EXPECT_GT(seen.front().distanceToPoint(last), 0.01F) << "it moves with the blade";
    last = seen.front();
  }
}

TEST_F(RpgTelegraphTest, NobodyWarnsOfABlowMeantForSomebodyElse) {
  draws_back(CombatActionId::RpgSwordOverhead, 0.8F);
  rival.get_component<Engine::Core::RpgCommanderActionComponent>()->active_target_id =
      9999U;
  EXPECT_TRUE(glints().empty());
}

} // namespace
