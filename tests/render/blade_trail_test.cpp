#include <algorithm>
#include <gtest/gtest.h>

#include "game/core/component.h"
#include "game/core/entity.h"
#include "game/core/world.h"
#include "game/systems/combat_actions/combat_action_definition.h"
#include "game/systems/combat_actions/combat_action_events.h"
#include "game/systems/combat_actions/weapon_trace.h"
#include "render/entity/blade_trail.h"

namespace {

namespace CA = Game::Systems::CombatActions;
using CA::CombatActionId;
using Engine::Core::CommanderComponent;
using Engine::Core::Entity;
using Engine::Core::RpgCommanderActionComponent;
using Engine::Core::TransformComponent;
using Render::GL::blade_trail_of;

constexpr float k_close = 1.0e-4F;

class BladeTrailTest : public ::testing::Test {
protected:
  BladeTrailTest() {
    auto* transform = fighter.add_component<TransformComponent>();
    transform->position = {3.0F, 0.0F, -2.0F};
    transform->rotation.y = 35.0F;
    fighter.add_component<CommanderComponent>();
    fighter.add_component<RpgCommanderActionComponent>();
  }

  // The fighter `at` this far through `blow`.
  auto strike(CombatActionId blow, float at) -> const CA::CombatActionDefinition& {
    auto const* definition = CA::find_combat_action_definition(blow);
    auto* action = fighter.get_component<RpgCommanderActionComponent>();
    action->combat_action_id = static_cast<std::uint8_t>(blow);
    action->action_running = true;
    action->action_duration = definition->duration_seconds;
    action->normalized_action_time = at;
    action->action_elapsed_time = at * definition->duration_seconds;
    action->contact_normalized_time = 0.0F;
    action->exchange_outcome = Animation::MeleeExchangeOutcome::Clean;
    return *definition;
  }

  static auto length(const Render::GL::BladeTrail& trail) -> float {
    float total = 0.0F;
    for (auto const& slice : trail) {
      total += slice.from_tip.distanceToPoint(slice.to_tip);
    }
    return total;
  }

  static auto brightest(const Render::GL::BladeTrail& trail) -> float {
    float most = 0.0F;
    for (auto const& slice : trail) {
      most = std::max(most, slice.to_light);
    }
    return most;
  }

  Engine::Core::World world;
  Entity& fighter{*world.create_entity()};
};

} // namespace

TEST_F(BladeTrailTest, TheNewestLightIsWhereTheBladeIs) {
  auto const& slash = strike(CombatActionId::RpgSwordSlashLeft, 0.50F);
  auto const trail = blade_trail_of(fighter);
  ASSERT_TRUE(trail.has_value());
  auto const blade = CA::sample_authored_weapon_trace_segment(
      fighter,
      slash,
      {.previous_normalized_time = 0.50F, .current_normalized_time = 0.50F});
  ASSERT_TRUE(blade.valid);
  EXPECT_LT(trail->back().to_tip.distanceToPoint(blade.current_tip), k_close);
  EXPECT_LT(trail->back().to_tip.distanceToPoint(blade.current_base),
            blade.current_tip.distanceToPoint(blade.current_base) + k_close);
}

TEST_F(BladeTrailTest, TheLightIsOneStripThatFadesBackwards) {
  strike(CombatActionId::RpgSwordSlashRight, 0.55F);
  auto const trail = blade_trail_of(fighter);
  ASSERT_TRUE(trail.has_value());
  for (std::size_t i = 1; i < trail->size(); ++i) {
    auto const& before = (*trail)[i - 1U];
    auto const& after = (*trail)[i];
    EXPECT_LT(before.to_tip.distanceToPoint(after.from_tip), k_close);
    EXPECT_LT(before.to_base.distanceToPoint(after.from_base), k_close);
    EXPECT_FLOAT_EQ(before.to_light, after.from_light);
    EXPECT_GE(after.to_light, after.from_light);
  }
  EXPECT_GT(length(*trail), 0.2F) << "a slash carries the point a good way";
}

