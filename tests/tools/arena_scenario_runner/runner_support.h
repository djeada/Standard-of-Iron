#pragma once

#include <QString>

#include "game/core/world.h"
#include "tools/arena/arena_scenario.h"

namespace TestSupport::ArenaRunner {

auto make_entity_host(Engine::Core::World& world) -> Arena::ArenaScenarioHost;
auto minimal_definition() -> Arena::ArenaScenarioDefinition;
auto contains_code(const Arena::ArenaScenarioReport& report,
                   const QString& code) -> bool;

} // namespace TestSupport::ArenaRunner
