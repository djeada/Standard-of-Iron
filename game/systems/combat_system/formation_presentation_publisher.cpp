#include "formation_presentation_publisher.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <utility>
#include <vector>

#include "../../core/ambient_session.h"
#include "../../core/component.h"
#include "../../core/world.h"
#include "../../formation/army_formation_registry.h"
#include "../../map/scatter/world_prop_clearance_index.h"
#include "../../map/terrain_service.h"
#include "../../units/spawn_type.h"
#include "../building_collision_registry.h"
#include "../navigation/nav_grid.h"
#include "../navigation/pathfinding.h"
#include "../rigid_bodies.h"
#include "combat_utils.h"
#include "formation_combat_roles.h"
#include "formation_crowd.h"
#include "formation_local_frame.h"
#include "formation_slot_directive.h"
#include "formation_structure_facade.h"
#include "formation_surround.h"
#include "formation_terrain_constraint.h"
#include "game/util/planar_math.h"
#include "soldier_exchange.h"
#include "target_rules.h"

namespace Game::Systems::Combat {
namespace {

using Soldier = Engine::Core::FormationSoldierPresentation;

void tick_formation_hit(Engine::Core::Entity& entity, float delta_time) {
  auto* hit = entity.get_component<Engine::Core::FormationHitPresentationComponent>();
  if (hit == nullptr) {
    return;
  }
  float const dt = std::max(0.0F, delta_time);
  bool active = false;
  for (auto& entry : hit->slot_hits) {
    entry.remaining = std::max(0.0F, entry.remaining - dt);
    active |= entry.remaining > 0.0F;
  }
  if (!active) {
    entity.remove_component<Engine::Core::FormationHitPresentationComponent>();
    return;
  }
  ++hit->revision;
}

auto collect_damage_carriers(Engine::Core::Entity& entity,
                             const Engine::Core::FormationContactComponent* contact)
    -> std::vector<DamageCarrier> {
  std::vector<DamageCarrier> carriers;
  if (contact == nullptr) {
    return carriers;
  }
  carriers.reserve(contact->fronts.size());
  for (auto const& front : contact->fronts) {
    if (!front.outgoing || !front.in_contact) {
      continue;
    }
    auto const carrier = FormationCombat::select_damage_engagement_pair(
        entity, front.opponent_id, front.engagement_pairs);
    carriers.push_back({&front,
                        carrier.has_value()
                            ? std::optional<std::uint16_t>{carrier->attacker_slot}
                            : std::nullopt});
  }
  return carriers;
}

// What every company is published from in the same tick.
struct Tick {
  LayoutCache& layouts;
  const Game::Formation::ArmyFormationRegistry* formations;
  const CrowdBoard& crowd;
  const SurroundBoard& surrounds;
  const BoxField& props;
  const BoxField& walls;
  const BoxField& rails;
  // Wagons and stairs, which come and go without a prop or a house changing.
  const BoxField& standing;
  const std::vector<bool>& moved;
  // The tick, the props and the houses, as one number.
  std::uint64_t rest_key{0U};
  float delta_time{0.0F};
};

// Navigation revisions change whenever the terrain or its bridges change.
auto bridge_rails(const Game::Map::TerrainService* terrain) -> const BoxField& {
  thread_local std::uint64_t revision = 0U;
  thread_local BoxField rails;
  auto const current =
      terrain != nullptr ? terrain->navigation_topology_revision() : 0U;
  if (revision != current) {
    std::vector<TurnedBox> boxes;
    if (auto const* map = terrain != nullptr ? terrain->get_height_map() : nullptr) {
      for (auto const& bridge : map->get_bridges()) {
        append_bridge_rails(bridge, map->get_tile_size(), boxes);
      }
    }
    rails.build(std::move(boxes), 8.0F);
    revision = current;
  }
  return rails;
}

// What stands round one company while it is published.
struct Surroundings {
  std::vector<TurnedBox> obstacles;
  std::size_t moving{0U};
  std::vector<TurnedBox> walls;
};

auto place_of(const Engine::Core::TransformComponent& transform) -> PlanarPoint {
  return {.x = transform.position.x, .z = transform.position.z};
}

// From the middle of the company to the furthest side of its furthest man.
auto soldier_reach(const EntityFrame& frame) -> float {
  float reach_sq = 0.0F;
  auto const include = [&](float x, float z) {
    reach_sq = std::max(reach_sq, x * x + z * z);
  };
  // The first tick has no previous positions to reveal a displaced post.
  // Include all sources of the actual slots, even on a split or a reform.
  for (auto const& slot : frame.layout.live_slots) {
    include(slot.local_x, slot.local_z);
  }
  if (frame.traversal != nullptr) {
    for (auto const& slot : frame.traversal->slot_states) {
      include(slot.current_local_x, slot.current_local_z);
    }
  }
  if (frame.surround != nullptr) {
    for (auto const& spot : *frame.surround) {
      if (spot.active) {
        include(spot.local_x, spot.local_z);
      }
    }
  }
  auto const company = place_of(*frame.actor);
  if (frame.reform != nullptr) {
    for (auto const& walker : frame.reform->soldiers) {
      include(walker.world_x - company.x, walker.world_z - company.z);
    }
  }
  for (auto const& soldier : frame.presentation.soldiers) {
    if (soldier.alive && soldier.world_motion_valid) {
      include(soldier.world_x - company.x, soldier.world_z - company.z);
    }
  }
  return std::sqrt(reach_sq) + frame.layout.body_radius + frame.structure.render_shift;
}

// The wagons and stairs his men could walk into. A company does not rest through a
// change of these, so they are looked for before it is asked whether it may.
void look_for_standing(EntityFrame& frame, const Tick& tick, Surroundings& around) {
  around.obstacles.clear();
  around.moving = 0U;
  if (frame.actor != nullptr && !tick.standing.boxes().empty()) {
    float const reach = soldier_reach(frame) + k_obstacle_awareness;
    thread_local std::vector<std::uint32_t> found;
    found.clear();
    tick.standing.for_each_near(place_of(*frame.actor), reach, [](std::uint32_t i) {
      found.push_back(i);
    });
    // Moving bodies first, preserving the field's order within each group.
    std::ranges::sort(found, {}, [&](std::uint32_t i) {
      return std::pair{!tick.moved[i], i};
    });
    for (auto const i : found) {
      around.obstacles.push_back(tick.standing.boxes()[i]);
      if (tick.moved[i]) {
        ++around.moving;
      }
    }
  }
  frame.obstacles = around.obstacles;
}

// Everything else they step round or keep to one side of.
void look_round(EntityFrame& frame, const Tick& tick, Surroundings& around) {
  if (frame.actor == nullptr) {
    return;
  }
  auto const company = place_of(*frame.actor);
  float const reach = soldier_reach(frame);
  tick.props.gather_near(company, reach + k_obstacle_awareness, around.obstacles);
  around.walls.clear();
  // Work and melee change the desired post, never which buildings are solid.
  float const wall_reach = reach * 2.0F + k_wall_awareness;
  tick.walls.gather_near(company, wall_reach, around.walls);
  tick.rails.gather_near(company, wall_reach, around.walls);
  frame.obstacles = around.obstacles;
  frame.moving_obstacles = frame.obstacles.first(around.moving);
  frame.walls = around.walls;
  // One lookup covers the whole company on open ground. A walkable
  // platform can have a floor without any solid walls.
  if (frame.walls.empty() && frame.layout.live_slots.size() > 1U) {
    frame.open_floor_half_width = reach;
    Pathfinding::building_collisions().for_each_blocker_near(
        company.x, company.z, reach + frame.visual_reach(), [&](const auto&) {
          frame.open_floor_half_width = 0.0F;
        });
  }
}

void advance_squad_reform(Engine::Core::SquadReformComponent* reform,
                          const Engine::Core::TransformComponent* actor,
                          float delta_time) {
  if (reform == nullptr) {
    return;
  }
  reform->remaining_seconds -= std::max(0.0F, delta_time);
  if (reform->remaining_seconds <= 0.0F || actor == nullptr) {
    reform->soldiers.clear();
  }
}

void finish_squad_reform(Engine::Core::World& world,
                         Engine::Core::Entity& entity,
                         Engine::Core::SquadReformComponent* reform,
                         const FormationCombat::FormationLayout& layout) {
  if (reform == nullptr) {
    return;
  }
  std::erase_if(reform->soldiers, [&layout](auto const& entry) {
    return find_live_slot(layout, entry.slot_index) == nullptr;
  });
  if (reform->soldiers.empty()) {
    world.remove<Engine::Core::SquadReformComponent>(entity.get_id());
  }
}

struct FrontFacts {
  Engine::Core::EntityID outgoing_target{0U};
  bool outgoing_melee{false};
  bool melee_ordered{false};
  bool in_melee_contact{false};
  Engine::Core::EntityID display_target{0U};
};

auto read_front_facts(const Engine::Core::AttackComponent* attack,
                      const Engine::Core::AttackTargetComponent* target_ref,
                      const Engine::Core::FormationContactComponent* contact)
    -> FrontFacts {
  FrontFacts facts;
  facts.outgoing_target = target_ref != nullptr ? target_ref->target_id : 0U;
  facts.outgoing_melee = is_melee_mode(attack) && facts.outgoing_target != 0U;
  bool const incoming_contact =
      contact != nullptr && std::any_of(contact->fronts.begin(),
                                        contact->fronts.end(),
                                        [](auto const& front) {
                                          return !front.outgoing && front.in_contact;
                                        });
  facts.melee_ordered = facts.outgoing_melee || incoming_contact;
  facts.in_melee_contact = (attack != nullptr && attack->in_melee_lock) ||
                           (contact != nullptr && std::any_of(contact->fronts.begin(),
                                                              contact->fronts.end(),
                                                              [](auto const& front) {
                                                                return front.in_contact;
                                                              }));

  facts.display_target = facts.outgoing_target;
  if (facts.display_target == 0U && contact != nullptr) {
    auto const first_contact =
        std::find_if(contact->fronts.begin(),
                     contact->fronts.end(),
                     [](auto const& front) { return front.in_contact; });
    if (first_contact != contact->fronts.end()) {
      facts.display_target = first_contact->opponent_id;
    }
  }
  return facts;
}

auto single_body_opponent(Engine::Core::World& world,
                          Engine::Core::EntityID id) -> Engine::Core::Entity* {
  auto* opponent = world.get_entity(id);
  if (opponent == nullptr || is_building(opponent) ||
      FormationCombat::has_formation_slots(*opponent) ||
      world.has<Engine::Core::ElephantComponent>(id) ||
      world.has<Engine::Core::WildlifeComponent>(id)) {
    return nullptr;
  }
  return opponent;
}

auto surrounds_its_opponent(Engine::Core::World& world,
                            Engine::Core::Entity& entity,
                            const FrontFacts& facts) -> Engine::Core::Entity* {
  auto const id = entity.get_id();
  if (!facts.melee_ordered || facts.display_target == 0U ||
      world.has<Engine::Core::WallWalkerComponent>(id) ||
      world.has<Engine::Core::RaftRiderComponent>(id)) {
    return nullptr;
  }
  auto* opponent = single_body_opponent(world, facts.display_target);
  auto const* actor = world.try_get<Engine::Core::TransformComponent>(id);
  auto const* target =
      opponent != nullptr
          ? world.try_get<Engine::Core::TransformComponent>(opponent->get_id())
          : nullptr;
  if (actor == nullptr || target == nullptr ||
      Game::Systems::planar_length(actor->position.x - target->position.x,
                                   actor->position.z - target->position.z) >
          k_surround_reach) {
    return nullptr;
  }
  return opponent;
}

void enlist_surrounders(Engine::Core::World& world,
                        LayoutCache& layouts,
                        SurroundBoard& board) {
  board.clear();
  for (auto [entity_ref, entity_unit] :
       world.entity_view<Engine::Core::UnitComponent>()) {
    if (entity_unit.health <= 0 || !FormationCombat::has_formation_slots(entity_ref)) {
      continue;
    }
    auto const id = entity_ref.get_id();
    auto const facts =
        read_front_facts(world.try_get<Engine::Core::AttackComponent>(id),
                         world.try_get<Engine::Core::AttackTargetComponent>(id),
                         world.try_get<Engine::Core::FormationContactComponent>(id));
    auto* opponent = surrounds_its_opponent(world, entity_ref, facts);
    if (opponent == nullptr) {
      continue;
    }
    auto const& layout = layouts.for_entity(entity_ref);
    if (layout.live_slots.size() < 2U) {
      continue;
    }
    auto const& actor = *world.try_get<Engine::Core::TransformComponent>(id);
    auto const& target =
        *world.try_get<Engine::Core::TransformComponent>(opponent->get_id());
    board.enlist(
        opponent->get_id(),
        id,
        surround_approach(
            target.position.x, target.position.z, actor.position.x, actor.position.z),
        static_cast<int>(layout.live_slots.size()));
  }
  board.allot();
}

auto squad_speed_of(Engine::Core::World& world, Engine::Core::EntityID id) -> float {
  if (auto const* movement = world.try_get<Engine::Core::MovementComponent>(id)) {
    return Game::Systems::planar_length(movement->get_vx(), movement->get_vz());
  }
  return 0.0F;
}

auto passability_of(Engine::Core::World& world,
                    Engine::Core::EntityID id) -> Pathfinding::Passability {
  auto const* movement = world.try_get<Engine::Core::MovementComponent>(id);
  return movement != nullptr && movement->get_can_enter_forest()
             ? Pathfinding::Passability::Light
             : Pathfinding::Passability::Heavy;
}

// A standing company costs as much to publish as a marching one, and a city
// garrison is nearly all standing companies. Publishing is a pure function of
// what it reads and of the soldiers it published last, so once a full pass has
// changed nothing, the next pass over the same inputs changes nothing either
// and can be left out. RestKey gathers every input of that pass; anything it
// cannot hash (a fight, a reform, a raft) makes the company
// ineligible instead.
class RestKey {
public:
  template <std::integral Value>
  void add(Value value) noexcept {
    mix(static_cast<std::uint64_t>(value));
  }
  void add(float value) noexcept { mix(std::bit_cast<std::uint32_t>(value)); }
  void add(const FormationCombat::SoldierSlot& slot) noexcept {
    add((std::uint64_t{slot.index} << 32U) | (std::uint64_t{slot.row} << 16U) |
        std::uint64_t{slot.col});
    add(slot.local_x);
    add(slot.local_z);
    add(slot.local_yaw);
    add(slot.world_x);
    add(slot.world_z);
  }
  void add(const TurnedBox& box) noexcept {
    add(box.center_x);
    add(box.center_z);
    add(box.half_x);
    add(box.half_z);
    add(box.cosine);
    add(box.sine);
  }
  [[nodiscard]] auto value() const noexcept -> std::uint64_t {
    return m_hash == 0U ? 1U : m_hash;
  }

private:
  void mix(std::uint64_t value) noexcept {
    m_hash ^= value + 0x9e3779b97f4a7c15ULL + (m_hash << 6U) + (m_hash >> 2U);
  }

