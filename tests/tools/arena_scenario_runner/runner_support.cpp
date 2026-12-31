#include "tests/tools/arena_scenario_runner/runner_support.h"

#include <algorithm>

#include "game/core/component.h"
#include "game/core/component_gameplay.h"
#include "game/units/spawn_type.h"
#include "tools/arena/arena_scenarios.h"

namespace TestSupport::ArenaRunner {

auto make_entity_host(Engine::Core::World& world) -> Arena::ArenaScenarioHost {
  Arena::ArenaScenarioHost host;
  host.spawn_unit = [&world](const Arena::ArenaScenarioGroup& group,
                             const QVector3D& position) {
    auto* entity = world.create_entity();
    entity->add_component<Engine::Core::TransformComponent>(
        position.x(), position.y(), position.z());
    auto* unit = entity->add_component<Engine::Core::UnitComponent>();
    unit->owner_id = group.owner_id;
    unit->spawn_type = Game::Units::spawn_typeFromTroopType(group.troop_type);
    unit->health = group.health_override > 0 ? group.health_override : 100;
    unit->max_health = group.max_health_override > 0 ? group.max_health_override : 100;
    entity->add_component<Engine::Core::MovementComponent>();
    entity->add_component<Engine::Core::AttackComponent>();
    if (Game::Units::is_commander_troop(group.troop_type)) {
      entity->add_component<Engine::Core::CommanderComponent>();
    }
    return entity->get_id();
  };
  host.find_unit = [](Engine::Core::EntityID) -> Game::Units::Unit* {
    return nullptr;
  };
  host.set_camera = [](const auto&, const auto&) {
  };
  host.set_force_full_creature_lod = [](bool) {
  };
  return host;
}

auto minimal_definition() -> Arena::ArenaScenarioDefinition {
  Arena::ArenaScenarioDefinition scenario;
  scenario.id = QStringLiteral("runner_test");
  scenario.label = QStringLiteral("Runner Test");
  scenario.duration_seconds = 1.0F;
  scenario.groups = {{QStringLiteral("blue"),
                      Game::Units::TroopType::Swordsman,
                      Game::Systems::NationID::RomanRepublic,
                      1,
                      2,
                      1,
                      QVector3D(-2.0F, 0.0F, 0.0F),
                      QVector3D(1.0F, 0.0F, 0.0F)},
                     {QStringLiteral("red"),
                      Game::Units::TroopType::Spearman,
                      Game::Systems::NationID::Carthage,
                      2,
                      1,
                      1,
                      QVector3D(2.0F, 0.0F, 0.0F)}};
  Arena::ArenaScenarioStep attack;
  attack.trigger = {Arena::ScenarioTriggerKind::AtTime, 0.0F};
  attack.command = Arena::ScenarioCommandKind::Attack;
  attack.group = QStringLiteral("blue");
  attack.target_group = QStringLiteral("red");
  scenario.steps = {attack};
  scenario.expectations = {{Arena::ArenaExpectationKind::NoRootTeleport}};
  return scenario;
}

auto contains_code(const Arena::ArenaScenarioReport& report,
                   const QString& code) -> bool {
  return std::any_of(report.issues.begin(),
                     report.issues.end(),
                     [&code](const auto& issue) { return issue.code == code; });
}

} // namespace TestSupport::ArenaRunner