TEST_F(BladeTrailTest, EveryBlowOfACommanderLeavesOneAndNoSoldiersDoes) {
  int commander_blows = 0;
  for (int raw = 1; raw < 64; ++raw) {
    auto const id = static_cast<CombatActionId>(raw);
    auto const* blow = CA::find_combat_action_definition(id);
    if (blow == nullptr || !blow->melee_weapon()) {
      continue;
    }
    auto const stroke = CA::action_timing(*blow);
    strike(id, (stroke.strike + stroke.strike_end) * 0.5F);
    EXPECT_EQ(blade_trail_of(fighter).has_value(), blow->is_commander_blow())
        << "blow " << raw;
    commander_blows += blow->is_commander_blow() ? 1 : 0;
  }
  EXPECT_GE(commander_blows, 18);
}

TEST_F(BladeTrailTest, ItBeginsWithTheStrokeAndClosesBehindTheBladeWhenItIsOver) {
  auto const stroke =
      CA::action_timing(strike(CombatActionId::RpgSwordSlashLeft, 0.0F));
  strike(CombatActionId::RpgSwordSlashLeft, stroke.strike - 0.01F);
  EXPECT_FALSE(blade_trail_of(fighter).has_value());

  strike(CombatActionId::RpgSwordSlashLeft, stroke.strike_end);
  auto const at_the_end = blade_trail_of(fighter);
  strike(CombatActionId::RpgSwordSlashLeft, stroke.strike_end + 0.06F);
  auto const closing = blade_trail_of(fighter);
  ASSERT_TRUE(at_the_end.has_value());
  ASSERT_TRUE(closing.has_value());
  EXPECT_LT(length(*closing), length(*at_the_end));
  EXPECT_LT(brightest(*closing), brightest(*at_the_end));
  EXPECT_LT(closing->back().to_tip.distanceToPoint(at_the_end->back().to_tip), k_close)
      << "the light stays where the stroke ended";

  strike(CombatActionId::RpgSwordSlashLeft, stroke.strike_end + 0.25F);
  EXPECT_FALSE(blade_trail_of(fighter).has_value());
}

TEST_F(BladeTrailTest, ItDiesWhileTheBladeIsHeldInWhatItMet) {
  constexpr float k_met = 0.55F;
  auto const& slash = strike(CombatActionId::RpgSwordSlashLeft, k_met);
  auto* action = fighter.get_component<RpgCommanderActionComponent>();
  auto const biting = blade_trail_of(fighter);
  ASSERT_TRUE(biting.has_value());

  action->contact_normalized_time = k_met;
  action->action_elapsed_time += CA::hit_stop_seconds(slash);
  action->normalized_action_time =
      CA::stroke_at(*action, slash, action->action_elapsed_time);
  auto const held = blade_trail_of(fighter);
  ASSERT_TRUE(held.has_value());
  EXPECT_LT(length(*held), 0.6F * length(*biting));
  EXPECT_LT(held->back().to_light, 0.6F * biting->back().to_light)
      << "it hangs in the air like something painted over the man";
}

TEST_F(BladeTrailTest, AStrokeThatWasTurnedAsideLeavesNoneOnItsWayBack) {
  constexpr float k_met = 0.50F;
  auto const& slash = strike(CombatActionId::RpgSwordSlashLeft, k_met);
  auto* action = fighter.get_component<RpgCommanderActionComponent>();
  action->contact_normalized_time = k_met;
  action->exchange_outcome = Animation::MeleeExchangeOutcome::Blocked;
  auto const shield = CA::sample_authored_weapon_trace_segment(
      fighter,
      slash,
      {.previous_normalized_time = k_met, .current_normalized_time = k_met});
  action->action_elapsed_time += 0.06F;
  auto const closing = blade_trail_of(fighter);
  ASSERT_TRUE(closing.has_value());
  EXPECT_LT(closing->back().to_tip.distanceToPoint(shield.current_tip), k_close);
  action->action_elapsed_time += 0.10F;
  EXPECT_FALSE(blade_trail_of(fighter).has_value());
}

TEST_F(BladeTrailTest, OnlyTheHeadOfASpearIsLit) {
  auto const& thrust = strike(CombatActionId::RpgSpearThrust, 0.0F);
  auto const stroke = CA::action_timing(thrust);
  strike(CombatActionId::RpgSpearThrust, stroke.strike_end);
  auto const trail = blade_trail_of(fighter);
  ASSERT_TRUE(trail.has_value());
  EXPECT_LT(trail->back().to_tip.distanceToPoint(trail->back().to_base), 0.46F);
}