  std::uint64_t m_hash{0xcbf29ce484222325ULL};
};

auto still_world_key(Engine::Core::World& world,
                     const Game::Map::WorldPropClearanceIndex* props,
                     float delta_time) -> std::uint64_t {
  RestKey key;
  key.add(delta_time);
  auto const* terrain = Game::Session::services_for(world).terrain;
  key.add(static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(terrain)));
  if (terrain != nullptr) {
    key.add(terrain->navigation_topology_revision());
    key.add(terrain->world_props_revision());
  }
  key.add(static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(props)));
  auto const* pathfinder = NavGrid::get_pathfinder();
  key.add(static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(pathfinder)));
  if (pathfinder != nullptr) {
    key.add(pathfinder->navigation_revision());
    key.add(pathfinder->obstruction_revision());
  }
  auto const& buildings = Pathfinding::building_collisions();
  key.add(static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(&buildings)));
  key.add(buildings.blocker_revision());
  key.add(Game::Systems::BuildingCollisionRegistry::get_grid_padding());
  return key.value();
}

constexpr std::size_t k_rest_obstacles = 9U;

// The first thing that keeps a company from resting, by its place in the verification
// report. Nothing for one that may rest.
auto rest_obstacle(const EntityFrame& frame,
                   const FrontFacts& facts) -> std::optional<std::size_t> {
  std::array<bool, k_rest_obstacles> const obstacles{
      frame.actor == nullptr,
      facts.display_target != 0U || facts.outgoing_target != 0U,
      facts.melee_ordered,
      facts.in_melee_contact,
      frame.contact != nullptr &&
          (frame.contact->in_contact || !frame.contact->fronts.empty()),
      frame.reform != nullptr,
      frame.raft_rider != nullptr,
      frame.layout.all_slots.empty() ||
          frame.presentation.soldiers.size() != frame.layout.all_slots.size(),
      frame.world.has<Engine::Core::FormationHitPresentationComponent>(
          frame.entity.get_id())};
  auto const first = std::ranges::find(obstacles, true);
  return first == obstacles.end()
             ? std::nullopt
             : std::optional(static_cast<std::size_t>(first - obstacles.begin()));
}

