#pragma once

#include <QVector3D>

#include <cstdint>
#include <optional>

#include "../../core/component_combat.h"
#include "../../core/entity.h"

namespace Engine::Core {
class World;
}

namespace Game::Units {
enum class SpawnType : std::uint8_t;
}

namespace Game::Systems::Combat {

struct DamageApplicationResult {
  int previous_health{0};
  int new_health{0};
  int applied_damage{0};
  bool killed{false};
  int queued_soldier_casualties{0};
};

// How a blow landed, for everything that shows or sounds it.
struct HitManner {
  // A shield took it: the body shows a block and the hit sounds like one.
  bool on_shield{false};
  // For blows nobody struck (a rockfall): the kind of attacker to sound like.
  std::optional<Game::Units::SpawnType> sourceless_as{};
  // Only a commander action or an aimed shot can earn commander experience.
  // Other blows still count towards troop veterancy and kill attribution.
  bool direct_attack{false};
};

struct HitImpulse {
  std::optional<QVector3D> contact_point{};
  float weapon_speed{0.0F};
};

inline constexpr float k_reference_weapon_speed = 9.0F;

DamageApplicationResult
apply_unit_damage(Engine::Core::World* world,
                  Engine::Core::Entity* target,
                  int damage,
                  Engine::Core::EntityID attacker_id = 0,
                  std::optional<QVector3D> contact_point = std::nullopt,
                  std::optional<std::uint16_t> preferred_soldier_slot = std::nullopt,
                  float impact_speed = 0.0F,
                  HitManner manner = {});

void begin_death_sequence(Engine::Core::Entity* target, Engine::Core::Entity* attacker);

void apply_hit_feedback(Engine::Core::Entity* target,
                        Engine::Core::EntityID attacker_id,
                        Engine::Core::World* world);

void apply_hit_feedback(Engine::Core::Entity* target,
                        Engine::Core::EntityID attacker_id,
                        Engine::Core::World* world,
                        Engine::Core::HitReactionKind kind,
                        const HitImpulse& impulse = {});

void apply_melee_reaction_feedback(Engine::Core::World* world,
                                   Engine::Core::Entity* target,
                                   Engine::Core::EntityID attacker_id,
                                   Engine::Core::HitReactionKind kind);

// Where the wound was given, or somewhere under the target when nobody knows.
void spawn_blood_stain(Engine::Core::World* world,
                       const Engine::Core::Entity* target,
                       float spread = 0.0F,
                       std::uint32_t variation = 0U,
                       const std::optional<QVector3D>& wound = std::nullopt);

// Takes `amount` from a body's poise, giving it a pool sized to what it is the
// first time. Returns true when that empties the pool: the body is staggered,
// and gets half its poise back so the next blow cannot simply repeat it.
[[nodiscard]] auto spend_poise(Engine::Core::Entity& body, float amount) -> bool;

void add_or_extend_stagger(Engine::Core::Entity* entity, float duration);

void add_or_extend_stagger(Engine::Core::Entity* entity,
                           float duration,
                           Engine::Core::StaggerTier tier);

} // namespace Game::Systems::Combat
