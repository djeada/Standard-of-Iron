#include <gtest/gtest.h>
#include <memory>
#include <optional>
#include <vector>

#include "game/core/component_combat.h"
#include "game/core/component_presentation.h"
#include "game/core/component_structures.h"
#include "game/core/world.h"
#include "game/session/session_context.h"

namespace {

using Engine::Core::Entity;
using Engine::Core::FormationPresentationComponent;
using Engine::Core::FormationSoldierPresentation;
using Engine::Core::RenderableComponent;
using Engine::Core::TransformComponent;
using Engine::Core::UnitComponent;
using Engine::Core::World;

auto add_squad(World& world, std::size_t soldiers) -> Engine::Core::EntityID {
  auto* entity = world.create_entity();
  entity->add_component<TransformComponent>();
  entity->add_component<UnitComponent>();
  entity->add_component<RenderableComponent>();
  auto* presentation = entity->add_component<FormationPresentationComponent>();
  presentation->soldiers.resize(soldiers);
  presentation->revision = 1;
  return entity->get_id();
}

} // namespace

TEST(RenderPublicationTest, AnUnchangedFormationLayoutIsNotCopiedAgain) {
  Game::Session::SessionContext session;
  const Game::Session::ScopedSession scope(session);
  World& world = session.world();
  world.request_render_snapshots(true);

  const auto squad = add_squad(world, 40);
  world.update(1.0F / 60.0F);
  const auto after_first = world.render_publication_stats();
  ASSERT_GT(after_first.publications, 0U);

  auto* entity = world.get_entity(squad);
  ASSERT_NE(entity, nullptr);
  auto* presentation = entity->get_component<FormationPresentationComponent>();
  ASSERT_NE(presentation, nullptr);
  auto* transform = entity->get_component<TransformComponent>();
  ASSERT_NE(transform, nullptr);

  for (int frame = 0; frame < 5; ++frame) {
    transform->position.x += 1.0F;
    world.update(1.0F / 60.0F);
  }

  const auto after_moving = world.render_publication_stats();
  EXPECT_GT(after_moving.entities_copied, after_first.entities_copied)
      << "a moving squad must still be republished";
  EXPECT_GT(after_moving.revisioned_components_skipped,
            after_first.revisioned_components_skipped)
      << "its soldier layout did not change, so it must not be copied again";
}

TEST(RenderPublicationTest, AStandingWorldCanBePublishedWithoutATick) {
  Game::Session::SessionContext session;
  const Game::Session::ScopedSession scope(session);
  World& world = session.world();
  world.request_render_snapshots(true);
  world.update(1.0F / 60.0F);
  const auto empty = world.acquire_render_snapshot();
  ASSERT_NE(empty, nullptr);
  ASSERT_EQ(empty->entity_count(), 0U);

  // A match loads into the world while its clock stands still.
  const auto squad = add_squad(world, 12);
  EXPECT_EQ(world.acquire_render_snapshot()->get_entity(squad), nullptr)
      << "nothing publishes a loaded world until something asks";

  ASSERT_TRUE(world.publish_standing_snapshot());
  const auto loaded = world.acquire_render_snapshot();
  ASSERT_NE(loaded, nullptr);
  EXPECT_NE(loaded->get_entity(squad), nullptr)
      << "the renderer sees the loaded match before its first tick";
  EXPECT_EQ(world.get_entity(squad)->get_component<TransformComponent>()->position.x,
            0.0F)
      << "publishing does not advance the world";
}

TEST(RenderPublicationTest, ChangingTheLayoutRevisionCopiesItAgain) {
  Game::Session::SessionContext session;
  const Game::Session::ScopedSession scope(session);
  World& world = session.world();
  world.request_render_snapshots(true);

  const auto squad = add_squad(world, 8);
  world.update(1.0F / 60.0F);

  auto* presentation =
      world.get_entity(squad)->get_component<FormationPresentationComponent>();
  ASSERT_NE(presentation, nullptr);

  const auto before = world.render_publication_stats().revisioned_components_skipped;
  presentation->soldiers.resize(12);
  ++presentation->revision;
  world.update(1.0F / 60.0F);

  auto snapshot = world.acquire_render_snapshot();
  ASSERT_NE(snapshot, nullptr);
  auto* copied = snapshot->get_entity(squad);
  ASSERT_NE(copied, nullptr);
  const auto* copied_presentation =
      copied->get_component<FormationPresentationComponent>();
  ASSERT_NE(copied_presentation, nullptr);
  EXPECT_EQ(copied_presentation->soldiers.size(), 12U)
      << "a bumped revision must reach the renderer";
  EXPECT_EQ(world.render_publication_stats().revisioned_components_skipped, before);
}

TEST(RenderPublicationTest, PublicationIsSkippedRatherThanAllocatingAnotherWorld) {
  Game::Session::SessionContext session;
  const Game::Session::ScopedSession scope(session);
  World& world = session.world();
  world.request_render_snapshots(true);

  add_squad(world, 4);

  std::vector<std::shared_ptr<World>> retained;
  for (int frame = 0; frame < 8; ++frame) {
    world.update(1.0F / 60.0F);
    retained.push_back(world.acquire_render_snapshot());
  }

  const auto stats = world.render_publication_stats();
  EXPECT_GT(stats.skipped_publications, 0U)
      << "a reader holding every buffer must apply back-pressure, not force a new "
         "World to be allocated";
  EXPECT_LE(stats.publications, 8U);
}