auto resting_key(const EntityFrame& frame,
                 const Engine::Core::AttackComponent* attack,
                 std::uint64_t world_key) -> std::uint64_t {
  auto const id = frame.entity.get_id();
  auto const& layout = frame.layout;
  RestKey key;
  key.add(world_key);
  for (auto const& standing : frame.obstacles) {
    key.add(standing);
  }
  key.add(frame.among_others != nullptr ? frame.among_others->others_places : 0U);
  key.add(id);
  auto const& actor = *frame.actor;
  key.add(actor.position.x);
  key.add(actor.position.y);
  key.add(actor.position.z);
  key.add(actor.rotation.x);
  key.add(actor.rotation.y);
  key.add(actor.rotation.z);
  key.add(actor.scale.x);
  key.add(actor.scale.y);
  key.add(actor.scale.z);

  key.add(static_cast<std::uint64_t>(frame.unit.spawn_type));
  key.add(frame.unit.speed);
  key.add(frame.squad_speed);
  key.add((frame.mounted ? 1U : 0U) |
          (frame.passability == Pathfinding::Passability::Light ? 2U : 0U) |
          (frame.target_alive ? 4U : 0U) | (layout.world_anchored ? 8U : 0U));
  key.add(frame.combat_motion_time);
  if (frame.wall_walker != nullptr) {
    key.add(frame.wall_walker->elevation > 0.0F ? 1U : 0U);
    for (auto const& spot : frame.wall_walker->way.spots()) {
      key.add(spot.x);
      key.add(spot.y);
      key.add(spot.z);
    }
  }

  if (attack != nullptr) {
    key.add(1U + (static_cast<std::uint64_t>(attack->current_mode) << 8U) +
            (attack->can_melee ? 2U : 0U) + (attack->can_ranged ? 4U : 0U) +
            (attack->in_melee_lock ? 16U : 0U));
    key.add(attack->range);
    key.add(attack->melee_range);
  }
  if (auto const* builder =
          frame.world.try_get<Engine::Core::BuilderProductionComponent>(id)) {
    key.add(builder->in_progress && builder->at_construction_site ? 3U : 2U);
  }

  key.add(static_cast<std::uint64_t>(layout.total_count));
  key.add(static_cast<std::uint64_t>(layout.live_count));
  key.add(static_cast<std::uint64_t>(layout.rows));
  key.add(static_cast<std::uint64_t>(layout.cols));
  key.add(layout.spacing);
  key.add(layout.body_radius);
  key.add(std::uint64_t{layout.seed});
  for (auto const* rank :
       {&layout.all_slots, &layout.live_slots, &layout.occupied_slots}) {
    key.add(rank->size());
    for (auto const& slot : *rank) {
      key.add(slot);
    }
  }

  if (auto const* traversal = frame.traversal) {
    key.add(5U + (traversal->active ? 2U : 0U) + (traversal->about_faced ? 8U : 0U));
    key.add(traversal->slot_states.size());
    for (auto const& state : traversal->slot_states) {
      key.add((std::uint64_t{state.slot_index} << 32U) |
              (std::uint64_t{state.row} << 16U) | std::uint64_t{state.col});
      key.add(state.previous_local_x);
      key.add(state.previous_local_z);
      key.add(state.current_local_x);
      key.add(state.current_local_z);
      key.add(state.velocity_x);
      key.add(state.velocity_z);
      key.add(state.blocked ? 1U : 0U);
    }
  }
  return key.value();
}

