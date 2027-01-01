#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../animation/combat_manifest.h"
#include "../systems/nation_id.h"
#include "../systems/projectile_kind.h"
#include "../systems/resource_types.h"
#include "../systems/unit_activity.h"
#include "../units/spawn_type.h"
#include "../units/troop_type.h"
#include "../wildlife/wildlife_species.h"
#include "entity.h"
#include "melee_intent.h"
#include "movement_facts.h"
#include "route.h"

namespace Game::Systems {
class MovementSystem;
} // namespace Game::Systems

namespace Engine::Core {

namespace Defaults {
inline constexpr int k_unit_default_health = 100;
inline constexpr float k_unit_default_vision_range = 12.0F;
inline constexpr float k_vision_reveal_scale = 1.5F;

inline constexpr float k_attack_default_range = 2.0F;
inline constexpr int k_attack_default_damage = 10;
inline constexpr float k_attack_melee_range = 1.5F;
inline constexpr float k_attack_height_tolerance = 2.0F;

inline constexpr float k_production_default_build_time = 4.0F;
inline constexpr int k_production_max_units = 10000;

inline constexpr float k_capture_required_time = 15.0F;

inline constexpr float k_hold_stand_up_duration = 2.0F;
inline constexpr float k_hold_kneel_duration = 1.5F;

inline constexpr float k_guard_enter_duration = 1.8F;
inline constexpr float k_guard_exit_duration = 1.4F;
inline constexpr float k_shell_raise_duration = 1.0F;
inline constexpr float k_shell_lower_duration = 0.9F;

inline constexpr float k_guard_default_radius = 10.0F;
inline constexpr float k_guard_return_threshold = 1.0F;
inline constexpr float k_corpse_hold_duration = 8.0F;
inline constexpr float k_corpse_sink_duration = 1.6F;
inline constexpr int k_corpse_budget = 96;
} // namespace Defaults

class TransformComponent {
public:
  TransformComponent(float x = 0.0F,
                     float y = 0.0F,
                     float z = 0.0F,
                     float rot_x = 0.0F,
                     float rot_y = 0.0F,
                     float rot_z = 0.0F,
                     float scale_x = 1.0F,
                     float scale_y = 1.0F,
                     float scale_z = 1.0F)
      : position{x, y, z}
      , rotation{rot_x, rot_y, rot_z}
      , scale{scale_x, scale_y, scale_z} {}

  struct Vec3 {
    float x, y, z;
  };
  Vec3 position;
  Vec3 rotation;
  Vec3 scale;

  // Derived each alignment pass. Single troops need the floor in addition
  // to the terrain resampled at render time. Never accumulate it in the cache.
  float building_elevation{0.0F};
  float desired_yaw = 0.0F;
  bool has_desired_yaw = false;
};

class RenderableComponent {
public:
  std::string renderer_id;
  bool visible{true};
  bool structure_foundation_visible{true};
  // A fallen company can still wear its former colours. Ownership, targeting
  // and tactical markers continue to follow UnitComponent::owner_id.
  int uniform_owner_id{0};
};

// Sparse identity for modded troops. Ordinary squads retain their original
// footprint and keep using the built-in type for simulation and rendering.
struct ModTroopComponent {
  std::string id;
};

class UnitComponent {
public:
  UnitComponent(int health = Defaults::k_unit_default_health,
                int max_health = Defaults::k_unit_default_health,
                float speed = 1.0F,
                float vision = Defaults::k_unit_default_vision_range)
      : health(health)
      , max_health(max_health)
      , speed(speed)
      , vision_range(vision) {}

  int health;
  int max_health;
  float speed;
  Game::Units::SpawnType spawn_type{Game::Units::SpawnType::Archer};
  int owner_id{0};
  float vision_range;
  Game::Systems::NationID nation_id{Game::Systems::NationID::RomanRepublic};
  bool uses_nation_formation_profile{false};

  int render_individuals_per_unit_override{0};

  int formation_files_override{0};

  int squad_strength{0};
  bool render_rider{true};
  bool building_upgraded{false};

  std::uint8_t battles_survived{0};
  std::uint8_t rank{0};

  static constexpr int k_veteran_xp = 5'000;
  int combat_xp{0};

  [[nodiscard]] auto is_veteran() const noexcept -> bool { return rank > 0; }

  [[nodiscard]] auto attacks_structures_only() const noexcept -> bool {
    return spawn_type == Game::Units::SpawnType::Ram ||
           spawn_type == Game::Units::SpawnType::SiegeTower;
  }

  [[nodiscard]] auto can_earn_veterancy() const -> bool {
    const auto troop = Game::Units::spawn_typeToTroopType(spawn_type);
    return troop && !Game::Units::is_commander_troop(*troop) &&
           !attacks_structures_only() && Game::Units::is_combatant_spawn(spawn_type);
  }
};

[[nodiscard]] inline auto resolve_surviving_individual_count(
    int health, int max_health, int individuals_per_unit) noexcept -> int {
  if (individuals_per_unit <= 0 || health <= 0) {
    return 0;
  }
  int const safe_max_health = std::max(1, max_health);
  float const ratio =
      std::clamp(health / static_cast<float>(safe_max_health), 0.0F, 1.0F);
  return std::max(1,
                  std::min(individuals_per_unit,
                           static_cast<int>(std::ceil(
                               ratio * static_cast<float>(individuals_per_unit)))));
}

class MovementComponent {
public:
  static constexpr float k_fell_short_slack = 0.75F;

