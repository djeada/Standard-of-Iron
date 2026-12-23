#pragma once

#include <QJsonObject>

#include <unordered_map>
#include <vector>

#include "../core/system.h"
#include "army_formation_types.h"

namespace Engine::Core {
class Entity;
class World;
} // namespace Engine::Core

namespace Game::Formation {

struct ArmyFormationPlan;

class ArmyFormationRegistry {
public:
  static auto instance() -> ArmyFormationRegistry&;

  [[nodiscard]] static auto
  for_world(const Engine::Core::World& world) -> ArmyFormationRegistry&;

  auto create_group(FormationDoctrineId doctrine,
                    ArmyFormationIntent intent,
                    std::vector<EntityID> members) -> FormationGroupID;

  [[nodiscard]] auto find(FormationGroupID id) -> ArmyFormation*;
  [[nodiscard]] auto find(FormationGroupID id) const -> const ArmyFormation*;

  void remove_group(FormationGroupID id);

  void replace_members(FormationGroupID id, std::vector<EntityID> members);

  [[nodiscard]] auto members_of(FormationGroupID id) const -> std::vector<EntityID>;

  // A troop that falls leaves its place empty, and the others close up over it.
  auto remove_member(EntityID entity) -> bool;

  // One that is called away takes its place along. Nobody gave the others an
  // order, so they stay where they are.
  auto call_away(EntityID entity) -> bool;

  [[nodiscard]] auto group_of(EntityID entity) const -> FormationGroupID;

  void apply_plan(FormationGroupID id, const ArmyFormationPlan& plan);

  [[nodiscard]] auto group_ids() const -> std::vector<FormationGroupID>;
  [[nodiscard]] auto group_count() const -> std::size_t { return m_groups.size(); }

  void clear();

  [[nodiscard]] auto to_json() const -> QJsonObject;
  void from_json(const QJsonObject& root);

private:
  // Returns the group the troop was in, or none.
  auto take_out(EntityID member) -> ArmyFormation*;
  void remove_if_empty(const ArmyFormation& formation);
  void reindex_membership(const ArmyFormation& formation);
  void link_member(EntityID member, FormationGroupID group);
  void unlink_member(EntityID member, FormationGroupID group);

  std::unordered_map<FormationGroupID, ArmyFormation> m_groups;
  std::unordered_map<EntityID, FormationGroupID> m_membership;
  FormationGroupID m_next_id{1U};
};

class ArmyFormationRuntime : public Engine::Core::System {
public:
  void update(Engine::Core::World* world, float delta_time) override;

  [[nodiscard]] auto access() const -> Engine::Core::SystemAccess override;

  // Plans the shape anew for the troops that are left, at the place and facing
  // the formation is bound for, and lets them close the gaps on the way there.
  static auto reform(Engine::Core::World& world, FormationGroupID id) -> bool;

  [[nodiscard]] static auto
  give_ground_velocity(const Engine::Core::Entity& entity) -> QVector3D;

  [[nodiscard]] static auto
  holds_for_manoeuvre(const Engine::Core::Entity& entity) -> bool;

  [[nodiscard]] static auto
  damage_taken_multiplier(const Engine::Core::Entity& entity) -> float;
};

} // namespace Game::Formation