struct PresentationHeader {
  std::uint32_t formation_seed{0};
  std::uint16_t rows{0};
  std::uint16_t cols{0};
  float spacing{0.0F};
  Engine::Core::EntityID target_id{0};
  bool target_alive{false};
  bool melee_ordered{false};
  bool allow_full_body_hit_reaction{false};
  float combat_motion_time{0.0F};
  float motion_root_x{0.0F};
  float motion_root_z{0.0F};
  float motion_root_yaw{0.0F};
  bool motion_root_valid{false};

  auto operator==(const PresentationHeader&) const -> bool = default;
};

auto header_of(const Engine::Core::FormationPresentationComponent& presentation)
    -> PresentationHeader {
  return {.formation_seed = presentation.formation_seed,
          .rows = presentation.rows,
          .cols = presentation.cols,
          .spacing = presentation.spacing,
          .target_id = presentation.target_id,
          .target_alive = presentation.target_alive,
          .melee_ordered = presentation.melee_ordered,
          .allow_full_body_hit_reaction = presentation.allow_full_body_hit_reaction,
          .combat_motion_time = presentation.combat_motion_time,
          .motion_root_x = presentation.motion_root_x,
          .motion_root_z = presentation.motion_root_z,
          .motion_root_yaw = presentation.motion_root_yaw,
          .motion_root_valid = presentation.motion_root_valid};
}

