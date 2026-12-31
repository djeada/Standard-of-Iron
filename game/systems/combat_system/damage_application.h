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
  std::optional<QVector3D> contact_point{};
  // Set for every projectile, including those that bypass shields.
  // An empty value means this was a direct blow.
  std::optional<float> projectile_multiplier{};
  std::optional<std::uint16_t> soldier_slot{};
  float weapon_speed{0.0F};
  // Which way the weapon was going, as a unit vector. Null when nobody knows.
  QVector3D travel{0.0F, 0.0F, 0.0F};
  Engine::Core::HitReactionKind reaction{Engine::Core::HitReactionKind::Flinch};
  // For blows nobody struck (a rockfall), the kind of attacker to sound like.
  std::optional<Game::Units::SpawnType> sourceless_as{};
  // Only commander actions and aimed shots award commander experience.
  bool direct_attack{false};
  // A burn eating at the body. It takes health; it does not land like a blow.
  bool over_time{false};
  // The weight of the animal he rides and no weapon.
  bool trampled{false};
  // A lingering effect can outlive the device that caused it.
  int effect_owner_id{0};

  [[nodiscard]] auto on_shield() const -> bool {
    return reaction == Engine::Core::HitReactionKind::Block;
  }
};

inline constexpr float k_reference_weapon_speed = 9.0F;

DamageApplicationResult apply_unit_damage(Engine::Core::World* world,
                                          Engine::Core::Entity* target,
                                          int damage,
                                          Engine::Core::EntityID attacker_id = 0,
                                          const HitManner& manner = {});

void begin_death_sequence(Engine::Core::Entity* target, Engine::Core::Entity* attacker);

void apply_hit_feedback(Engine::Core::Entity* target,
                        Engine::Core::EntityID attacker_id,
                        Engine::Core::World* world,
                        const HitManner& manner = {});

// The instant a weapon bites, the man it bites stays as he is. Only another commander
// can do that to a commander led in person.
void hold_at_contact(Engine::Core::Entity& struck,
                     const Engine::Core::Entity* attacker,
                     float seconds);

// A man on his own two feet, whom a blow can shove about and stop in what he is doing.
[[nodiscard]] auto gives_to_a_blow(const Engine::Core::Entity& body) -> bool;

// Takes `amount` from a body's poise, giving it a pool sized to what it is the
// first time. Returns true when that empties the pool: the body is staggered,
// and gets half its poise back so the next blow cannot simply repeat it.
[[nodiscard]] auto spend_poise(Engine::Core::Entity& body, float amount) -> bool;

void add_or_extend_stagger(Engine::Core::Entity* entity, float duration);

void add_or_extend_stagger(Engine::Core::Entity* entity,
                           float duration,
                           Engine::Core::StaggerTier tier);

} // namespace Game::Systems::Combat
