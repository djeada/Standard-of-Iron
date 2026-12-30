#pragma once

#include <qvectornd.h>

namespace Engine::Core {
class Entity;
} // namespace Engine::Core

namespace Game::Systems {
class ProjectileSystem;
}

namespace Game::Systems::Combat {

[[nodiscard]] auto volley_damage_on_target(const Engine::Core::Entity& attacker,
                                           const Engine::Core::Entity& target,
                                           int damage) -> int;

// How an arrow is loosed at a man who fights in person: from the bow hand, as the
// archer is drawn, to the chest on the near side, where a shield can be in its way.
struct AimAtAMan {
  QVector3D loosed_from;
  QVector3D contact;
  // Where he stands when it comes, not when it is loosed.
  QVector3D stands_at;
};
[[nodiscard]] auto aim_at_a_man(Engine::Core::Entity& archer,
                                Engine::Core::Entity& man,
                                float missile_speed) -> AimAtAMan;

void spawn_rts_arrow_volley(Engine::Core::Entity* attacker,
                            Engine::Core::Entity* target,
                            ProjectileSystem* projectile_sys,
                            int damage);

} // namespace Game::Systems::Combat