// The blow exchange that runs after publishing rewrites these two fields on
// every soldier, so a company only counts as at rest if they already hold the
// value the exchange leaves behind.
auto soldiers_hold_no_blows(
    const Engine::Core::FormationPresentationComponent& presentation) -> bool {
  return std::all_of(presentation.soldiers.begin(),
                     presentation.soldiers.end(),
                     [](const Soldier& soldier) {
                       return soldier.strike_phase == -1.0F &&
                              soldier.incoming_progress == -1.0F;
                     });
}

// SOI_VERIFY_FORMATION_REST=1 walks every company the rest key would have
// skipped and reports any whose soldiers or header moved after all.
auto verifying_rest() -> bool {
  static const bool verifying = [] {
    const char* value = std::getenv("SOI_VERIFY_FORMATION_REST");
    return value != nullptr && value[0] != '\0' && value[0] != '0';
  }();
  return verifying;
}

// Why a company was walked instead of rested, for the verification report.
enum class RestOutcome : std::uint8_t {
  Rested,
  Ineligible,
  FirstLook,
  InputsMoved,
  SoldiersMoved,
  HeaderMoved,
  BlowsHeld,
  Settled,
  Count,
};

struct RestTally {
  std::uint64_t published{0};
  std::uint64_t broken{0};
  std::array<std::uint64_t, static_cast<std::size_t>(RestOutcome::Count)> outcomes{};
  std::array<std::uint64_t, k_rest_obstacles> obstacles{};
};

