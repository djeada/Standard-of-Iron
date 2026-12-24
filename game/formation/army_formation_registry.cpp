#include "army_formation_registry.h"

#include <QJsonArray>

#include <algorithm>

#include "../core/ambient_session.h"
#include "army_formation_ambient.h"
#include "army_formation_codec.h"
#include "army_formation_planner.h"

namespace Game::Formation {

auto ambient_formation_registry() -> ArmyFormationRegistry& {
  return ArmyFormationRegistry::instance();
}

auto ArmyFormationRegistry::instance() -> ArmyFormationRegistry& {
  return *Game::Session::ambient_services().army_formations;
}

auto ArmyFormationRegistry::for_world(const Engine::Core::World& world)
    -> ArmyFormationRegistry& {
  return *Game::Session::services_for(world).army_formations;
}

void ArmyFormationRegistry::link_member(EntityID member, FormationGroupID group) {
  m_membership[member] = group;
}

void ArmyFormationRegistry::unlink_member(EntityID member, FormationGroupID group) {
  auto membership = m_membership.find(member);
  if (membership != m_membership.end() && membership->second == group) {
    m_membership.erase(membership);
  }
}

auto ArmyFormationRegistry::create_group(FormationDoctrineId doctrine,
                                         ArmyFormationIntent intent,
                                         std::vector<EntityID> members)
    -> FormationGroupID {
  ArmyFormation formation;
  formation.id = m_next_id++;
  formation.doctrine = std::move(doctrine);
  formation.intent = intent;
  formation.members = std::move(members);

  for (auto const member : formation.members) {
    call_away(member);
    link_member(member, formation.id);
  }

  auto const id = formation.id;
  m_groups.emplace(id, std::move(formation));
  return id;
}

auto ArmyFormationRegistry::find(FormationGroupID id) -> ArmyFormation* {
  auto it = m_groups.find(id);
  return it == m_groups.end() ? nullptr : &it->second;
}

auto ArmyFormationRegistry::find(FormationGroupID id) const -> const ArmyFormation* {
  auto it = m_groups.find(id);
  return it == m_groups.end() ? nullptr : &it->second;
}

void ArmyFormationRegistry::remove_group(FormationGroupID id) {
  auto it = m_groups.find(id);
  if (it == m_groups.end()) {
    return;
  }
  for (auto const member : it->second.members) {
    unlink_member(member, id);
  }
  m_groups.erase(it);
}

void ArmyFormationRegistry::replace_members(FormationGroupID id,
                                            std::vector<EntityID> members) {
  auto* formation = find(id);
  if (formation == nullptr) {
    return;
  }
  for (auto const previous : formation->members) {
    unlink_member(previous, id);
  }
  for (auto const member : members) {
    if (group_of(member) != id) {
      call_away(member);
    }
    link_member(member, id);
  }
  formation->members = std::move(members);
}

auto ArmyFormationRegistry::members_of(FormationGroupID id) const
    -> std::vector<EntityID> {
  const auto* formation = find(id);
  return formation == nullptr ? std::vector<EntityID>{} : formation->members;
}

auto ArmyFormationRegistry::take_out(EntityID member) -> ArmyFormation* {
  auto const membership = m_membership.find(member);
  if (membership == m_membership.end()) {
    return nullptr;
  }
  auto* formation = find(membership->second);
  m_membership.erase(membership);
  if (formation != nullptr) {
    std::erase(formation->members, member);
  }
  return formation;
}

void ArmyFormationRegistry::remove_if_empty(const ArmyFormation& formation) {
  if (formation.members.empty()) {
    auto const id = formation.id;
    m_groups.erase(id);
  }
}

auto ArmyFormationRegistry::remove_member(EntityID entity) -> bool {
  auto* formation = take_out(entity);
  if (formation == nullptr) {
    return false;
  }
  for (auto& slot : formation->slot_list) {
    if (slot.occupant == entity) {
      slot.occupant = 0U;
    }
  }
  remove_if_empty(*formation);
  return true;
}

auto ArmyFormationRegistry::call_away(EntityID entity) -> bool {
  auto* formation = take_out(entity);
  if (formation == nullptr) {
    return false;
  }
  std::erase_if(formation->slot_list, [entity](const FormationSlot& slot) {
    return slot.occupant == entity;
  });
  remove_if_empty(*formation);
  return true;
}

auto ArmyFormationRegistry::group_of(EntityID entity) const -> FormationGroupID {
  auto it = m_membership.find(entity);
  return it == m_membership.end() ? k_invalid_group : it->second;
}

void ArmyFormationRegistry::apply_plan(FormationGroupID id,
                                       const ArmyFormationPlan& plan) {
  auto* formation = find(id);
  if (formation == nullptr) {
    return;
  }
  if (formation->intent != plan.intent) {
    formation->manoeuvre = {};
  }
  formation->doctrine = plan.doctrine;
  formation->intent = plan.intent;
  formation->anchor = plan.anchor;
  formation->facing = plan.facing;
  formation->frontage = plan.frontage;
  formation->depth = plan.depth;
  formation->spacing = plan.spacing;
  formation->slot_list = plan.slot_list;
  formation->compressed = plan.narrowed;
  formation->route.clear();
  formation->goal_facing = plan.facing;
  formation->seat();
  reindex_membership(*formation);
}

void ArmyFormationRegistry::reindex_membership(const ArmyFormation& formation) {
  for (auto const member : formation.members) {
    link_member(member, formation.id);
  }
}

auto ArmyFormationRegistry::group_ids() const -> std::vector<FormationGroupID> {
  std::vector<FormationGroupID> ids;
  ids.reserve(m_groups.size());
  for (const auto& entry : m_groups) {
    ids.push_back(entry.first);
  }
  std::sort(ids.begin(), ids.end());
  return ids;
}

void ArmyFormationRegistry::clear() {
  m_groups.clear();
  m_membership.clear();
  m_next_id = 1U;
}

auto ArmyFormationRegistry::to_json() const -> QJsonObject {
  QJsonObject root;
  QJsonArray groups;
  for (auto const id : group_ids()) {
    const auto* formation = find(id);
    if (formation == nullptr) {
      continue;
    }
    groups.append(Codec::formation_to_json(*formation));
  }
  root["groups"] = groups;
  root["next_id"] = static_cast<qint64>(m_next_id);
  return root;
}

void ArmyFormationRegistry::from_json(const QJsonObject& root) {
  clear();
  for (const auto value : root["groups"].toArray()) {
    ArmyFormation formation = Codec::formation_from_json(value.toObject());
    if (formation.id == k_invalid_group) {
      continue;
    }
    auto const id = formation.id;
    m_groups.emplace(id, std::move(formation));
    reindex_membership(m_groups.at(id));
  }
  m_next_id = static_cast<FormationGroupID>(root["next_id"].toVariant().toULongLong());
  if (m_next_id == 0U) {
    m_next_id = 1U;
    for (const auto& entry : m_groups) {
      m_next_id = std::max(m_next_id, entry.first + 1U);
    }
  }
}

} // namespace Game::Formation
