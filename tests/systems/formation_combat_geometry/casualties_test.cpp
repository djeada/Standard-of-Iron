#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>

#include "core/component.h"
#include "core/world.h"
#include "systems/combat_system/damage_application.h"
#include "systems/combat_system/formation_contact_processor.h"
#include "systems/formation_combat_geometry.h"
#include "tests/systems/formation_combat_geometry/fixture.h"

namespace Tests::FormationGeometry {

TEST_F(FormationCombatGeometry, CasualtyCleanupNeverReusesADeadSoldierIdentity) {
  Engine::Core::World world;
  auto* attacker = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* target = add_spearmen(world, 2, 3.0F, 180.0F);
  auto const initial =
      Game::Systems::FormationCombat::contact_geometry(*attacker, *target);
  target->get_component<Engine::Core::TransformComponent>()->position.z =
      initial.contact_center_distance;

  auto* target_unit = target->get_component<Engine::Core::UnitComponent>();
  auto const full_layout = Game::Systems::FormationCombat::resolve_layout(*target);
  int const retired_front_rank = full_layout.cols;
  int const expected_survivors = full_layout.total_count - retired_front_rank;
  target_unit->health =
      target_unit->max_health * expected_survivors / full_layout.total_count;
  auto* casualties =
      target->add_component<Engine::Core::SoldierCasualtyAnimationComponent>();
  for (std::uint16_t slot = 0; slot < retired_front_rank; ++slot) {
    Engine::Core::SoldierCasualtyAnimationComponent::Entry entry;
    entry.slot_index = slot;
    casualties->entries.push_back(entry);
  }

  auto layout = Game::Systems::FormationCombat::resolve_layout(*target);
  EXPECT_EQ(layout.live_slots.size(), static_cast<std::size_t>(expected_survivors));
  EXPECT_EQ(layout.occupied_slots.size(), 12U);
  auto geometry = Game::Systems::FormationCombat::contact_geometry(*attacker, *target);
  EXPECT_LE(geometry.surface_gap, geometry.contact_tolerance);

  casualties->entries.clear();
  layout = Game::Systems::FormationCombat::resolve_layout(*target);
  EXPECT_EQ(layout.occupied_slots.size(), layout.live_slots.size());
  ASSERT_FALSE(layout.live_slots.empty());
  EXPECT_EQ(layout.live_slots.front().index, retired_front_rank);
  for (auto const& slot : layout.live_slots) {
    EXPECT_GE(slot.index, retired_front_rank);
  }
  geometry = Game::Systems::FormationCombat::contact_geometry(*attacker, *target);
  EXPECT_GT(geometry.surface_gap, geometry.contact_tolerance);
}

TEST_F(FormationCombatGeometry, FormationHitDoesNotSteerTheSharedRoot) {
  Engine::Core::World world;
  auto* attacker = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* target = add_spearmen(world, 2, 3.0F, 180.0F);
  auto* transform = target->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(transform, nullptr);
  transform->has_desired_yaw = false;

  Game::Systems::Combat::apply_hit_feedback(target, attacker->get_id(), &world);

  EXPECT_FALSE(transform->has_desired_yaw);
  auto const* feedback = target->get_component<Engine::Core::HitFeedbackComponent>();
  ASSERT_NE(feedback, nullptr);
  EXPECT_TRUE(feedback->is_reacting);
  EXPECT_EQ(feedback->source_attacker_id, attacker->get_id());
}

TEST_F(FormationCombatGeometry, DefenderPublishesEveryIncomingMeleeFront) {
  Engine::Core::World world;
  auto* defender = add_spearmen(world, 2, 0.0F, 180.0F);
  auto* front_attacker = add_spearmen(world, 1, -3.0F, 0.0F);
  auto* flank_attacker = add_spearmen(world, 1, 0.0F, -90.0F);

  auto const front_geometry =
      Game::Systems::FormationCombat::contact_geometry(*front_attacker, *defender);
  front_attacker->get_component<Engine::Core::TransformComponent>()->position.z =
      -front_geometry.engagement_center_distance;

  auto* flank_transform =
      flank_attacker->get_component<Engine::Core::TransformComponent>();
  flank_transform->position.x = 2.0F;
  flank_transform->position.z = 0.0F;
  auto* flank_attack = flank_attacker->get_component<Engine::Core::AttackComponent>();
  ASSERT_NE(flank_attack, nullptr);
  flank_attack->in_melee_lock = true;
  flank_attack->melee_lock_target_id = defender->get_id();

  for (auto* attacker : {front_attacker, flank_attacker}) {
    auto* target = attacker->add_component<Engine::Core::AttackTargetComponent>();
    target->target_id = defender->get_id();
    target->should_chase = true;
  }

  Game::Systems::Combat::update_formation_contacts(&world, 1.0F / 60.0F);

  auto const* contact =
      defender->get_component<Engine::Core::FormationContactComponent>();
  ASSERT_NE(contact, nullptr);
  ASSERT_EQ(contact->fronts.size(), 2U);
  EXPECT_TRUE(std::all_of(
      contact->fronts.begin(), contact->fronts.end(), [](auto const& front) {
        return !front.outgoing && front.in_contact && !front.engagement_pairs.empty();
      }));

  auto const* presentation =
      defender->get_component<Engine::Core::FormationPresentationComponent>();
  ASSERT_NE(presentation, nullptr);
  EXPECT_TRUE(presentation->melee_ordered);
  EXPECT_TRUE(std::any_of(presentation->soldiers.begin(),
                          presentation->soldiers.end(),
                          [front_attacker](auto const& soldier) {
                            return soldier.opponent_id == front_attacker->get_id();
                          }));
  EXPECT_TRUE(std::any_of(presentation->soldiers.begin(),
                          presentation->soldiers.end(),
                          [flank_attacker](auto const& soldier) {
                            return soldier.opponent_id == flank_attacker->get_id();
                          }));
}

TEST_F(FormationCombatGeometry, ACasualtyLeavesEverySurvivorWhereItStood) {
  Engine::Core::World world;
  auto* unit = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* stats = unit->get_component<Engine::Core::UnitComponent>();

  auto const before = Game::Systems::FormationCombat::resolve_layout(*unit);
  ASSERT_EQ(before.live_slots.size(), 12U);

  auto const casualties =
      Game::Systems::Combat::apply_unit_damage(&world, unit, 10, 0U);
  ASSERT_EQ(casualties.queued_soldier_casualties, 1);
  ASSERT_GT(stats->health, 0);

  auto const after = Game::Systems::FormationCombat::resolve_layout(*unit);
  ASSERT_EQ(after.live_slots.size(), 11U);

  for (auto const& survivor : after.live_slots) {
    auto const previous = std::find_if(
        before.live_slots.begin(),
        before.live_slots.end(),
        [&survivor](auto const& slot) { return slot.index == survivor.index; });
    ASSERT_NE(previous, before.live_slots.end());
    EXPECT_FLOAT_EQ(survivor.local_x, previous->local_x)
        << "slot " << survivor.index << " slid sideways when a comrade fell";
    EXPECT_FLOAT_EQ(survivor.local_z, previous->local_z)
        << "slot " << survivor.index << " slid forward when a comrade fell";
  }
}

TEST_F(FormationCombatGeometry, RepeatedCasualtiesNeverReorderTheSurvivingRanks) {
  Engine::Core::World world;
  auto* unit = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* stats = unit->get_component<Engine::Core::UnitComponent>();

  int const cols = Game::Systems::FormationCombat::resolve_layout(*unit).cols;
  while (stats->health > 10) {
    auto const before = Game::Systems::FormationCombat::resolve_layout(*unit);
    Game::Systems::Combat::apply_unit_damage(&world, unit, 10, 0U);
    auto const after = Game::Systems::FormationCombat::resolve_layout(*unit);
    if (static_cast<int>(after.live_slots.size()) <= cols) {
      break;
    }
    for (auto const& survivor : after.live_slots) {
      auto const previous = std::find_if(
          before.live_slots.begin(),
          before.live_slots.end(),
          [&survivor](auto const& slot) { return slot.index == survivor.index; });
      ASSERT_NE(previous, before.live_slots.end());
      EXPECT_FLOAT_EQ(survivor.local_x, previous->local_x);
      EXPECT_FLOAT_EQ(survivor.local_z, previous->local_z);
    }
  }
}

TEST_F(FormationCombatGeometry, PublishedPresentationHoldsSlotsAcrossACasualty) {
  Engine::Core::World world;
  auto* attacker = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* target = add_spearmen(world, 2, 6.0F, 180.0F);
  auto* target_ref = attacker->add_component<Engine::Core::AttackTargetComponent>();
  target_ref->target_id = target->get_id();

  Game::Systems::Combat::update_formation_contacts(&world);
  auto const before =
      target->get_component<Engine::Core::FormationPresentationComponent>()->soldiers;
  ASSERT_EQ(before.size(), 12U);

  Game::Systems::Combat::apply_unit_damage(&world, target, 10, attacker->get_id());
  Game::Systems::Combat::update_formation_contacts(&world);

  auto const* after =
      target->get_component<Engine::Core::FormationPresentationComponent>();
  ASSERT_NE(after, nullptr);
  ASSERT_EQ(after->soldiers.size(), before.size());

  std::size_t fallen = 0U;
  for (std::size_t index = 0; index < after->soldiers.size(); ++index) {
    EXPECT_EQ(after->soldiers[index].slot_index, before[index].slot_index);
    if (!after->soldiers[index].alive) {
      ++fallen;
      continue;
    }

    EXPECT_NEAR(after->soldiers[index].local_x, before[index].local_x, 1e-4F)
        << "published slot " << index << " moved when a comrade fell";
    EXPECT_NEAR(after->soldiers[index].local_z, before[index].local_z, 1e-4F)
        << "published slot " << index << " moved when a comrade fell";
  }
  EXPECT_EQ(fallen, 1U);
}

TEST_F(FormationCombatGeometry, FinalSurvivorsUseACompactCenteredLayout) {
  Engine::Core::World world;
  auto* unit = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* unit_stats = unit->get_component<Engine::Core::UnitComponent>();
  unit_stats->health = 20;

  auto const layout = Game::Systems::FormationCombat::resolve_layout(*unit);
  ASSERT_EQ(layout.live_slots.size(), 2U);
  EXPECT_EQ(layout.live_slots[0].index, 10U);
  EXPECT_EQ(layout.live_slots[1].index, 11U);

  float const dx = layout.live_slots[1].local_x - layout.live_slots[0].local_x;
  float const dz = layout.live_slots[1].local_z - layout.live_slots[0].local_z;
  EXPECT_LE(std::hypot(dx, dz), layout.spacing * 1.5F);
  EXPECT_NEAR((layout.live_slots[0].local_x + layout.live_slots[1].local_x) * 0.5F,
              0.0F,
              layout.spacing * 0.25F);
  EXPECT_NEAR((layout.live_slots[0].local_z + layout.live_slots[1].local_z) * 0.5F,
              0.0F,
              layout.spacing * 0.25F);
}

TEST_F(FormationCombatGeometry,
       CasualtyWithoutPresentationKeepsItsLastLivingLayoutAnchor) {
  Engine::Core::World world;
  auto* unit = add_spearmen(world, 1, 0.0F, 0.0F);
  auto const before = Game::Systems::FormationCombat::resolve_layout(*unit);
  ASSERT_FALSE(before.live_slots.empty());
  auto const expected = before.live_slots.front();

  auto const result = Game::Systems::Combat::apply_unit_damage(&world, unit, 10, 0U);
  ASSERT_EQ(result.queued_soldier_casualties, 1);
  auto const* casualties =
      unit->get_component<Engine::Core::SoldierCasualtyAnimationComponent>();
  ASSERT_NE(casualties, nullptr);
  ASSERT_EQ(casualties->entries.size(), 1U);
  auto const& casualty = casualties->entries.front();
  EXPECT_TRUE(casualty.has_local_anchor);
  EXPECT_EQ(casualty.slot_index, expected.index);
  EXPECT_FLOAT_EQ(casualty.local_x, expected.local_x);
  EXPECT_FLOAT_EQ(casualty.local_z, expected.local_z);
  EXPECT_FLOAT_EQ(casualty.local_yaw, expected.local_yaw);
}

TEST_F(FormationCombatGeometry, CasualtyFreezesAtItsTraversalAnchor) {
  Engine::Core::World world;
  auto* unit = add_spearmen(world, 1, 0.0F, 0.0F);
  auto const before = Game::Systems::FormationCombat::resolve_layout(*unit);
  ASSERT_FALSE(before.live_slots.empty());
  auto const slot_index = before.live_slots.front().index;
  auto* traversal =
      unit->add_component<Engine::Core::UnitTraversalLayoutStateComponent>();
  traversal->slot_states.push_back({.slot_index = slot_index,
                                    .current_local_x = -0.75F,
                                    .current_local_z = 3.5F,
                                    .alive = true});

  auto const result = Game::Systems::Combat::apply_unit_damage(&world, unit, 10, 0U);

  ASSERT_EQ(result.queued_soldier_casualties, 1);
  auto const* casualties =
      unit->get_component<Engine::Core::SoldierCasualtyAnimationComponent>();
  ASSERT_NE(casualties, nullptr);
  ASSERT_EQ(casualties->entries.size(), 1U);
  EXPECT_EQ(casualties->entries.front().slot_index, slot_index);
  EXPECT_FLOAT_EQ(casualties->entries.front().local_x, -0.75F);
  EXPECT_FLOAT_EQ(casualties->entries.front().local_z, 3.5F);
}

} // namespace Tests::FormationGeometry