void note_rest_verification(RestTally& tally,
                            const EntityFrame& frame,
                            RestOutcome outcome,
                            std::optional<std::size_t> obstacle,
                            bool broken) {
  ++tally.published;
  ++tally.outcomes[static_cast<std::size_t>(outcome)];
  if (obstacle.has_value()) {
    ++tally.obstacles[*obstacle];
  }
  if (broken) {
    ++tally.broken;
    if (tally.broken <= 40U) {
      std::fprintf(stderr,
                   "[formation-rest] entity %llu spawn %d moved while its rest key "
                   "held\n",
                   static_cast<unsigned long long>(frame.entity.get_id()),
                   static_cast<int>(frame.unit.spawn_type));
    }
  }
  if (tally.published % 200000U == 0U) {
    auto const count = [&tally](RestOutcome which) {
      return static_cast<unsigned long long>(
          tally.outcomes[static_cast<std::size_t>(which)]);
    };
    std::fprintf(stderr,
                 "[formation-rest] published=%llu rested=%llu broken=%llu "
                 "ineligible=%llu first_look=%llu inputs_moved=%llu "
                 "soldiers_moved=%llu header_moved=%llu blows_held=%llu "
                 "settled=%llu\n",
                 static_cast<unsigned long long>(tally.published),
                 count(RestOutcome::Rested),
                 static_cast<unsigned long long>(tally.broken),
                 count(RestOutcome::Ineligible),
                 count(RestOutcome::FirstLook),
                 count(RestOutcome::InputsMoved),
                 count(RestOutcome::SoldiersMoved),
                 count(RestOutcome::HeaderMoved),
                 count(RestOutcome::BlowsHeld),
                 count(RestOutcome::Settled));
    std::fprintf(stderr, "[formation-rest] obstacles:");
    for (std::uint64_t const obstacles : tally.obstacles) {
      std::fprintf(stderr, " %llu", static_cast<unsigned long long>(obstacles));
    }
    std::fprintf(stderr, "\n");
  }
}

void commit_presentation(const EntityFrame& frame, bool soldiers_changed) {
  auto& presentation = frame.presentation;
  auto const& layout = frame.layout;
  bool const changed =
      presentation.formation_seed != layout.seed || presentation.rows != layout.rows ||
      presentation.cols != layout.cols || presentation.spacing != layout.spacing ||
      presentation.target_id != frame.display_target ||
      presentation.target_alive != frame.target_alive ||
      presentation.melee_ordered != frame.melee_ordered ||
      presentation.allow_full_body_hit_reaction || soldiers_changed;
  presentation.formation_seed = layout.seed;
  presentation.rows = static_cast<std::uint16_t>(layout.rows);
  presentation.cols = static_cast<std::uint16_t>(layout.cols);
  presentation.spacing = layout.spacing;
  presentation.target_id = frame.display_target;
  presentation.target_alive = frame.target_alive;
  presentation.melee_ordered = frame.melee_ordered;
  presentation.allow_full_body_hit_reaction = layout.live_slots.size() == 1U;
  presentation.combat_motion_time = frame.combat_motion_time;
  if (frame.actor != nullptr) {
    presentation.motion_root_x = frame.actor->position.x;
    presentation.motion_root_z = frame.actor->position.z;
    presentation.motion_root_yaw = frame.actor->rotation.y;
    presentation.motion_root_valid = true;
  }
  if (changed) {
    ++presentation.revision;
  }
}