  // The road it walks. Without one it stands, waits for one, or is led over a wall.
  [[nodiscard]] auto get_route() const -> const Route& { return route; }
  [[nodiscard]] auto get_has_target() const -> bool { return route.is_laid(); }
  [[nodiscard]] auto get_target_x() const -> float { return route.next_corner().x; }
  [[nodiscard]] auto get_target_y() const -> float { return route.next_corner().z; }
  [[nodiscard]] auto get_goal_x() const -> float { return route.end().x; }
  [[nodiscard]] auto get_goal_y() const -> float { return route.end().z; }
  void take_road(Route road) { route = std::move(road); }
  // Keeps the order but not the road to it: somebody is led there another way, or has
  // to wait for one.
  void leave_road() {
    route.clear();
    vx = 0.0F;
    vz = 0.0F;
  }
  // Comes as far along the road as the place it has got to.
  auto come_along(PlanarPoint place, float window) -> Route::Projection {
    auto const nearest = route.project(place, window);
    route.advance_to(nearest.along);
    return nearest;
  }

  // Where an order sends it, whether or not its road leads all the way there. Nowhere,
  // for one that keeps up with a place on the march or goes where the player steers it.
  [[nodiscard]] auto get_sent_to() const -> const std::optional<PlanarPoint>& {
    return sent_to;
  }
  void send_to(PlanarPoint place) { sent_to = place; }
  void walk_straight(PlanarPoint from, PlanarPoint to) {
    sent_to.reset();
    route.lay(from, to);
  }
  // It walks, or has yet to get on its way.
  [[nodiscard]] auto is_under_way() const -> bool { return route.is_laid() || sent_to; }
  // Where it means to get.
  [[nodiscard]] auto get_destination() const -> PlanarPoint {
    return sent_to.value_or(route.end());
  }
  // It has no road to where it is sent, or one that ends before.
  [[nodiscard]] auto falls_short() const -> bool {
    return sent_to && (!route.is_laid() ||
                       planar_length(*sent_to - route.end()) > k_fell_short_slack);
  }

  // Nothing is left of the last order, but whoever is walking does not halt for it.
  void begin_order(bool arrives_precisely = false, bool is_retargeted = false) {
    ++order_sequence;
    route.clear();
    sent_to.reset();
    precise_arrival = arrives_precisely;
    issuer_retargets = is_retargeted;
    following_formation_slot = false;
    declared_group_pace = 0.0F;
  }
  void stop() {
    leave_road();
    sent_to.reset();
    precise_arrival = false;
    structure_approach_target_id = 0;
  }

  [[nodiscard]] auto get_vx() const -> float { return vx; }
  [[nodiscard]] auto get_vz() const -> float { return vz; }
  [[nodiscard]] auto get_travelled() const -> float { return travelled; }
  void set_manual_velocity(float new_vx, float new_vz) {
    vx = new_vx;
    vz = new_vz;
  }

  void set_structure_approach_target(EntityID target_id) {
    structure_approach_target_id = target_id;
  }
  void clear_structure_approach_target() { structure_approach_target_id = 0; }
  [[nodiscard]] auto get_structure_approach_target() const -> EntityID {
    return structure_approach_target_id;
  }

  [[nodiscard]] auto get_precise_arrival() const -> bool { return precise_arrival; }
  // Whoever sent it thinks again by himself when it does not get there.
  [[nodiscard]] auto get_issuer_retargets() const -> bool { return issuer_retargets; }
  // It is after an enemy, or keeps its place in a line.
  [[nodiscard]] auto keeps_at_something_that_moves() const -> bool {
    return precise_arrival && issuer_retargets;
  }
  [[nodiscard]] auto get_following_formation_slot() const -> bool {
    return following_formation_slot;
  }
  [[nodiscard]] auto get_order_sequence() const -> std::uint64_t {
    return order_sequence;
  }
  [[nodiscard]] auto get_declared_group_pace() const -> float {
    return declared_group_pace;
  }

  [[nodiscard]] auto get_can_enter_forest() const -> bool { return can_enter_forest; }
  void set_can_enter_forest(bool allowed) { can_enter_forest = allowed; }

  [[nodiscard]] auto get_navigation_clearance() const -> float {
    return navigation_clearance;
  }
  void set_navigation_clearance(float radius) {
    navigation_clearance = std::max(0.0F, radius);
  }

private:
  friend class Game::Systems::MovementSystem;
  friend class Serialization;
  friend struct MovementTestAccess;

  Route route;
  std::optional<PlanarPoint> sent_to;

  float vx{0.0F}, vz{0.0F};
  float travelled{0.0F};

