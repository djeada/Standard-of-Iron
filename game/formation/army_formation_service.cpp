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
#include "../systems/navigation/nav_grid.h"
#include "../systems/navigation/pathfinding.h"
#include "army_formation_registry.h"
#include "formation_doctrine.h"

namespace Game::Formation {

namespace {

constexpr float k_rad_to_deg = 180.0F / std::numbers::pi_v<float>;

auto rank_and_file(const std::vector<FormationSlot>& slot_list,
                   float spacing) -> std::pair<std::vector<int>, std::vector<int>> {
  std::vector<int> ranks(slot_list.size(), 0);
  std::vector<int> files(slot_list.size(), 0);
  if (slot_list.empty()) {
    return {ranks, files};
  }

  std::vector<std::size_t> order(slot_list.size());
  for (std::size_t i = 0; i < order.size(); ++i) {
    order[i] = i;
  }
  std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
    if (slot_list[a].local_offset.z() != slot_list[b].local_offset.z()) {
      return slot_list[a].local_offset.z() > slot_list[b].local_offset.z();
    }
    return slot_list[a].local_offset.x() < slot_list[b].local_offset.x();
  });

  int rank = -1;
  float previous_depth = 0.0F;
  std::vector<std::vector<std::size_t>> rank_members;
  for (std::size_t position = 0; position < order.size(); ++position) {
    auto const index = order[position];
    float const depth = slot_list[index].local_offset.z();
    if (position == 0 || std::fabs(depth - previous_depth) > spacing * 0.35F) {
      ++rank;
      previous_depth = depth;
      rank_members.emplace_back();
    }
    ranks[index] = rank;
    rank_members.back().push_back(index);
  }

  for (auto& members : rank_members) {
    std::stable_sort(members.begin(), members.end(), [&](std::size_t a, std::size_t b) {
      return slot_list[a].local_offset.x() < slot_list[b].local_offset.x();
    });
    for (std::size_t file = 0; file < members.size(); ++file) {
      files[members[file]] = static_cast<int>(file);
    }
  }

  return {ranks, files};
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
                                       const QVector3D& anchor) -> float {
  QVector3D sum(0.0F, 0.0F, 0.0F);
  int count = 0;
  for (auto const id : members) {
    auto* entity = world.get_entity(id);
    if (entity == nullptr) {
      continue;
    }
    const auto* transform = entity->get_component<Engine::Core::TransformComponent>();
    if (transform == nullptr) {
      continue;
    }
    sum +=
        QVector3D(transform->position.x, transform->position.y, transform->position.z);
    ++count;
  }
  if (count == 0) {
    return 0.0F;
  }
  return facing_from(sum / static_cast<float>(count), anchor);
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
  return build(world, request, false);
}

auto ArmyFormationService::commit(Engine::Core::World& world,
                                  const ArmyFormationRequest& request)
    -> ArmyFormationResult {
  return build(world, request, true);
}

auto ArmyFormationService::build(Engine::Core::World& world,
                                 const ArmyFormationRequest& request,
                                 bool commit_group) -> ArmyFormationResult {
  ArmyFormationResult result;
  auto const member_count = request.members.size();
  result.positions.assign(member_count, request.anchor);
  result.facing_angles.assign(member_count, 0.0F);
  result.stable_slot_ids.assign(member_count, k_invalid_slot);
  result.stable_ranks.assign(member_count, -1);
  result.stable_files.assign(member_count, -1);
  result.unit_files.assign(member_count, 0);
  result.slot_status.assign(member_count, SlotStatus::Blocked);

  if (member_count == 0) {
    result.rejection_reason =
        QCoreApplication::translate("Formation", "No units selected.").toStdString();
    return result;
  }

  ArmyFormationRequest effective = request;
  effective.assign_nearest = true;
  if (effective.group_id == k_invalid_group) {
    effective.group_id =
        ArmyFormationRegistry::for_world(world).group_of(request.members.front());
  }

  auto const plan = ArmyFormationPlanner::plan(world, effective);
  result.doctrine = plan.doctrine;
  result.intent = plan.intent;
  result.formation_facing = plan.facing;
  result.frontage = plan.frontage;
  result.depth = plan.depth;
  result.blocked_count = plan.blocked_count;
  result.movement_policy = plan.movement_policy;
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

  auto const [ranks, files] = rank_and_file(plan.slot_list, plan.slot_spacing);

  for (std::size_t slot_index = 0; slot_index < plan.slot_list.size(); ++slot_index) {
    const auto& slot = plan.slot_list[slot_index];
    auto it = index_of.find(slot.occupant);
    if (it == index_of.end()) {
      continue;
    }
    auto const target = it->second;
    result.positions[target] = slot.world_position;
    result.facing_angles[target] = slot.facing;
    result.stable_slot_ids[target] = slot.id;
    result.stable_ranks[target] = ranks[slot_index];
    result.stable_files[target] = files[slot_index];
    if (slot_index < plan.slot_files.size()) {
      result.unit_files[target] = plan.slot_files[slot_index];
    }
    result.slot_status[target] = slot.status;
  }

  result.valid = true;
  result.used_army_formation = true;

  if (!commit_group || member_count < 2) {
    return result;
  }

  auto& registry = ArmyFormationRegistry::for_world(world);
  FormationGroupID group_id = effective.group_id;
  auto* existing = registry.find(group_id);
  std::optional<float> marching_facing;
  if (existing != nullptr && existing->has_member(request.members.front())) {
    marching_facing = existing->facing;
  }
  std::vector<Engine::Core::EntityID> dropped;
  if (existing == nullptr) {
    group_id = registry.create_group(plan.doctrine, plan.intent, request.members);
  } else {

    // apply_plan takes the new doctrine and intent, and only it can tell the
    // intent changed and drop the old shape's manoeuvre (a crescent's wheel
    // or a yielding centre) instead of carrying it into the new one.
    dropped = registry.replace_members(group_id, request.members);
  }

  auto* formation = registry.find(group_id);
  if (formation != nullptr) {
    formation->options = request.options;
    formation->options.movement_policy = plan.movement_policy;
    formation->requested_frontage = request.frontage;
    formation->reference_slots.clear();
  }
  registry.apply_plan(group_id, plan);

  for (const auto member : dropped) {
    ArmyFormationRuntime::clear_membership_component(world, member);
  }

  const auto* committed = registry.find(group_id);
  if (committed != nullptr) {
    ArmyFormationRuntime::sync_membership_components(world, *committed);
  }
  ArmyFormationRuntime::begin_move(
      world, group_id, plan.anchor, plan.facing, marching_facing, true);
  result.group_id = group_id;
  return result;
}

void ArmyFormationService::release(Engine::Core::World& world,
                                   const std::vector<EntityID>& members) {
  for (auto const id : members) {
    ArmyFormationRuntime::detach(world, id);
  }
}

} // namespace Game::Formation