void publish_entity(Engine::Core::World& world,
                    Engine::Core::Entity& entity,
                    const Engine::Core::UnitComponent& unit,
                    const Tick& tick) {
  if (!FormationCombat::has_formation_slots(entity)) {
    return;
  }
  float const delta_time = tick.delta_time;
  tick_formation_hit(entity, delta_time);

  auto const& layout = tick.layouts.for_entity(entity);
  auto* presentation =
      Engine::Core::get_or_add_component<Engine::Core::FormationPresentationComponent>(
          &entity);
  if (presentation == nullptr) {
    return;
  }

  auto const id = entity.get_id();
  // Membership can change even when no soldier has moved. Publish it before
  // the rest shortcut so the renderer never needs the live formation registry.
  bool const in_formation =
      tick.formations != nullptr &&
      tick.formations->group_of(id) != Game::Formation::k_invalid_group;
  if (presentation->in_army_formation != in_formation) {
    presentation->in_army_formation = in_formation;
    ++presentation->revision;
  }
  auto const* attack = world.try_get<Engine::Core::AttackComponent>(id);
  auto const* target_ref = world.try_get<Engine::Core::AttackTargetComponent>(id);
  auto const* contact = world.try_get<Engine::Core::FormationContactComponent>(id);
  auto const* traversal =
      world.try_get<Engine::Core::UnitTraversalLayoutStateComponent>(id);
  auto const facts = read_front_facts(attack, target_ref, contact);

  EntityFrame frame{.world = world,
                    .entity = entity,
                    .unit = unit,
                    .layout = layout,
                    .layouts = tick.layouts,
                    .crowd = tick.crowd,
                    .presentation = *presentation};
  frame.contact = contact;
  frame.traversal = traversal;
  frame.delta_time = delta_time;
  frame.melee_ordered = facts.melee_ordered;
  frame.in_melee_contact = facts.in_melee_contact;
  frame.display_target = facts.display_target;
  frame.target_alive = opponent_alive(world, facts.display_target);
  frame.combat_motion_time = facts.melee_ordered ? presentation->combat_motion_time +
                                                       std::max(0.0F, delta_time)
                                                 : presentation->combat_motion_time;
  frame.actor = world.try_get<Engine::Core::TransformComponent>(id);
  frame.display_opponent = world.get_entity(facts.display_target);
  frame.reform = world.try_get<Engine::Core::SquadReformComponent>(id);
  frame.wall_walker = world.try_get<Engine::Core::WallWalkerComponent>(id);
  frame.raft_rider = world.try_get<Engine::Core::RaftRiderComponent>(id);
  frame.squad_speed = squad_speed_of(world, id);
  frame.among_others = tick.crowd.among_others(world, id);
  frame.passability = passability_of(world, id);
  frame.mounted = Game::Units::is_cavalry(unit.spawn_type);
  thread_local Surroundings around;
  auto const unrest = rest_obstacle(frame, facts);
  if (!unrest) {
    look_for_standing(frame, tick, around);
  }
  std::uint64_t const rest_key =
      unrest.has_value() ? 0U : resting_key(frame, attack, tick.rest_key);
  bool const would_rest = rest_key != 0U && presentation->rest_key == rest_key;
  if (would_rest && !verifying_rest()) {
    commit_presentation(frame, false);
    return;
  }
  PresentationHeader const header_before = header_of(*presentation);

  frame.structure = build_structure_facade(entity,
                                           layout,
                                           frame.actor,
                                           traversal,
                                           frame.display_opponent,
                                           facts.outgoing_melee);
  if (auto const* terrain = Game::Session::services_for(world).terrain;
      terrain != nullptr && frame.actor != nullptr && frame.wall_walker == nullptr &&
      frame.raft_rider == nullptr) {
    frame.footing =
        hill_footing_at(*terrain, frame.actor->position.x, frame.actor->position.z);
  }
  frame.damage_carriers = collect_damage_carriers(entity, contact);
  advance_squad_reform(frame.reform, frame.actor, delta_time);
  frame.frame_sign = FormationCombat::layout_frame_sign(
      layout, traversal != nullptr && traversal->about_faced);
  thread_local std::vector<SurroundSpot> surround_spots;
  if (auto const sector = tick.surrounds.sector_of(facts.display_target, id);
      sector.has_value() && frame.actor != nullptr &&
      frame.display_opponent != nullptr) {
    auto const& target = *world.try_get<Engine::Core::TransformComponent>(
        frame.display_opponent->get_id());
    auto const& opponent_layout = tick.layouts.for_entity(*frame.display_opponent);
    float const weapon_reach = attack != nullptr ? attack->melee_range : 1.5F;
    plan_surround(
        {.actor = *frame.actor,
         .layout = layout,
         .previous = presentation->soldiers,
         .sector = *sector,
         .target_x = target.position.x,
         .target_z = target.position.z,
         .first_ring_radius =
             layout.body_radius + opponent_layout.body_radius + weapon_reach * 0.35F,
         .frame_sign = frame.frame_sign},
        surround_spots);
    frame.surround = &surround_spots;
  }

  if (unrest) {
    look_for_standing(frame, tick, around);
  }
  look_round(frame, tick, around);
  bool const soldiers_changed = publish_soldiers(frame);
  finish_squad_reform(world, entity, frame.reform, layout);
  commit_presentation(frame, soldiers_changed);

  bool const header_held = header_of(*presentation) == header_before;
  bool const held = !soldiers_changed && header_held;
  bool const no_blows = soldiers_hold_no_blows(*presentation);
  std::uint64_t const stored_key = presentation->rest_key;
  presentation->rest_key = held && rest_key != 0U && no_blows ? rest_key : 0U;
  if (verifying_rest()) {
    thread_local RestTally tally;
    RestOutcome const outcome = would_rest               ? RestOutcome::Rested
                                : rest_key == 0U         ? RestOutcome::Ineligible
                                : soldiers_changed       ? RestOutcome::SoldiersMoved
                                : !header_held           ? RestOutcome::HeaderMoved
                                : !no_blows              ? RestOutcome::BlowsHeld
                                : stored_key == 0U       ? RestOutcome::FirstLook
                                : stored_key != rest_key ? RestOutcome::InputsMoved
                                                         : RestOutcome::Settled;
    note_rest_verification(tally, frame, outcome, unrest, would_rest && !held);
  }
}

} // namespace

