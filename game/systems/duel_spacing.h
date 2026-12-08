#pragma once

namespace Engine::Core {
class Entity;
}

namespace Game::Systems::DuelSpacing {

[[nodiscard]] auto is_duel_body(const Engine::Core::Entity& entity) -> bool;

// How far apart two single fighters stand, all of it measured from the
// weapons they are drawn holding.
struct Standoff {
  // Where `self` has to be for his own blow to land.
  float striking{0.0F};
  // Where the two of them settle: the distance at which both blows land. It is
  // the same for either of them, so neither chases the other round the field.
  float preferred{0.0F};
  // Closer than this and the two bodies are standing in each other.
  float minimum{0.0F};
};

[[nodiscard]] auto standoff_between(const Engine::Core::Entity& self,
                                    const Engine::Core::Entity& opponent) -> Standoff;

} // namespace Game::Systems::DuelSpacing
