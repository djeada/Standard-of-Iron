#include "army_formation_service.h"

#include <QCoreApplication>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>
#include <unordered_map>

#include "../core/component_core.h"
#include "../core/entity.h"
#include "../core/world.h"
#include "../game_config.h"
#include "army_formation_march.h"
#include "army_formation_registry.h"
#include "army_formation_tuning.h"
#include "formation_doctrine.h"
#include "formation_frame.h"

namespace Game::Formation {

namespace {

constexpr float k_rad_to_deg = 180.0F / std::numbers::pi_v<float>;

constexpr float k_same_spot_metres = 1.0F;
constexpr float k_shift_metres = 12.0F;
constexpr float k_far_metres = 40.0F;

auto army_of(const Engine::Core::World& world,
             const std::vector<EntityID>& members) -> const ArmyFormation* {
  const auto& registry = ArmyFormationRegistry::for_world(world);
  return members.empty() ? nullptr : registry.find(registry.group_of(members.front()));
}

auto way_from(const std::vector<ArmyFormationMember>& troops,
              const QVector3D& goal) -> float {
  QVector3D way;
  for (const auto& troop : troops) {
    way += goal - troop.current_position;
  }
  return std::hypot(way.x(), way.z()) /
         static_cast<float>(std::max<std::size_t>(1U, troops.size()));
}

} // namespace

auto ArmyFormationService::spread(int count,
                                  const QVector3D& centre,
                                  float spacing) -> std::vector<QVector3D> {
  auto const offsets = ArmyFormationPlanner::scatter_offsets(count, spacing);
  std::vector<QVector3D> out;
  out.reserve(offsets.size());
  for (const auto& offset : offsets) {
    out.emplace_back(centre.x() + offset.x(), centre.y(), centre.z() + offset.z());
  }
  return out;
}

auto ArmyFormationService::facing_from(const QVector3D& centroid,
                                       const QVector3D& anchor) -> float {
  QVector3D forward = anchor - centroid;
  forward.setY(0.0F);
  if (forward.lengthSquared() <= 1.0e-4F) {
    return 0.0F;
  }
  forward.normalize();
  return std::atan2(forward.x(), forward.z()) * k_rad_to_deg;
}

auto ArmyFormationService::auto_facing(Engine::Core::World& world,
                                       const std::vector<EntityID>& members,
                                       const QVector3D& anchor,
                                       bool after_current_march) -> float {
  QVector3D centre;
  QVector3D front;
  int count = 0;
  for (auto const id : members) {
    const auto* transform = world.try_get<Engine::Core::TransformComponent>(id);
    if (transform == nullptr) {
      continue;
    }
    centre += QVector3D(transform->position.x, 0.0F, transform->position.z);
    front +=
        planning::rotate_offset(QVector3D(0.0F, 0.0F, 1.0F), transform->rotation.y);
    ++count;
  }
  centre /= static_cast<float>(std::max(1, count));

  float keeps_front_within = k_same_spot_metres;
  float own_facing = facing_from(QVector3D(), front);
  if (const auto* army = army_of(world, members)) {
    keeps_front_within = std::clamp(
        std::max(army->frontage, army->depth) * 0.75F, k_shift_metres, k_far_metres);
    own_facing = army->goal_facing;
    centre = after_current_march ? army->goal() : centre;
  }
  QVector3D const way(anchor.x() - centre.x(), 0.0F, anchor.z() - centre.z());
  return way.length() < keeps_front_within ? own_facing : facing_from(centre, anchor);
}

auto ArmyFormationService::standing_order(Engine::Core::World& world,
                                          const std::vector<EntityID>& members,
                                          const QVector3D& anchor,
                                          bool after_current_march)
    -> ArmyFormationRequest {
  ArmyFormationRequest request;
  request.members = members;
  request.anchor = anchor;
  request.facing = auto_facing(world, members, anchor, after_current_march);
  request.spacing = Game::GameConfig::instance().gameplay().formation_spacing_default;
  const auto* army = army_of(world, members);
  if (army == nullptr) {
    return request;
  }
  request.options = army->options;
  request.spacing = army->requested_spacing;
  if (army->options.doctrine_locked) {
    request.doctrine = army->doctrine;
  }
  // A shape drawn for the whole army does not fit a part of it.
  if (army->members.size() == members.size()) {
    request.frontage = army->requested_frontage;
  }
  if (availability(world, members, army->intent, request.doctrine).empty()) {
    request.intent = army->intent;
  }
  return request;
}

auto ArmyFormationService::doctrine_for_selection(Engine::Core::World& world,
                                                  const std::vector<EntityID>& members,
                                                  MixedDoctrinePolicy policy)
    -> FormationDoctrineId {
  ArmyFormationRequest request;
  request.members = members;
  request.options.mixed_policy = policy;
  auto const collected = ArmyFormationPlanner::collect_members(world, members);
  return ArmyFormationPlanner::resolve_doctrine(collected, request);
}

auto ArmyFormationService::availability(Engine::Core::World& world,
                                        const std::vector<EntityID>& members,
                                        ArmyFormationIntent intent,
                                        const FormationDoctrineId& doctrine)
    -> std::string {
  auto const collected = ArmyFormationPlanner::collect_members(world, members);
  if (collected.empty()) {
    return QCoreApplication::translate("Formation", "No units selected.").toStdString();
  }
  ArmyFormationRequest request;
  request.members = members;
  request.doctrine = doctrine;
  auto const resolved = doctrine.empty()
                            ? ArmyFormationPlanner::resolve_doctrine(collected, request)
                            : doctrine;
  return DoctrineRegistry::instance().availability_reason(
      resolved,
      intent,
      ArmyFormationPlanner::combined_roles(collected),
      static_cast<int>(collected.size()));
}

auto ArmyFormationService::placements_for(
    const std::vector<ArmyFormationMember>& members,
    const ArmyFormationRequest& request) -> std::vector<PlacedSlot> {
  std::vector<PlacedSlot> placements;
  placements.assign(members.size(), PlacedSlot{request.anchor, SlotStatus::Blocked});
  if (members.empty()) {
    return placements;
  }

  auto plan = ArmyFormationPlanner::plan(members, request);
  if (!plan.valid && request.intent != ArmyFormationIntent::FactionDefault) {
    ArmyFormationRequest fallback = request;
    fallback.intent = ArmyFormationIntent::FactionDefault;
    plan = ArmyFormationPlanner::plan(members, fallback);
  }
  if (!plan.valid) {
    return placements;
  }

  std::unordered_map<EntityID, std::size_t> index_of;
  index_of.reserve(members.size());
  for (std::size_t i = 0; i < members.size(); ++i) {
    index_of.emplace(members[i].entity_id, i);
  }
  for (const auto& slot : plan.slot_list) {
    auto it = index_of.find(slot.occupant);
    if (it != index_of.end()) {
      placements[it->second] = {slot.world_position, slot.status};
    }
  }
  return placements;
}

auto ArmyFormationService::preview(Engine::Core::World& world,
                                   const ArmyFormationRequest& request)
    -> ArmyFormationResult {
  return build(world, request, false, false);
}

auto ArmyFormationService::commit(Engine::Core::World& world,
                                  const ArmyFormationRequest& request,
                                  bool after_current_march) -> ArmyFormationResult {
  return build(world, request, true, after_current_march);
}

auto ArmyFormationService::build(Engine::Core::World& world,
                                 const ArmyFormationRequest& request,
                                 bool commit_group,
                                 bool after_current_march) -> ArmyFormationResult {
  ArmyFormationResult result;
  auto const member_count = request.members.size();
  result.positions.assign(member_count, request.anchor);
  result.facing_angles.assign(member_count, 0.0F);
  result.stable_slot_ids.assign(member_count, k_invalid_slot);
  result.unit_files.assign(member_count, 0);
  result.slot_status.assign(member_count, SlotStatus::Blocked);

  if (member_count == 0) {
    result.rejection_reason =
        QCoreApplication::translate("Formation", "No units selected.").toStdString();
    return result;
  }

  const auto* existing = army_of(world, request.members);
  auto const facing_now =
      existing != nullptr ? std::optional<float>(existing->facing) : std::nullopt;

  auto const troops = ArmyFormationPlanner::collect_members(world, request.members);
  auto plan = ArmyFormationPlanner::plan(troops, request);
  result.doctrine = plan.doctrine;
  result.intent = plan.intent;
  result.formation_facing = plan.facing;
  result.frontage = plan.frontage;
  result.depth = plan.depth;
  result.blocked_count = plan.blocked_count;
  result.compressed = plan.narrowed;

  if (!plan.valid) {

    result.rejection_reason = plan.rejection_reason;
    return result;
  }

  std::unordered_map<EntityID, std::size_t> index_of;
  index_of.reserve(member_count);
  for (std::size_t i = 0; i < member_count; ++i) {
    index_of.emplace(request.members[i], i);
  }

  // From far away an army is sent to the spot itself. How its shape fits the ground
  // there it finds out on arrival.
  if (way_from(troops, request.anchor) <= Tuning::arrival_metres(member_count)) {
    plan.bend_to_ground();
  } else {
    plan.anchor = request.anchor;
  }
  auto const start =
      March::assemble(plan, troops, facing_now, request.options.preserve_member_order);

  for (const auto& slot : plan.slot_list) {
    auto it = index_of.find(slot.occupant);
    if (it == index_of.end()) {
      continue;
    }
    auto const target = it->second;
    result.positions[target] = slot.world_position;
    result.facing_angles[target] = slot.facing;
    result.stable_slot_ids[target] = slot.id;
    result.unit_files[target] = slot.files;
    result.slot_status[target] = slot.status;
  }

  result.valid = true;
  result.used_army_formation = true;

  if (!commit_group) {
    return result;
  }
  if (member_count < 2) {
    release(world, request.members);
    return result;
  }

  auto& registry = ArmyFormationRegistry::for_world(world);
  auto const present_route = existing != nullptr && after_current_march
                                 ? existing->route
                                 : std::vector<QVector3D>{};
  result.group_id =
      existing != nullptr
          ? existing->id
          : registry.create_group(plan.doctrine, plan.intent, request.members);
  registry.replace_members(result.group_id, request.members);
  auto& formation = *registry.find(result.group_id);
  formation.options = request.options;
  formation.requested_frontage = request.frontage;
  formation.requested_spacing = request.spacing;
  registry.apply_plan(result.group_id, plan);
  March::set_out(world, formation, start, present_route);
  return result;
}

void ArmyFormationService::release(Engine::Core::World& world,
                                   const std::vector<EntityID>& members) {
  auto& registry = ArmyFormationRegistry::for_world(world);
  for (auto const id : members) {
    registry.call_away(id);
  }
}

} // namespace Game::Formation
