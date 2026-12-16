#include <algorithm>
#include <gtest/gtest.h>
#include <memory>
#include <vector>

#include "game/core/component_core.h"
#include "game/core/component_gameplay.h"
#include "game/core/world.h"
#include "game/formation/army_formation_registry.h"
#include "game/session/session_context.h"

namespace {

using Game::Formation::ArmyFormationIntent;
using Game::Formation::ArmyFormationRegistry;
using Game::Formation::ArmyFormationRuntime;

auto add_soldier(Engine::Core::World& world, float x) -> Engine::Core::EntityID {
  auto* entity = world.create_entity();
  auto* transform = entity->add_component<Engine::Core::TransformComponent>();
  transform->position = {x, 0.0F, 0.0F};
  auto* unit = entity->add_component<Engine::Core::UnitComponent>();
  unit->health = 100;
  unit->max_health = 100;
  unit->speed = 2.0F;
  return entity->get_id();
}

class ArmyFormationMembershipTest : public ::testing::Test {
protected:
  void SetUp() override {
    m_session = std::make_unique<Game::Session::SessionContext>();
    m_scope = std::make_unique<Game::Session::ScopedSession>(*m_session);
  }

  void TearDown() override {
    m_scope.reset();
    m_session.reset();
  }

  [[nodiscard]] auto world() -> Engine::Core::World& { return m_session->world(); }
  [[nodiscard]] auto registry() -> ArmyFormationRegistry& {
    return ArmyFormationRegistry::for_world(world());
  }

  std::unique_ptr<Game::Session::SessionContext> m_session;
  std::unique_ptr<Game::Session::ScopedSession> m_scope;
};

TEST_F(ArmyFormationMembershipTest, DroppingAMemberClearsEveryRecordOfIt) {
  const auto a = add_soldier(world(), 0.0F);
  const auto b = add_soldier(world(), 2.0F);
  const auto c = add_soldier(world(), 4.0F);

  const auto group =
      registry().create_group("rome", ArmyFormationIntent::Line, {a, b, c});
  auto* formation = registry().find(group);
  ASSERT_NE(formation, nullptr);
  formation->slot_list.resize(3);
  formation->slot_list[0].occupant = a;
  formation->slot_list[1].occupant = b;
  formation->slot_list[2].occupant = c;

  ASSERT_TRUE(registry().remove_member(c));

  const auto* after = registry().find(group);
  ASSERT_NE(after, nullptr);
  EXPECT_FALSE(after->has_member(c)) << "the roster still lists the dropped troop";
  EXPECT_EQ(registry().group_of(c), Game::Formation::k_invalid_group)
      << "the reverse index still points at the group";
  EXPECT_EQ(after->find_slot_for(c), nullptr) << "the dropped troop still holds a slot";
  EXPECT_TRUE(after->has_vacancy());
  EXPECT_TRUE(after->has_member(a));
  EXPECT_TRUE(after->has_member(b));
}

TEST_F(ArmyFormationMembershipTest, AStrangerIsUntouchedByAnothersFormation) {
  const auto a = add_soldier(world(), 0.0F);
  const auto stranger = add_soldier(world(), 30.0F);

  const auto group = registry().create_group("rome", ArmyFormationIntent::Line, {a});
  auto* formation = registry().find(group);
  ASSERT_NE(formation, nullptr);
  formation->phase = Game::Formation::FormationPhase::Disrupted;

  EXPECT_GT(ArmyFormationRuntime::damage_taken_multiplier(*world().get_entity(a)),
            1.0F);
  EXPECT_FLOAT_EQ(
      ArmyFormationRuntime::damage_taken_multiplier(*world().get_entity(stranger)),
      1.0F)
      << "a troop outside the formation took its disruption penalty";
}

TEST_F(ArmyFormationMembershipTest, RemovingAGroupForgetsItsMembers) {
  const auto a = add_soldier(world(), 0.0F);
  const auto b = add_soldier(world(), 2.0F);
  const auto group = registry().create_group("rome", ArmyFormationIntent::Line, {a, b});

  registry().remove_group(group);

  EXPECT_EQ(registry().find(group), nullptr);
  EXPECT_EQ(registry().group_of(a), Game::Formation::k_invalid_group);
  EXPECT_EQ(registry().group_of(b), Game::Formation::k_invalid_group);
}

} // namespace