  float navigation_clearance{0.5F};
  bool can_enter_forest{true};

  bool precise_arrival{false};
  bool issuer_retargets{false};
  bool following_formation_slot{false};
  float declared_group_pace{0.0F};
  EntityID structure_approach_target_id{0};
  std::uint64_t order_sequence{0};
};

class MovementFactsComponent {
public:
  RootPoseFacts previous_root;
  DesiredMotionFacts desired;
  SteeringFacts steering;
  MotorFacts motor;
  MovementProgressFacts progress;
  TraversalLayoutFacts traversal;

  MovementDirectionSource direction_source{MovementDirectionSource::None};

  float last_accepted_speed{0.0F};

  void begin_tick() {
    desired = {};

    motor = {.blocked = motor.blocked,
             .has_contact = motor.has_contact,
             .contact_nx = motor.contact_nx,
             .contact_nz = motor.contact_nz};
  }
};

enum class PlayerOrderIntentKind : std::uint8_t {
  None,
  ManualMove,
  AttackMove
};

// What the player last told this troop. A fight may stop the troop, but only another
// order, or getting there, ends this one.
class PlayerOrderIntentComponent {
public:
  struct Destination {
    float x{0.0F};
    float z{0.0F};
    // The whole company was sent to this one spot. The troop gets a place of its
    // own once they are there.
    bool shared{false};
  };

  PlayerOrderIntentKind kind{PlayerOrderIntentKind::None};

  // None in a formation, which leads its troops itself.
  std::optional<Destination> destination;

  // It goes where it was told and starts no fights on the way.
  [[nodiscard]] auto keeps_to_the_walk() const -> bool {
    return kind == PlayerOrderIntentKind::ManualMove;
  }
};

// The legs of a march the player queued with Shift, front first. The leg being
// walked is the movement's own goal; QueuedMoveSystem starts the next once the
// troop stands idle. Any order given without Shift clears the queue.
class QueuedMovesComponent {
public:
  struct Leg {
    float x{0.0F};
    float y{0.0F};
    float z{0.0F};
    // Fight whatever is met on the way, as an attack-move does.
    bool attack_move{false};
    // The whole company goes to this one spot.
    bool shared{false};
  };
  static constexpr std::size_t k_max_legs = 16;

  std::vector<Leg> legs;
};

enum class MotionPresentationSource : std::uint8_t {
  None,
  Navigation,
  Chase,
  DirectControl,
  BuilderBypass,
  ForcedDisplacement
};

enum class MotionPresentationState : std::uint8_t {
  Idle,
  Turning,
  Walk,
  Run,
  Yielding,
  Recovering,
  ForcedDisplacement
};

class MotionPresentationComponent {
public:
  MotionPresentationComponent() = default;

  bool snapshot_valid{false};
  bool initialized{false};

  bool classified{false};
  float previous_x{0.0F}, previous_y{0.0F}, previous_z{0.0F};
  float previous_rotation_y{0.0F};
  float displacement_x{0.0F}, displacement_z{0.0F};
  float velocity_x{0.0F}, velocity_z{0.0F};
  float speed{0.0F};
  float direction_x{0.0F}, direction_z{1.0F};
  bool has_velocity{false};
  bool has_navigation_intent{false};
  bool has_chase_intent{false};
  bool attack_target_in_range{false};
  bool has_movement_target{false};
  float movement_target_x{0.0F}, movement_target_z{0.0F};
  MotionPresentationSource source{MotionPresentationSource::None};
  MotionPresentationState state{MotionPresentationState::Idle};
  bool state_changed{false};

  void set_state(MotionPresentationState next_state) noexcept {
    state_changed = state != next_state;
    state = next_state;
  }

  [[nodiscard]] auto is_idle_state() const noexcept -> bool {
    return state == MotionPresentationState::Idle;
  }
  [[nodiscard]] auto is_walk_state() const noexcept -> bool {
    return state == MotionPresentationState::Walk ||
           state == MotionPresentationState::ForcedDisplacement;
  }
  [[nodiscard]] auto is_run_state() const noexcept -> bool {
    return state == MotionPresentationState::Run;
  }
  [[nodiscard]] auto has_locomotion() const noexcept -> bool {
    return state == MotionPresentationState::Walk ||
           state == MotionPresentationState::Run ||
           state == MotionPresentationState::ForcedDisplacement;
  }
};

// The definitions live in component.cpp.
extern template auto Registry::storage() -> ComponentStorage<TransformComponent>&;
extern template auto Registry::emplace(EntityID) -> TransformComponent*;
extern template auto Registry::storage() -> ComponentStorage<UnitComponent>&;
extern template auto Registry::emplace(EntityID) -> UnitComponent*;
extern template auto Registry::storage() -> ComponentStorage<MovementComponent>&;
extern template auto Registry::emplace(EntityID) -> MovementComponent*;
extern template auto Registry::storage() -> ComponentStorage<RenderableComponent>&;
extern template auto Registry::emplace(EntityID) -> RenderableComponent*;

} // namespace Engine::Core
