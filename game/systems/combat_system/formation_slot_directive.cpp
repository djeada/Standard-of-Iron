#include "formation_slot_directive.h"

#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

#include "../../core/ambient_session.h"
#include "../../map/terrain_service.h"
#include "../../util/planar_math.h"
#include "../navigation/led_ground.h"
#include "../navigation/nav_grid.h"
#include "../navigation/navigation_service.h"
#include "../navigation/wall_walk_file.h"
#include "../owner_registry.h"
#include "combat_utils.h"
#include "formation_combat_roles.h"
#include "formation_local_frame.h"
#include "formation_reform_walk.h"
#include "formation_soldier_walk.h"
#include "raft_deck_fit.h"
#include "structure_combat.h"
#include "target_rules.h"

namespace Game::Systems::Combat {
namespace {

using Soldier = Engine::Core::FormationSoldierPresentation;

constexpr float k_engage_close_speed = 3.2F;
constexpr float k_contact_turn_degrees = 180.0F;
constexpr float k_contact_yaw_hold_seconds = 0.6F;
constexpr float k_disengage_turn_degrees = 120.0F;
constexpr float k_weapon_contact_distance = 0.72F;

constexpr float k_blocked_press_spacings = 0.20F;
constexpr float k_front_line_press_spacings = 1.0F;
constexpr float k_mutual_press_share = 0.5F;
constexpr float k_mutual_press_gap = 1.2F;
constexpr float k_facade_body_gap_fraction = 0.5F;
constexpr float k_contact_slot_range = 10.0F;

struct SlotContext {
  const FormationCombat::SoldierSlot& original;
  const FormationCombat::SoldierSlot* live{nullptr};
  const Soldier* previous{nullptr};
  const Engine::Core::UnitTraversalSlotState* traversal_slot{nullptr};
  const SurroundSpot* surround{nullptr};
  // What the way of his company over a wall makes of him.
  const WallWalk::FileMan* on_the_way{nullptr};
  SoldierAssignment assignment;
  float anchor_local_x{0.0F};
  float anchor_local_z{0.0F};
};

struct FacadeRank {
  StructureSurfaceContact surface{};
  bool ranked{false};
};

void keep_directive_off_facade(const EntityFrame& frame, Soldier& directive) {
  auto const& structure = frame.structure;
  if (!directive.alive || !structure.attacks_structure || frame.actor == nullptr ||
      structure.facade.outward_normal.lengthSquared() <= 0.000001F) {
    return;
  }
  auto const rendered =
      local_to_world(*frame.actor, directive.local_x, directive.local_z);
  float const facade_gap = QVector3D::dotProduct(rendered - structure.facade.point,
                                                 structure.facade.outward_normal);
  float const body_gap = structure_attack_profile(&frame.entity).contact_clearance *
                         k_facade_body_gap_fraction;
  if (facade_gap < body_gap) {
    QVector3D const correction =
        structure.facade.outward_normal * (body_gap - facade_gap);
    auto const [correction_x, correction_z] =
        world_vector_to_local(*frame.actor, correction.x(), correction.z());
    directive.local_x += correction_x;
    directive.local_z += correction_z;
  }
}

void keep_walk_off_facade(const EntityFrame& frame, Soldier& directive) {
  auto const& structure = frame.structure;
  if (!directive.alive || !directive.world_motion_valid ||
      !structure.attacks_structure || frame.actor == nullptr) {
    return;
  }
  QVector3D const position(
      directive.world_x, frame.actor->position.y, directive.world_z);
  auto const& normal = structure.facade.outward_normal;
  float const gap = QVector3D::dotProduct(position - structure.facade.point, normal);
  float const body_gap = structure_attack_profile(&frame.entity).contact_clearance *
                         k_facade_body_gap_fraction;
  if (gap >= body_gap) {
    return;
  }
  // This last adjustment is made after walking. Do not push an attacker
  // through an adjoining building just to make room at the attacked face.
  PlanarPoint const at{.x = directive.world_x, .z = directive.world_z};
  auto const push = PlanarPoint{.x = normal.x(), .z = normal.z()} * (body_gap - gap);
  float const radius = frame.layout.body_radius;
  auto const correction =
      push * std::min(first_blockage(frame.walls, at, at + push, radius).open,
                      first_blockage(frame.obstacles, at, at + push, radius).open);
  directive.world_x += correction.x;
  directive.world_z += correction.z;
  auto const [local_x, local_z] =
      world_vector_to_local(*frame.actor, correction.x, correction.z);
  directive.local_x += local_x;
  directive.local_z += local_z;
  float const inward =
      directive.world_velocity_x * normal.x() + directive.world_velocity_z * normal.z();
  if (inward < 0.0F) {
    directive.world_velocity_x -= normal.x() * inward;
    directive.world_velocity_z -= normal.z() * inward;
  }
}

auto seed_directive(const EntityFrame& frame, const SlotContext& slot) -> Soldier {
  auto const& original = slot.original;
  auto const* live = slot.live;
  auto const& layout = frame.layout;
  Soldier directive;
  directive.slot_index = original.index;
  directive.row = live != nullptr ? live->row : original.row;
  directive.col = live != nullptr ? live->col : original.col;
  directive.local_x =
      frame.frame_sign * (live != nullptr ? live->local_x : original.local_x);
  directive.local_z =
      frame.frame_sign * (live != nullptr ? live->local_z : original.local_z);
  if (live != nullptr && frame.traversal != nullptr && slot.traversal_slot != nullptr) {
    auto const* traversal_slot = slot.traversal_slot;
    directive.row = traversal_slot->row;
    directive.col = traversal_slot->col;
    directive.previous_local_x = traversal_slot->previous_local_x;
    directive.previous_local_z = traversal_slot->previous_local_z;
    directive.local_x = traversal_slot->current_local_x;
    directive.local_z = traversal_slot->current_local_z;
    directive.relocation_velocity_x = traversal_slot->velocity_x;
    directive.relocation_velocity_z = traversal_slot->velocity_z;
    directive.relocation_blocked = traversal_slot->blocked;
  }
  if (live != nullptr && frame.structure.render_shift > 0.0F) {
    directive.local_x += frame.structure.shift_local_x;
    directive.local_z += frame.structure.shift_local_z;
  }
  directive.local_yaw = live != nullptr ? live->local_yaw : original.local_yaw;
  directive.alive = live != nullptr;
  directive.combat_speed_scale =
      0.94F + hash_unit_float(layout.seed, original.index * 73U + 19U) * 0.12F;
  directive.combat_phase_bias =
      (hash_unit_float(layout.seed, original.index * 131U + 41U) - 0.5F) * 0.56F;
  return directive;
}

void assign_target(const EntityFrame& frame,
                   const SlotContext& slot,
                   const RetainedTarget& retained,
                   Soldier& directive) {
  auto const* previous = slot.previous;
  auto const& assignment = slot.assignment;
  directive.opponent_id = assignment.front->opponent_id;
  directive.target_slot = retained.slot;
  bool const same_target = previous != nullptr &&
                           previous->opponent_id == directive.opponent_id &&
                           previous->target_slot == directive.target_slot;
  directive.target_held_seconds =
      same_target
          ? std::min(previous->target_held_seconds + std::max(0.0F, frame.delta_time),
                     k_target_hold_seconds + 1.0F)
          : 0.0F;
  directive.engagement_surface_gap =
      assignment.pair->surface_gap +
      (retained.root_distance - assignment.pair->root_distance);
}

auto rank_against_structure(const EntityFrame& frame,
                            Engine::Core::Entity* opponent,
                            const Soldier& directive) -> FacadeRank {
  FacadeRank rank;
  bool const opponent_is_structure = opponent != nullptr && is_building(opponent);
  if (!opponent_is_structure || frame.actor == nullptr) {
    return rank;
  }
  rank.surface = closest_structure_surface(
      *opponent, local_to_world(*frame.actor, directive.local_x, directive.local_z));
  rank.ranked = opponent != frame.display_opponent ||
                !std::isfinite(frame.structure.nearest_anchor) ||
                rank.surface.distance <= frame.structure.nearest_anchor +
                                             frame.structure.render_shift +
                                             frame.layout.spacing * 0.55F;
  return rank;
}

auto front_line_is_clear(const FormationCombat::FormationLayout& layout,
                         std::uint16_t own_index,
                         float own_x,
                         float own_z,
                         const LocalContactVector& toward) -> bool {
  if (toward.distance <= 0.0001F) {
    return true;
  }
  float const dir_x = toward.x / toward.distance;
  float const dir_z = toward.z / toward.distance;
  float const shoulder = layout.spacing * 0.5F;
  for (auto const& comrade : layout.live_slots) {
    if (comrade.index == own_index) {
      continue;
    }
    float const rel_x = comrade.local_x - own_x;
    float const rel_z = comrade.local_z - own_z;
    float const along = rel_x * dir_x + rel_z * dir_z;
    if (along <= 0.15F || along >= toward.distance) {
      continue;
    }
    if (std::abs(rel_x * dir_z - rel_z * dir_x) < shoulder) {
      return false;
    }
  }
  return true;
}

auto press_stays_walkable(const EntityFrame& frame,
                          const Soldier& directive,
                          const LocalContactVector& toward,
                          float distance) -> bool {
  if (frame.actor == nullptr || toward.distance <= 0.0001F || distance <= 0.0F) {
    return true;
  }
  QVector3D const from =
      local_to_world(*frame.actor, directive.local_x, directive.local_z);
  QVector3D const to =
      local_to_world(*frame.actor,
                     directive.local_x + toward.x / toward.distance * distance,
                     directive.local_z + toward.z / toward.distance * distance);
  if (auto* pathfinder = NavGrid::get_pathfinder();
      pathfinder != nullptr &&
      !pathfinder->is_world_segment_walkable(from, to, frame.passability)) {
    return false;
  }
  auto const* terrain = Game::Session::services_for(frame.world).terrain;
  if (terrain == nullptr) {
    return true;
  }
  constexpr float k_probe_step = 0.5F;
  int const probes = std::max(1, static_cast<int>(std::ceil(distance / k_probe_step)));
  for (int i = 1; i <= probes; ++i) {
    QVector3D const at = from + (to - from) * (static_cast<float>(i) / probes);
    auto const cell = NavGrid::world_to_grid(at.x(), at.z());
    if (!terrain->is_walkable(cell.x, cell.y)) {
      return false;
    }
  }
  return true;
}

// The local bearing from where the soldier stands to the man he fights. His
// place in the ranks can lie on the other side of that man: a rider carries
// on through the enemy line and must then turn round to face him.
auto bearing_to_opponent_man(const EntityFrame& frame,
                             const SlotContext& slot,
                             const Engine::Core::Entity& opponent,
                             std::uint16_t man_slot) -> std::optional<float> {
  constexpr float k_too_close_to_tell = 0.25F;
  auto const* ranks = frame.world.try_get<Engine::Core::FormationPresentationComponent>(
      opponent.get_id());
  if (frame.actor == nullptr || ranks == nullptr || slot.previous == nullptr ||
      !slot.previous->world_motion_valid) {
    return std::nullopt;
  }
  auto const man = std::ranges::find_if(ranks->soldiers, [&](auto const& soldier) {
    return soldier.slot_index == man_slot && soldier.alive &&
           soldier.world_motion_valid;
  });
  if (man == ranks->soldiers.end()) {
    return std::nullopt;
  }
  float const dx = man->world_x - slot.previous->world_x;
  float const dz = man->world_z - slot.previous->world_z;
  if (Game::Systems::planar_length(dx, dz) < k_too_close_to_tell) {
    return slot.previous->local_yaw;
  }
  return Game::Systems::yaw_degrees_from_direction(dx, dz) - frame.actor->rotation.y;
}

auto press_toward_target(const EntityFrame& frame,
                         const SlotContext& slot,
                         Engine::Core::Entity* opponent,
                         const FormationCombat::FormationLayout& opponent_layout,
                         const RetainedTarget& retained,
                         const FacadeRank& rank,
                         Soldier& directive) -> float {
  auto const* target_slot = find_live_slot(opponent_layout, retained.slot);
  auto const* opponent_transform =
      opponent != nullptr
          ? frame.world.try_get<Engine::Core::TransformComponent>(opponent->get_id())
          : nullptr;
  if (frame.actor == nullptr || opponent_transform == nullptr) {
    return 0.0F;
  }
  auto const& layout = frame.layout;
  float const target_x = rank.ranked              ? rank.surface.point.x()
                         : target_slot != nullptr ? target_slot->world_x
                                                  : opponent_transform->position.x;
  float const target_z = rank.ranked              ? rank.surface.point.z()
                         : target_slot != nullptr ? target_slot->world_z
                                                  : opponent_transform->position.z;
  auto contact_vector = local_contact_vector(
      *frame.actor, directive.local_x, directive.local_z, target_x, target_z);
  bool const single_opponent = opponent != nullptr && !is_building(opponent) &&
                               !FormationCombat::has_formation_slots(*opponent);
  bool front_clear = rank.ranked || single_opponent ||
                     front_line_is_clear(frame.layout,
                                         slot.original.index,
                                         directive.local_x,
                                         directive.local_z,
                                         contact_vector);
  if (!front_clear) {

    float const reach_limit = frame.layout.spacing * k_front_line_press_spacings +
                              k_weapon_contact_distance + frame.layout.spacing;

    float const near_enough = contact_vector.distance + frame.layout.spacing * 0.5F;
    float best = std::numeric_limits<float>::max();
    for (auto const& foe : opponent_layout.live_slots) {
      auto const toward = local_contact_vector(
          *frame.actor, directive.local_x, directive.local_z, foe.world_x, foe.world_z);
      if (toward.distance >= best || toward.distance > reach_limit ||
          toward.distance > near_enough ||
          !front_line_is_clear(frame.layout,
                               slot.original.index,
                               directive.local_x,
                               directive.local_z,
                               toward)) {
        continue;
      }
      best = toward.distance;
      contact_vector = toward;
      directive.target_slot = foe.index;
      directive.engagement_surface_gap =
          toward.distance - (frame.layout.body_radius + opponent_layout.body_radius);
      front_clear = true;
    }
  }
  if (!front_clear && contact_vector.distance > 0.0001F) {
    // A man whose way to the enemy is filled by a comrade looks for the gap
    // beside him and steps through it, instead of standing in the second rank
    // while the front rank does all the fighting. Neighbours try opposite sides
    // first so they do not all squeeze into the same gap.
    float const across_x = contact_vector.z / contact_vector.distance;
    float const across_z = -contact_vector.x / contact_vector.distance;
    float const first_side = (slot.original.index % 2U) == 0U ? 1.0F : -1.0F;
    for (float const step : {0.5F, -0.5F, 1.0F, -1.0F}) {
      float const shift = step * first_side * frame.layout.spacing;
      float const gap_x = directive.local_x + across_x * shift;
      float const gap_z = directive.local_z + across_z * shift;
      auto const through =
          local_contact_vector(*frame.actor, gap_x, gap_z, target_x, target_z);
      if (front_line_is_clear(
              frame.layout, slot.original.index, gap_x, gap_z, through)) {
        directive.local_x = gap_x;
        directive.local_z = gap_z;
        contact_vector = through;
        directive.engagement_surface_gap =
            through.distance - (frame.layout.body_radius + opponent_layout.body_radius);
        front_clear = true;
        break;
      }
    }
  }
  float const desired_yaw = contact_vector.yaw();
  float const prior_yaw =
      slot.previous != nullptr ? slot.previous->local_yaw : directive.local_yaw;
  float const facing =
      rank.ranked
          ? desired_yaw
          : bearing_to_opponent_man(frame, slot, *opponent, directive.target_slot)
                .value_or(desired_yaw);
  directive.local_yaw = turn_yaw_toward(
      prior_yaw, facing, k_contact_turn_degrees * std::max(0.0F, frame.delta_time));

  auto const* attack =
      frame.world.try_get<Engine::Core::AttackComponent>(frame.entity.get_id());
  float const weapon_reach = attack != nullptr ? attack->melee_range : 1.5F;
  float const contact_distance =
      single_opponent
          ? layout.body_radius + opponent_layout.body_radius + weapon_reach * 0.35F
          : k_weapon_contact_distance;
  float const gap_to_close = std::max(0.0F, contact_vector.distance - contact_distance);
  float pull_distance = 0.0F;
  if (rank.ranked) {
    pull_distance =
        std::clamp(rank.surface.distance -
                       structure_attack_profile(&frame.entity).contact_clearance,
                   0.0F,
                   layout.spacing * 1.6F);
  } else if (single_opponent) {
    pull_distance = std::min(gap_to_close, layout.spacing * 1.6F);
  } else if (front_clear &&
             press_stays_walkable(
                 frame,
                 directive,
                 contact_vector,
                 std::min(gap_to_close,
                          layout.spacing * k_front_line_press_spacings))) {

    float const own_share = std::max(gap_to_close * k_mutual_press_share,
                                     gap_to_close - k_mutual_press_gap);
    pull_distance = std::min(own_share, layout.spacing * k_front_line_press_spacings);
  } else {
    pull_distance = std::min(gap_to_close, layout.spacing * k_blocked_press_spacings);
  }
  bool const waits_behind = slot.surround != nullptr && slot.surround->ring > 0U;
  if (contact_vector.distance > 0.0001F && !waits_behind) {
    directive.local_x += contact_vector.x / contact_vector.distance * pull_distance;
    directive.local_z += contact_vector.z / contact_vector.distance * pull_distance;
  } else {
    pull_distance = 0.0F;
  }

  float const yaw_rad = desired_yaw * std::numbers::pi_v<float> / 180.0F;
  float const forward_x = std::sin(yaw_rad);
  float const forward_z = std::cos(yaw_rad);
  float const right_x = std::cos(yaw_rad);
  float const right_z = -std::sin(yaw_rad);
  std::uint32_t const soldier_seed =
      layout.seed ^ (static_cast<std::uint32_t>(slot.original.index) * 0x9e3779b9U);

  float const lateral = (hash_unit_float(soldier_seed, 0x4f1bbcdcU) - 0.5F) *
                        std::min(0.08F, layout.spacing * 0.08F);
  float const depth = (hash_unit_float(soldier_seed, 0x94d049bbU) - 0.5F) *
                      std::min(0.06F, layout.spacing * 0.06F);
  directive.local_x += right_x * lateral + forward_x * depth;
  directive.local_z += right_z * lateral + forward_z * depth;
  return pull_distance;
}

void mark_damage_carrier(const EntityFrame& frame,
                         const SoldierAssignment& assignment,
                         Soldier& directive) {
  if (!assignment.front->outgoing) {
    return;
  }
  auto const carrier = std::find_if(frame.damage_carriers.begin(),
                                    frame.damage_carriers.end(),
                                    [&assignment](auto const& candidate) {
                                      return candidate.front == assignment.front;
                                    });
  directive.damage_carrier = carrier != frame.damage_carriers.end() &&
                             carrier->attacker_slot.has_value() &&
                             *carrier->attacker_slot == directive.slot_index;
}

void apply_assigned_engagement(const EntityFrame& frame,
                               const SlotContext& slot,
                               Soldier& directive) {
  auto const& assignment = slot.assignment;
  auto* opponent = frame.world.get_entity(assignment.front->opponent_id);
  static const FormationCombat::FormationLayout k_empty_layout;
  auto const& opponent_layout =
      opponent != nullptr ? frame.layouts.for_entity(*opponent) : k_empty_layout;
  auto retained = retained_target_slot(
      opponent_layout, slot.live, slot.previous, assignment, frame.layout.spacing);
  // A man keeps the opponent he has just squared up to. The pairing offers the
  // nearest enemy slot afresh every tick, and two that are equally near trade
  // places from one tick to the next: without a commitment the soldier lunged
  // at each in turn and shook on the spot.
  if (auto const* previous = slot.previous;
      previous != nullptr && opponent != nullptr &&
      previous->opponent_id == assignment.front->opponent_id &&
      previous->target_slot != retained.slot &&
      previous->target_held_seconds < k_target_commit_seconds) {
    auto const* ranks =
        frame.world.try_get<Engine::Core::FormationPresentationComponent>(
            opponent->get_id());
    if (ranks != nullptr && previous->target_slot < ranks->soldiers.size() &&
        ranks->soldiers[previous->target_slot].alive) {
      retained.slot = previous->target_slot;
    }
  }

  assign_target(frame, slot, retained, directive);
  FacadeRank const rank = rank_against_structure(frame, opponent, directive);
  bool const opponent_is_structure = opponent != nullptr && is_building(opponent);
  auto const* attack =
      frame.world.try_get<Engine::Core::AttackComponent>(frame.entity.get_id());
  float const weapon_reach =
      attack != nullptr ? attack->melee_range : frame.layout.spacing * 0.65F;

  float const stepped = press_toward_target(
      frame, slot, opponent, opponent_layout, retained, rank, directive);
  bool const opponent_within_reach =
      opponent_is_structure
          ? rank.ranked
          : directive.engagement_surface_gap - stepped <= weapon_reach;
  directive.combat_role =
      brawls_as_a_crowd(frame.world, frame.entity.get_id())
          ? crowd_brawl_role(slot.original.index)
      : opponent_within_reach
          ? combat_role_for(
                frame.layout.seed, slot.original.index, true, frame.combat_motion_time)
          : Engine::Core::FormationSoldierCombatRole::Ready;
  directive.action = action_for_role(directive.combat_role);
  mark_damage_carrier(frame, assignment, directive);
}

void face_crowd_opponent(const EntityFrame& frame, Soldier& directive) {
  bool const crowd = brawls_as_a_crowd(frame.world, frame.entity.get_id());
  bool const faces_an_animal = frame.display_opponent != nullptr &&
                               frame.world.has<Engine::Core::WildlifeComponent>(
                                   frame.display_opponent->get_id());
  if (!(crowd || faces_an_animal) || frame.structure.attacks_structure ||
      frame.actor == nullptr || frame.display_opponent == nullptr) {
    return;
  }
  if (auto const* opponent_transform =
          frame.world.try_get<Engine::Core::TransformComponent>(
              frame.display_opponent->get_id())) {
    auto const toward = local_contact_vector(*frame.actor,
                                             directive.local_x,
                                             directive.local_z,
                                             opponent_transform->position.x,
                                             opponent_transform->position.z);
    if (toward.distance > 0.0001F) {
      directive.local_yaw = toward.yaw();
    }
  }
}

void press_against_attacked_structure(const EntityFrame& frame,
                                      const SlotContext& slot,
                                      Soldier& directive) {
  auto const& structure = frame.structure;
  if (!structure.attacks_structure || frame.actor == nullptr) {
    return;
  }
  QVector3D const anchor_world =
      local_to_world(*frame.actor, directive.local_x, directive.local_z);
  auto const surface = closest_structure_surface(*frame.display_opponent, anchor_world);
  float const facade_gap = QVector3D::dotProduct(anchor_world - structure.facade.point,
                                                 structure.facade.outward_normal);
  bool const facade_rank = facade_gap <= structure.closest_gap +
                                             structure.render_shift +
                                             frame.layout.spacing * 0.55F;
  if (!facade_rank) {
    return;
  }
  auto const contact_vector = local_contact_vector(*frame.actor,
                                                   directive.local_x,
                                                   directive.local_z,
                                                   surface.point.x(),
                                                   surface.point.z());
  float const prior_yaw =
      slot.previous != nullptr ? slot.previous->local_yaw : directive.local_yaw;
  directive.local_yaw =
      turn_yaw_toward(prior_yaw,
                      contact_vector.yaw(),
                      k_contact_turn_degrees * std::max(0.0F, frame.delta_time));

  float const desired_gap = structure_attack_profile(&frame.entity).contact_clearance;
  float const pull_distance =
      std::clamp(surface.distance - desired_gap, 0.0F, frame.layout.spacing * 1.6F);
  if (contact_vector.distance > 0.0001F) {
    directive.local_x += contact_vector.x / contact_vector.distance * pull_distance;
    directive.local_z += contact_vector.z / contact_vector.distance * pull_distance;
  }
}

void continue_follow_through(const EntityFrame& frame,
                             const Soldier* previous,
                             Soldier& directive) {
  using Action = Engine::Core::FormationSoldierAction;
  if (previous != nullptr && frame.presentation.target_id == frame.display_target &&
      (previous->action == Action::MeleeEngaged ||
       previous->action == Action::MeleeFollowThrough)) {
    directive.action = Action::MeleeFollowThrough;
    directive.combat_role = previous->combat_role;
    directive.target_slot = previous->target_slot;
    directive.engagement_surface_gap = previous->engagement_surface_gap;
  }
}

void apply_unassigned_melee(const EntityFrame& frame,
                            const SlotContext& slot,
                            Soldier& directive) {
  directive.combat_role = brawls_as_a_crowd(frame.world, frame.entity.get_id())
                              ? crowd_brawl_role(slot.original.index)
                              : combat_role_for(frame.layout.seed,
                                                slot.original.index,
                                                false,
                                                frame.combat_motion_time);
  directive.action = action_for_role(directive.combat_role);
  face_crowd_opponent(frame, directive);
  press_against_attacked_structure(frame, slot, directive);
  continue_follow_through(frame, slot.previous, directive);
}

void apply_engagement(const EntityFrame& frame,
                      const SlotContext& slot,
                      Soldier& directive) {
  bool const assigned =
      slot.assignment.front != nullptr && slot.assignment.pair != nullptr;
  if (assigned) {
    apply_assigned_engagement(frame, slot, directive);
  } else if (directive.alive && frame.melee_ordered) {
    apply_unassigned_melee(frame, slot, directive);
  } else {
    directive.action = Engine::Core::FormationSoldierAction::FollowUnit;
  }
}

void hold_unassigned_yaw(const EntityFrame& frame,
                         const SlotContext& slot,
                         Soldier& directive) {
  bool const assigned =
      slot.assignment.front != nullptr && slot.assignment.pair != nullptr;
  auto const* previous = slot.previous;
  if (assigned || previous == nullptr || !directive.alive) {
    return;
  }
  directive.unassigned_seconds =
      std::min(previous->unassigned_seconds + std::max(0.0F, frame.delta_time),
               k_contact_yaw_hold_seconds + 1.0F);
  if (directive.unassigned_seconds < k_contact_yaw_hold_seconds) {
    directive.local_yaw = previous->local_yaw;
  } else {
    directive.local_yaw =
        turn_yaw_toward(previous->local_yaw,
                        directive.local_yaw,
                        k_disengage_turn_degrees * std::max(0.0F, frame.delta_time));
  }
}

void carry_fallen_soldier_offset(const EntityFrame& frame,
                                 const SlotContext& slot,
                                 Soldier& directive) {
  auto const* previous = slot.previous;
  if (directive.alive || previous == nullptr ||
      !(previous->alive || previous->contact_offset_x != 0.0F ||
        previous->contact_offset_z != 0.0F)) {
    return;
  }
  directive.contact_offset_x = previous->contact_offset_x;
  directive.contact_offset_z = previous->contact_offset_z;
  directive.local_yaw = previous->local_yaw;
  directive.crowd_offset_x = previous->crowd_offset_x;
  directive.crowd_offset_z = previous->crowd_offset_z;

  directive.local_x = previous->local_x;
  directive.local_z = previous->local_z;
}

void limit_contact_close_speed(const EntityFrame& frame,
                               const SlotContext& slot,
                               Soldier& directive) {
  if (!directive.alive) {
    return;
  }
  auto const* previous = slot.previous;
  float const desired_offset_x = directive.local_x - slot.anchor_local_x;
  float const desired_offset_z = directive.local_z - slot.anchor_local_z;
  bool const continues = previous != nullptr && previous->alive;
  float const prior_offset_x = continues ? previous->contact_offset_x : 0.0F;
  float const prior_offset_z = continues ? previous->contact_offset_z : 0.0F;
  float const step_x = desired_offset_x - prior_offset_x;
  float const step_z = desired_offset_z - prior_offset_z;
  float const step = Game::Systems::planar_length(step_x, step_z);
  float const allowed = k_engage_close_speed * std::max(0.0F, frame.delta_time);
  float offset_x = desired_offset_x;
  float offset_z = desired_offset_z;
  if (step > allowed && step > 0.0001F) {
    offset_x = prior_offset_x + step_x / step * allowed;
    offset_z = prior_offset_z + step_z / step * allowed;
  }
  directive.contact_offset_x = offset_x;
  directive.contact_offset_z = offset_z;
  directive.local_x = slot.anchor_local_x + offset_x;
  directive.local_z = slot.anchor_local_z + offset_z;
}

void track_relocation(const EntityFrame& frame,
                      const SlotContext& slot,
                      Soldier& directive) {
  if (slot.traversal_slot != nullptr) {
    return;
  }
  auto const* previous = slot.previous;
  if (previous != nullptr && directive.alive) {
    float const step_time = std::max(0.0F, frame.delta_time);
    directive.previous_local_x = previous->local_x;
    directive.previous_local_z = previous->local_z;
    directive.relocation_velocity_x =
        step_time > 0.0F ? (directive.local_x - directive.previous_local_x) / step_time
                         : 0.0F;
    directive.relocation_velocity_z =
        step_time > 0.0F ? (directive.local_z - directive.previous_local_z) / step_time
                         : 0.0F;
  } else {
    directive.previous_local_x = directive.local_x;
    directive.previous_local_z = directive.local_z;
  }
}

auto works_a_site(const EntityFrame& frame) -> bool {
  auto const* builder = frame.world.try_get<Engine::Core::BuilderProductionComponent>(
      frame.entity.get_id());
  return builder != nullptr && builder->in_progress && builder->at_construction_site;
}

auto closed_with_target(const EntityFrame& frame) -> bool {
  if (frame.in_melee_contact) {
    return true;
  }
  if (!frame.melee_ordered || frame.actor == nullptr ||
      frame.display_opponent == nullptr) {
    return false;
  }
  auto const* target = frame.world.try_get<Engine::Core::TransformComponent>(
      frame.display_opponent->get_id());
  return target != nullptr &&
         Game::Systems::planar_length(target->position.x - frame.actor->position.x,
                                      target->position.z - frame.actor->position.z) <=
             k_contact_slot_range;
}

// In a fight he minds everybody who stands too close now. On the march he looks ahead
// for friends, and an enemy is met, not dodged.
auto foresight_of(const EntityFrame& frame) -> float {
  return frame.in_melee_contact ? 0.0F : k_make_way_seconds;
}

void look_round(const EntityFrame& frame,
                const Soldier* previous,
                std::vector<Passerby>& others) {
  others.clear();
  if (frame.among_others == nullptr || previous == nullptr ||
      !previous->world_motion_valid) {
    return;
  }
  frame.crowd.look_ahead(*previous,
                         *frame.among_others,
                         {.room = soldier_room(frame.layout.spacing, frame.mounted),
                          .seconds = foresight_of(frame),
                          .enemies_too = frame.in_melee_contact},
                         others);
}

auto company_walk(const EntityFrame& frame,
                  std::vector<Passerby>& others,
                  std::vector<PlanarPoint>& reserved) -> std::optional<SlotWalk> {
  if (frame.actor == nullptr || frame.layout.all_slots.size() <= 1U) {
    return std::nullopt;
  }
  float open_terrain = 0.0F;
  if (auto* grid = NavGrid::get_pathfinder();
      grid != nullptr && !frame.footing.active() && grid->grid_cell_size() == 1.0F &&
      frame.layout.live_slots.size() >= 6U) {
    // All half-cell probes on the line to a slot inside the square are
    // inside it too. Leave room for rounding on the outermost boundary.
    constexpr int k_radius = 4;
    const auto center =
        grid->world_to_grid(frame.actor->position.x, frame.actor->position.z);
    if (grid->is_terrain_square_walkable(center, k_radius)) {
      open_terrain = static_cast<float>(k_radius) - 0.01F;
    }
  }
  return SlotWalk{.actor = *frame.actor,
                  .formation = frame.presentation,
                  .in_the_way = others,
                  .obstacles = frame.obstacles,
                  .moving_obstacles = frame.moving_obstacles,
                  .walls = frame.walls,
                  .foresight_seconds = foresight_of(frame),
                  .squad_speed = frame.squad_speed,
                  .march_speed = frame.unit.speed,
                  // Ranks closed up to fit a hilltop must not be pushed apart again.
                  .spacing = frame.footing.active() && frame.traversal != nullptr
                                 ? frame.layout.spacing * frame.traversal->lateral_scale
                                 : frame.layout.spacing,
                  .body_radius = frame.layout.body_radius,
                  .rows = frame.layout.rows,
                  .seed = frame.layout.seed,
                  .mounted = frame.mounted,
                  .engaged = frame.melee_ordered,
                  .closed_with_target = closed_with_target(frame),
                  .external_reform = frame.reform != nullptr,
                  .walking_to_work_posts = works_a_site(frame),
                  .worker = frame.unit.spawn_type == Game::Units::SpawnType::Builder,
                  .passability = frame.passability,
                  .footing = frame.footing,
                  .delta_time = frame.delta_time,
                  .reserved_places = &reserved,
                  .open_terrain_half_width = open_terrain};
}

auto joins_the_line(const SlotContext& slot) -> bool {
  return slot.on_the_way != nullptr &&
         slot.on_the_way->hold == WallWalk::Hold::Queueing;
}

void walk_slot(const EntityFrame& frame,
               const SlotContext& slot,
               std::optional<SlotWalk>& walk,
               std::vector<Passerby>& others,
               Soldier& directive) {
  if (!directive.alive || !walk) {
    return;
  }
  auto const* previous = slot.previous;
  if (!frame.melee_ordered) {
    directive.local_yaw =
        slot.live != nullptr ? slot.live->local_yaw : slot.original.local_yaw;
  }
  look_round(frame, previous, others);
  float const contact_step =
      previous != nullptr ? Game::Systems::planar_length(
                                directive.contact_offset_x - previous->contact_offset_x,
                                directive.contact_offset_z - previous->contact_offset_z)
                          : 0.0F;
  walk->crowd_step_budget =
      k_engage_close_speed * std::max(0.0F, frame.delta_time) - contact_step;
  walk->position_is_authored = slot.traversal_slot != nullptr && !frame.mounted &&
                               slot.surround == nullptr && slot.on_the_way == nullptr;
  walk->stair_foot.reset();
  if (joins_the_line(slot)) {
    auto const& foot = slot.on_the_way->feet;
    walk->stair_foot = PlanarPoint{.x = foot.x, .z = foot.z};
  }
  walk_formation_slot(*walk, previous, directive);
}

// The men of a company whose way goes over a wall, each at the index of his slot. None
// for a company that has all its men in ranks.
auto men_on_the_way(const EntityFrame& frame) -> std::vector<WallWalk::FileMan> {
  std::vector<WallWalk::FileMan> by_slot;
  auto const* walker = frame.wall_walker;
  if (walker == nullptr || walker->way.spots().empty() || frame.actor == nullptr) {
    return by_slot;
  }
  auto const& soldiers = frame.presentation.soldiers;
  std::vector<WallWalk::FileMan> men;
  men.reserve(frame.layout.live_slots.size());
  for (auto const& slot : frame.layout.live_slots) {
    if (slot.index < soldiers.size() && soldiers[slot.index].world_motion_valid) {
      men.push_back(WallWalk::file_man(soldiers[slot.index]));
      continue;
    }
    float const ground = LedGround::surface_height(slot.world_x, slot.world_z);
    men.push_back({.slot = slot.index,
                   .feet = {.x = slot.world_x, .y = ground, .z = slot.world_z},
                   .fresh = walker->elevation > 0.0F});
  }
  auto const& walks = Game::Session::services_for(frame.world).navigation->wall_walks();
  WallWalk::File file(walker->way, walks, std::move(men));
  file.advance(std::max(0.0F, frame.delta_time));
  by_slot.resize(frame.layout.all_slots.size());
  for (auto const& man : file.men()) {
    by_slot[man.slot] = man;
  }
  return by_slot;
}

// Puts a soldier down at a place in the world that his rank has no say in.
void put_at(const EntityFrame& frame,
            const Soldier* previous,
            PlanarPoint at,
            float yaw,
            Soldier& directive) {
  if (previous != nullptr && previous->world_motion_valid && frame.delta_time > 0.0F) {
    directive.world_velocity_x = (at.x - previous->world_x) / frame.delta_time;
    directive.world_velocity_z = (at.z - previous->world_z) / frame.delta_time;
  }
  directive.world_x = at.x;
  directive.world_z = at.z;
  directive.world_yaw = yaw;
  directive.world_motion_valid = true;
  auto const [local_x, local_z] = world_to_local(*frame.actor, at.x, at.z);
  directive.local_x = directive.previous_local_x = local_x;
  directive.local_z = directive.previous_local_z = local_z;
}

// The way over the wall says where he is: up on it, or standing before it until it is
// his turn. All others are in the ranks or in the line, and go there as they always do.
auto is_led(const SlotContext& slot) -> bool {
  return slot.on_the_way != nullptr &&
         (slot.on_the_way->hold == WallWalk::Hold::Led ||
          slot.on_the_way->hold == WallWalk::Hold::Waiting);
}

void go_as_led(const EntityFrame& frame, const SlotContext& slot, Soldier& directive) {
  auto const& man = *slot.on_the_way;
  auto const* previous = slot.previous;
  float yaw = man.yaw;
  if (previous != nullptr && directive.opponent_id != 0U && !man.climbs) {
    yaw = turn_yaw_toward(previous->world_yaw,
                          frame.actor->rotation.y + directive.local_yaw,
                          k_contact_turn_degrees * std::max(0.0F, frame.delta_time));
  }
  put_at(frame, previous, {.x = man.feet.x, .z = man.feet.z}, yaw, directive);
  directive.elevation = man.elevation;
  directive.climbing = man.climbs;
  if (previous != nullptr && !man.fresh && frame.delta_time > 0.0F) {
    directive.angular_speed =
        std::abs(signed_yaw_delta(previous->world_yaw, yaw)) / frame.delta_time;
  }
}

// What he stood on is gone from under him, and no way leads him.
auto is_falling(const EntityFrame& frame, const SlotContext& slot) -> bool {
  return frame.actor != nullptr && frame.raft_rider == nullptr && !is_led(slot) &&
         slot.previous != nullptr && slot.previous->world_motion_valid &&
         slot.previous->height_above_ground() > 0.0F;
}

void stand_on_floor(const EntityFrame& frame, Soldier& directive) {
  PlanarPoint const feet{directive.world_x, directive.world_z};
  if (frame.open_floor_half_width > 0.0F &&
      std::abs(feet.x - frame.actor->position.x) < frame.open_floor_half_width &&
      std::abs(feet.z - frame.actor->position.z) < frame.open_floor_half_width) {
    return;
  }
  float const reach = frame.visual_reach();
  auto const floor = LedGround::building_floor(feet.x, feet.z, reach);
  // Rails are part of the terrain, outside the building registry.
  directive.near_building =
      floor.near_building || deepest_overlap(frame.walls, feet, reach) > 0.0F;
  if (floor.elevation > 0.0F && directive.elevation <= floor.elevation) {
    directive.elevation = floor.elevation;
    directive.on_building_floor = true;
  }
}

void fall(const EntityFrame& frame, const Soldier& previous, Soldier& directive) {
  constexpr float k_metres_per_second = 8.0F;
  put_at(frame,
         &previous,
         {.x = previous.world_x, .z = previous.world_z},
         previous.world_yaw,
         directive);
  directive.elevation = std::max(
      0.0F,
      previous.elevation - (k_metres_per_second * std::max(0.0F, frame.delta_time)));
  stand_on_floor(frame, directive);
}

void pin_to_raft(const EntityFrame& frame,
                 const SlotContext& slot,
                 Soldier& directive) {
  auto const* rider = frame.raft_rider;

  if (rider == nullptr || frame.actor == nullptr || !directive.alive) {
    return;
  }
  auto const fit = Game::Systems::raft_deck_fit(frame.layout);
  QVector3D const deck = local_to_world(
      *frame.actor, fit.fit_x(slot.anchor_local_x), fit.fit_z(slot.anchor_local_z));
  put_at(frame,
         slot.previous,
         {.x = deck.x(), .z = deck.z()},
         frame.actor->rotation.y + directive.local_yaw,
         directive);
  directive.climbing = false;
  directive.carried = rider->afloat;
  auto const* terrain = Game::Session::services_for(frame.world).terrain;
  float const ground =
      terrain != nullptr
          ? terrain->resolve_surface_world_y(deck.x(), deck.z(), 0.0F, rider->deck_y)
          : rider->deck_y;
  directive.elevation = std::max(0.0F, rider->deck_y - ground);
}

void take_surround_spot(const SlotContext& slot, Soldier& directive) {
  if (slot.surround == nullptr || !directive.alive) {
    return;
  }
  directive.local_x = slot.surround->local_x;
  directive.local_z = slot.surround->local_z;
}

void wait_in_the_outer_rings(const EntityFrame& frame,
                             const SlotContext& slot,
                             Soldier& directive) {
  if (slot.surround == nullptr || !directive.alive || frame.actor == nullptr ||
      frame.display_opponent == nullptr) {
    return;
  }
  auto const* opponent_transform =
      frame.world.try_get<Engine::Core::TransformComponent>(
          frame.display_opponent->get_id());
  if (opponent_transform == nullptr) {
    return;
  }
  auto const toward = local_contact_vector(*frame.actor,
                                           directive.local_x,
                                           directive.local_z,
                                           opponent_transform->position.x,
                                           opponent_transform->position.z);
  float const prior_yaw =
      slot.previous != nullptr ? slot.previous->local_yaw : directive.local_yaw;
  if (toward.distance > 0.0001F) {
    directive.local_yaw =
        turn_yaw_toward(prior_yaw,
                        toward.yaw(),
                        k_contact_turn_degrees * std::max(0.0F, frame.delta_time));
  }
  if (slot.surround->ring == 0U ||
      brawls_as_a_crowd(frame.world, frame.entity.get_id())) {
    return;
  }
  directive.combat_role = Engine::Core::FormationSoldierCombatRole::Ready;
  directive.action = action_for_role(directive.combat_role);
}

auto build_slot_directive(const EntityFrame& frame,
                          SlotContext& slot,
                          std::optional<SlotWalk>& walk,
                          std::vector<Passerby>& others) -> Soldier {
  Soldier directive = seed_directive(frame, slot);
  take_surround_spot(slot, directive);
  slot.anchor_local_x = directive.local_x;
  slot.anchor_local_z = directive.local_z;
  slot.assignment =
      directive.alive
          ? assignment_for_slot(frame.contact, slot.previous, slot.original.index)
          : SoldierAssignment{};

  apply_engagement(frame, slot, directive);
  hold_unassigned_yaw(frame, slot, directive);
  wait_in_the_outer_rings(frame, slot, directive);
  carry_fallen_soldier_offset(frame, slot, directive);
  if (!directive.alive) {
    // He lies where he fell, on the walk too.
    directive.elevation = slot.previous != nullptr ? slot.previous->elevation : 0.0F;
  } else if (is_led(slot)) {
    go_as_led(frame, slot, directive);
    return directive;
  } else if (is_falling(frame, slot)) {
    fall(frame, *slot.previous, directive);
    return directive;
  }
  limit_contact_close_speed(frame, slot, directive);
  if (frame.reform != nullptr && directive.alive && frame.actor != nullptr) {
    directive.reforming = walk_to_new_slot(*frame.reform,
                                           *frame.actor,
                                           frame.squad_speed,
                                           frame.delta_time,
                                           slot.previous,
                                           directive);
  }
  track_relocation(frame, slot, directive);
  keep_directive_off_facade(frame, directive);
  walk_slot(frame, slot, walk, others, directive);
  keep_walk_off_facade(frame, directive);
  if (frame.raft_rider != nullptr) {
    pin_to_raft(frame, slot, directive);
  } else if (directive.alive && directive.world_motion_valid) {
    stand_on_floor(frame, directive);
  }
  return directive;
}

} // namespace

auto publish_soldiers(const EntityFrame& frame) -> bool {
  auto& previous_soldiers = frame.presentation.soldiers;
  auto const& layout = frame.layout;
  std::size_t const previous_directive_count = previous_soldiers.size();
  bool soldiers_changed = previous_directive_count != layout.all_slots.size();

  // Every slot reads the same pre-tick neighbors. Keep that buffer in place
  // until the last walk, then reuse the old allocation for the next company.
  thread_local std::vector<Soldier> next;
  thread_local std::vector<PlanarPoint> reserved;
  thread_local std::vector<Passerby> others;
  next.clear();
  next.reserve(layout.all_slots.size());
  reserved.clear();
  auto walk = company_walk(frame, others, reserved);
  auto const over_the_wall = men_on_the_way(frame);
  // The layout builder emits both lists in stable slot order, even when
  // casualties cause the surviving soldiers to close ranks.
  auto live = layout.live_slots.begin();
  for (auto const& original_slot : layout.all_slots) {
    bool const alive =
        live != layout.live_slots.end() && live->index == original_slot.index;
    SlotContext slot{
        .original = original_slot,
        .live = alive ? &*live++ : nullptr,
        .previous = original_slot.index < previous_directive_count
                        ? &previous_soldiers[original_slot.index]
                        : nullptr,
        .traversal_slot = frame.traversal != nullptr
                              ? frame.traversal->slot_for(original_slot.index)
                              : nullptr,
        .on_the_way = alive && !over_the_wall.empty()
                          ? &over_the_wall[original_slot.index]
                          : nullptr,
    };
    if (frame.surround != nullptr && original_slot.index < frame.surround->size() &&
        (*frame.surround)[original_slot.index].active) {
      slot.surround = &(*frame.surround)[original_slot.index];
    }
    Soldier const directive = build_slot_directive(frame, slot, walk, others);
    soldiers_changed =
        soldiers_changed || slot.previous == nullptr || *slot.previous != directive;
    next.push_back(directive);
  }
  if (soldiers_changed) {
    previous_soldiers.swap(next);
  }
  return soldiers_changed;
}

} // namespace Game::Systems::Combat
