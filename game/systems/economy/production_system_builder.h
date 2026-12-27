#pragma once

namespace Engine::Core {
class World;
class Entity;
} // namespace Engine::Core

namespace Game::Systems::ProductionTasks {

void advance_builders(Engine::Core::World& world, float delta_time);

// Takes a crew off everything it has in hand and in its queue: it is called away, goes
// up in another crew or falls. Other crews carry on with what they share. What nobody
// carries on with gives its cost back, and a tree or stone is there for others again.
void leave_jobs(Engine::Core::World& world, Engine::Core::Entity& crew);

} // namespace Game::Systems::ProductionTasks