void publish_formation_presentation(Engine::Core::World& world, float delta_time) {
  // About as far as one company looks for what stands round it.
  constexpr float k_standing_cell = 8.0F;
  thread_local LayoutCache layouts;
  thread_local CrowdBoard crowd;
  thread_local SurroundBoard surrounds;
  thread_local BoxField standing;
  layouts.begin_tick();
  crowd.survey(world);
  enlist_surrounders(world, layouts, surrounds);
  auto const props = Game::Map::shared_world_prop_clearance_index();
  // A convoy places its wagons directly, without issuing movement orders.
  // Compare before replacing the field, so no second copy of the boxes is needed.
  auto grounds = standing_grounds(world);
  thread_local std::vector<bool> moved;
  moved.resize(grounds.size());
  for (std::size_t i = 0; i < grounds.size(); ++i) {
    moved[i] = grounds.size() == standing.boxes().size() &&
               grounds[i] != standing.boxes()[i];
  }
  standing.build(std::move(grounds), k_standing_cell);
  auto const* services = Game::Session::services_for_or_null(world);
  Tick const tick{
      .layouts = layouts,
      .formations = services != nullptr ? services->army_formations : nullptr,
      .crowd = crowd,
      .surrounds = surrounds,
      .props = props->ground(),
      .walls = Pathfinding::building_collisions().solid_bodies(),
      .rails = bridge_rails(services != nullptr ? services->terrain : nullptr),
      .standing = standing,
      .moved = moved,
      .rest_key = still_world_key(world, props.get(), delta_time),
      .delta_time = delta_time};
  for (auto [entity_ref, entity_unit] :
       world.entity_view<Engine::Core::UnitComponent>()) {
    publish_entity(world, entity_ref, entity_unit, tick);
  }
  exchange_soldier_blows(world);
}

} // namespace Game::Systems::Combat
