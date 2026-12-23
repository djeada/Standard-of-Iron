#include <QObject>
#include <QStringList>
#include <QVector3D>

#include <gtest/gtest.h>
#include <memory>
#include <mutex>
#include <vector>

#include "app/core/client_context.h"
#include "app/orders/command_controller.h"
#include "app/viewmodels/placement_view_model.h"
#include "game/core/component_core.h"
#include "game/core/component_gameplay.h"
#include "game/core/world.h"
#include "game/formation/unit_layout_state_system.h"
#include "game/map/map_transformer.h"
#include "game/map/terrain_service.h"
#include "game/session/selection_service.h"
#include "game/session/session_context.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/default_content.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/units/factory.h"
#include "game/units/spawn_type.h"

namespace {

using Engine::Core::EntityID;
using Game::Units::SpawnType;

class StubClientHost : public App::Core::ClientHost {
public:
  void ensure_initialized() override {}

  auto lock_frame() -> std::unique_lock<std::recursive_mutex> override {
    return std::unique_lock<std::recursive_mutex>(m_frame_mutex);
  }

  void set_cursor_mode(CursorMode) override {}

private:
  std::recursive_mutex m_frame_mutex;
};

class FormationPanelWiringTest : public ::testing::Test {
protected:
  void SetUp() override {
    Game::Systems::BuildingCollisionRegistry::instance().clear();
    Game::Map::TerrainService::instance().clear();
    Game::Systems::NavGrid::initialize(64, 64);

    m_factory = std::make_shared<Game::Units::UnitFactoryRegistry>();
    Game::Units::register_built_in_units(*m_factory);
    m_session = std::make_unique<Game::Session::SessionContext>();
    m_session->world().set_presentation_enabled(false);
    m_scope = std::make_unique<Game::Session::ScopedSession>(*m_session);
    Game::Map::MapTransformer::setFactoryRegistry(m_factory);
    Game::Systems::initialize_default_content(m_session->nations());

    m_selection = &m_session->selection();
    ASSERT_NE(m_selection, nullptr);

    m_commands = std::make_unique<App::Controllers::CommandController>(
        &m_session->world(), m_selection, nullptr);

    m_context.world = &m_session->world();
    m_context.commands = m_commands.get();
    m_context.local_owner_id = 1;

    m_placement =
        std::make_unique<App::ViewModels::PlacementViewModel>(m_context, m_host);
    QObject::connect(m_placement.get(),
                     &App::ViewModels::PlacementViewModel::formation_options_changed,
                     m_placement.get(),
                     [this]() {
                       ++m_options_changed;

                       m_intents_the_panel_saw.append(
                           m_placement->formation_options().value("intent").toString());
                     });
  }

  void TearDown() override {
    m_placement.reset();
    m_commands.reset();
    m_scope.reset();
    m_session.reset();
    Game::Map::MapTransformer::setFactoryRegistry(nullptr);
    Game::Map::TerrainService::instance().clear();
    Game::Systems::BuildingCollisionRegistry::instance().clear();
  }

  auto spawn_and_select(float x, float z) -> EntityID {
    Game::Units::SpawnParams params;
    params.position = QVector3D(x, 0.0F, z);
    params.player_id = 1;
    params.spawn_type = SpawnType::Swordsman;
    auto unit = m_factory->create(SpawnType::Swordsman, m_session->world(), params);
    if (!unit) {
      return 0;
    }
    m_selection->select_unit(unit->id());
    return unit->id();
  }

  void begin_placement() {
    for (int i = 0; i < 4; ++i) {
      ASSERT_NE(spawn_and_select(10.0F + static_cast<float>(i), 10.0F), 0U);
    }
    ASSERT_TRUE(m_commands->formation().on_formation_command().input_consumed);
    m_commands->formation().update_formation_placement(QVector3D(20, 0, 20));
    m_placement->publish_frame();
  }