TEST(RenderPublicationTest, CommanderStrikeCuesReachTheRenderer) {

  Game::Session::SessionContext session;
  const Game::Session::ScopedSession scope(session);
  World& world = session.world();
  world.request_render_snapshots(true);

  auto* entity = world.create_entity();
  entity->add_component<TransformComponent>();
  entity->add_component<UnitComponent>();
  entity->add_component<RenderableComponent>();
  auto* cues =
      entity->add_component<Engine::Core::CommanderSignaturePresentationComponent>();
  cues->entries.emplace_back();
  cues->entries.back().form = Engine::Core::CommanderSignatureForm::Slam;
  world.update(1.0F / 60.0F);

  auto snapshot = world.acquire_render_snapshot();
  ASSERT_NE(snapshot, nullptr);
  auto* copied = snapshot->get_entity(entity->get_id());
  ASSERT_NE(copied, nullptr);
  const auto* copied_cues =
      copied->get_component<Engine::Core::CommanderSignaturePresentationComponent>();
  ASSERT_NE(copied_cues, nullptr)
      << "commander strike cues never reach the renderer in the real game";
  ASSERT_EQ(copied_cues->entries.size(), 1U);
  EXPECT_EQ(copied_cues->entries.front().form,
            Engine::Core::CommanderSignatureForm::Slam);
}

TEST(RenderPublicationTest, AStillBuildingsCompletionFlareFadesAndEnds) {

  Game::Session::SessionContext session;
  const Game::Session::ScopedSession scope(session);
  World& world = session.world();
  world.request_render_snapshots(true);

  auto* entity = world.create_entity();
  entity->add_component<TransformComponent>();
  entity->add_component<UnitComponent>();
  entity->add_component<RenderableComponent>();
  entity->add_component<Engine::Core::BuildingComponent>();
  auto* flare = entity->add_component<Engine::Core::ProductionCompletionComponent>();
  const auto id = entity->get_id();
  world.update(1.0F / 60.0F);

  auto copied_remaining = [&]() -> std::optional<float> {
    auto snapshot = world.acquire_render_snapshot();
    auto* copied = snapshot != nullptr ? snapshot->get_entity(id) : nullptr;
    const auto* copied_flare =
        copied != nullptr
            ? copied->get_component<Engine::Core::ProductionCompletionComponent>()
            : nullptr;
    if (copied_flare == nullptr) {
      return std::nullopt;
    }
    return copied_flare->remaining;
  };

  for (int frame = 0; frame < 12; ++frame) {
    flare->remaining -= 0.1F;
    world.update(1.0F / 60.0F);
  }
  const auto ticking = copied_remaining();
  ASSERT_TRUE(ticking.has_value());
  EXPECT_FLOAT_EQ(*ticking, flare->remaining)
      << "the flare must fade in the snapshot, not freeze at its first copy";

  entity->remove_component<Engine::Core::ProductionCompletionComponent>();
  world.update(1.0F / 60.0F);
  EXPECT_FALSE(copied_remaining().has_value())
      << "a finished flare must leave the snapshot";
}

TEST(RenderPublicationTest, AnIdleHomeIsReusedUntilItsProductionChanges) {
  Game::Session::SessionContext session;
  const Game::Session::ScopedSession scope(session);
  World& world = session.world();
  world.request_render_snapshots(true);

  auto* home = world.create_entity();
  const auto home_id = home->get_id();
  home->add_component<TransformComponent>();
  home->add_component<UnitComponent>();
  home->add_component<RenderableComponent>();
  home->add_component<Engine::Core::BuildingComponent>();
  auto* production = home->add_component<Engine::Core::ProductionComponent>();
  ASSERT_NE(production, nullptr);
  production->manpower_available = 16;

  for (int frame = 0; frame < 6; ++frame) {
    world.update(1.0F / 60.0F);
  }
  const auto settled = world.render_publication_stats();
  for (int frame = 0; frame < 6; ++frame) {
    world.update(1.0F / 60.0F);
  }
  const auto idle = world.render_publication_stats();
  EXPECT_EQ(idle.entities_copied, settled.entities_copied)
      << "a home that is not hiring must not be copied on every publish: a city "
         "holds thousands of them";
  EXPECT_GT(idle.entities_reused, settled.entities_reused);

  production =
      world.get_entity(home_id)->get_component<Engine::Core::ProductionComponent>();
  ASSERT_NE(production, nullptr);
  production->manpower_available = 8;
  world.update(1.0F / 60.0F);

  EXPECT_GT(world.render_publication_stats().entities_copied, idle.entities_copied);
  auto snapshot = world.acquire_render_snapshot();
  ASSERT_NE(snapshot, nullptr);
  auto* copied = snapshot->get_entity(home_id);
  ASSERT_NE(copied, nullptr);
  const auto* copied_production =
      copied->get_component<Engine::Core::ProductionComponent>();
  ASSERT_NE(copied_production, nullptr);
  EXPECT_EQ(copied_production->manpower_available, 8)
      << "a change to the production state must still reach the renderer";
}