  std::shared_ptr<Game::Units::UnitFactoryRegistry> m_factory;
  std::unique_ptr<Game::Session::SessionContext> m_session;
  std::unique_ptr<Game::Session::ScopedSession> m_scope;
  Game::Session::SelectionService* m_selection = nullptr;
  std::unique_ptr<App::Controllers::CommandController> m_commands;
  StubClientHost m_host;
  App::Core::ClientContext m_context;
  std::unique_ptr<App::ViewModels::PlacementViewModel> m_placement;
  int m_options_changed = 0;
  QStringList m_intents_the_panel_saw;
};

TEST_F(FormationPanelWiringTest, GuardProgressAndReleaseFollowTheTroopWithoutAnArmy) {
  const auto id = spawn_and_select(10, 10);
  ASSERT_NE(id, 0U);
  auto& world = m_session->world();
  world.try_get<Engine::Core::UnitComponent>(id)->nation_id =
      Game::Systems::NationID::RomanRepublic;
  Game::Formation::UnitLayoutStateSystem layouts;
  auto read = [&](float dt) {
    layouts.update(&world, dt);
    m_placement->publish_frame();
    return m_placement->selected_formation_status();
  };
  auto status = read(0.0F);
  EXPECT_FALSE(status.value("active").toBool());
  EXPECT_EQ(status.value("guard_layout").toString(), QStringLiteral("testudo"));
  EXPECT_EQ(status.value("unit_layout").toString(), QStringLiteral("ranks"));

  auto* guard = Engine::Core::get_or_add_component<Engine::Core::GuardModeComponent>(
      world.get_entity(id));
  ASSERT_NE(guard, nullptr);
  guard->active = true;
  status = read(0.0F);
  EXPECT_EQ(status.value("unit_layout").toString(), QStringLiteral("testudo"));
  EXPECT_EQ(status.value("stance").toString(), QStringLiteral("guard"));
  EXPECT_EQ(status.value("layout_phase").toString(), QStringLiteral("forming"));
  const auto* layout = world.try_get<Engine::Core::UnitLayoutStateComponent>(id);
  ASSERT_NE(layout, nullptr);
  status = read(layout->transition_seconds * 0.5F);
  EXPECT_EQ(status.value("layout_progress").toInt(), 50);

  guard->active = false;
  status = read(0.0F);
  EXPECT_EQ(status.value("layout_phase").toString(), QStringLiteral("breaking"));
  EXPECT_EQ(status.value("layout_progress").toInt(), 50);
  EXPECT_EQ(status.value("stance").toString(), QStringLiteral("free"));
  status = read(layout->transition_seconds);
  EXPECT_EQ(status.value("unit_layout").toString(), QStringLiteral("ranks"));
  EXPECT_EQ(status.value("layout_phase").toString(), QStringLiteral("formed"));
  EXPECT_EQ(status.value("layout_progress").toInt(), 100);
}

TEST_F(FormationPanelWiringTest, TheChosenFormationIsWhatThePanelReadsBack) {
  begin_placement();
  ASSERT_TRUE(m_placement->is_placing_formation());
  EXPECT_EQ(m_placement->formation_options().value("intent").toString(),
            QStringLiteral("faction_default"));

  m_placement->set_formation_intent(QStringLiteral("line"));

  m_placement->publish_frame();
  EXPECT_EQ(m_placement->formation_intent(), QStringLiteral("line"));
  EXPECT_EQ(m_placement->formation_options().value("intent").toString(),
            QStringLiteral("line"))
      << "the panel highlights whatever formation_options reports";
}

TEST_F(FormationPanelWiringTest, ThePanelIsToldToRefreshOnceTheChoiceIsPublished) {
  begin_placement();

  m_intents_the_panel_saw.clear();
  m_placement->set_formation_intent(QStringLiteral("column"));

  m_placement->publish_frame();
  EXPECT_TRUE(m_intents_the_panel_saw.contains(QStringLiteral("column")))
      << "the panel is only ever told to re-read while the published frame still "
         "holds the old choice, so the new formation never highlights; it saw "
      << m_intents_the_panel_saw.join(QStringLiteral(", ")).toStdString();
}

TEST_F(FormationPanelWiringTest, AChoiceMadeWithTheMouseStillOverThePanelStillLands) {

  begin_placement();
  m_placement->publish_frame();

  for (const char* intent : {"line", "column", "defensive", "faction_default"}) {
    m_intents_the_panel_saw.clear();
    m_placement->set_formation_intent(QString::fromLatin1(intent));
    m_placement->publish_frame();
    EXPECT_EQ(m_placement->formation_options().value("intent").toString(),
              QString::fromLatin1(intent));
    EXPECT_TRUE(m_intents_the_panel_saw.contains(QString::fromLatin1(intent)))
        << intent << " never reached the panel";
  }
}

TEST_F(FormationPanelWiringTest, AStillFrameDoesNotSpamThePanel) {
  begin_placement();
  m_placement->publish_frame();

  m_options_changed = 0;
  m_placement->publish_frame();
  m_placement->publish_frame();
  EXPECT_EQ(m_options_changed, 0)
      << "an unchanged frame must not force the panel to rebuild";
}

TEST_F(FormationPanelWiringTest, TheIntentListReachesThePanelWhenPlacementBegins) {
  begin_placement();
  const QStringList intents = m_placement->formation_intents();
  EXPECT_FALSE(intents.isEmpty());
  EXPECT_TRUE(intents.contains(QStringLiteral("line")));
}

TEST_F(FormationPanelWiringTest, AnEmptySelectionExplainsWhyPlacementCannotStart) {
  const auto result = m_commands->formation().on_formation_command();
  EXPECT_FALSE(m_commands->formation().is_placing_formation());
  EXPECT_TRUE(result.order.rejected());
  EXPECT_EQ(result.order.reason, App::Core::no_selection_reason().text);
}

TEST_F(FormationPanelWiringTest, AvailabilityFollowsTheDoctrineInThePreview) {
  begin_placement();
  const auto triplex = QStringLiteral("triplex_acies");
  auto reason = [&]() {
    m_placement->publish_frame();
    return m_placement->formation_options()
        .value("unavailable_reasons")
        .toMap()
        .value(triplex)
        .toString();
  };

  m_placement->set_formation_doctrine_override(QStringLiteral("rome"));
  EXPECT_TRUE(reason().isEmpty());
  m_placement->set_formation_doctrine_override(QStringLiteral("carthage"));
  const auto blocked = reason();
  EXPECT_FALSE(blocked.isEmpty());
  EXPECT_EQ(blocked, m_placement->formation_intent_unavailable_reason(triplex));
  m_placement->set_formation_doctrine_override(QStringLiteral("rome"));
  EXPECT_TRUE(reason().isEmpty());
}

TEST_F(FormationPanelWiringTest, ExplicitDragFacesOneTroopWithoutOfferingArmyOrders) {
  ASSERT_NE(spawn_and_select(10, 10), 0U);
  auto& controller = m_commands->formation();
  ASSERT_TRUE(controller.on_formation_command().input_consumed);
  controller.begin_formation_drag(QVector3D(0, 0, 0));
  controller.update_formation_drag(QVector3D(5, 0, 0));
  controller.end_formation_drag();
  m_placement->publish_frame();
  const auto options = m_placement->formation_options();
  EXPECT_TRUE(options.value("single_unit").toBool());
  EXPECT_TRUE(options.value("plan_valid").toBool());
  EXPECT_TRUE(options.value("facing_explicit").toBool());
  EXPECT_TRUE(m_placement->formation_intents().isEmpty());
  EXPECT_TRUE(options.value("unavailable_reasons").toMap().isEmpty());
  const auto& preview = controller.formation_preview();
  ASSERT_EQ(preview.slot_list.size(), 1U);
  EXPECT_FLOAT_EQ(options.value("facing_degrees").toFloat(),
                  preview.slot_list.front().facing);
  int deployed = 0;
  QObject::connect(m_commands.get(),
                   &App::Controllers::CommandController::formation_deployed,
                   m_commands.get(),
                   [&](int count) { deployed += count; });
  controller.confirm_formation_placement();
  EXPECT_EQ(deployed, 1);
  EXPECT_FALSE(controller.is_placing_formation());
}

TEST_F(FormationPanelWiringTest, RejectedOrderDoesNotAnnounceDeployment) {
  begin_placement();
  ASSERT_TRUE(m_commands->formation().formation_preview().valid);
  int deployed = 0;
  QString refusal;
  QObject::connect(m_commands.get(),
                   &App::Controllers::CommandController::formation_deployed,
                   m_commands.get(),
                   [&](int count) { deployed += count; });
  QObject::connect(m_commands.get(),
                   &App::Controllers::CommandController::order_feedback,
                   m_commands.get(),
                   [&](const App::Core::OrderOutcome& outcome) {
                     if (outcome.rejected()) {
                       refusal = outcome.reason;
                     }
                   });
  // The plan still fits the terrain, but the selected troops changed hands.
  for (const auto id : m_selection->get_selected_units()) {
    auto* unit = m_session->world().try_get<Engine::Core::UnitComponent>(id);
    ASSERT_NE(unit, nullptr);
    unit->owner_id = 2;
  }
  m_commands->formation().confirm_formation_placement();
  EXPECT_FALSE(m_commands->formation().is_placing_formation());
  EXPECT_FALSE(refusal.isEmpty());
  EXPECT_EQ(deployed, 0);
}

} // namespace
