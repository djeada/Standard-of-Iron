#pragma once

#include <QVector3D>

#include <string>
#include <vector>

#include "army_formation_planner.h"
#include "army_formation_types.h"

namespace Engine::Core {
class World;
} // namespace Engine::Core

namespace Game::Formation {

struct ArmyFormationResult {
  std::vector<QVector3D> positions;
  std::vector<float> facing_angles;
  std::vector<int> stable_slot_ids;

  std::vector<int> unit_files;
  std::vector<SlotStatus> slot_status;

  FormationGroupID group_id{k_invalid_group};
  FormationDoctrineId doctrine{k_neutral_doctrine};
  ArmyFormationIntent intent{ArmyFormationIntent::FactionDefault};

  float formation_facing{0.0F};
  float frontage{0.0F};
  float depth{0.0F};

  bool compressed{false};

  bool valid{false};
  bool used_army_formation{false};
  int blocked_count{0};
  std::string rejection_reason;
};

struct PlacedSlot {
  QVector3D position;
  SlotStatus status{SlotStatus::Blocked};
};

class ArmyFormationService {
public:
  [[nodiscard]] static auto spread(int count,
                                   const QVector3D& centre,
                                   float spacing = 1.0F) -> std::vector<QVector3D>;

  [[nodiscard]] static auto
  placements_for(const std::vector<ArmyFormationMember>& members,
                 const ArmyFormationRequest& request) -> std::vector<PlacedSlot>;

  [[nodiscard]] static auto
  preview(Engine::Core::World& world,
          const ArmyFormationRequest& request) -> ArmyFormationResult;

  // Forms the army up for the request. An army already marching can be told to
  // go there only after it has been where it is bound.
  [[nodiscard]] static auto
  commit(Engine::Core::World& world,
         const ArmyFormationRequest& request,
         bool after_current_march = false) -> ArmyFormationResult;

  // The order that sends these troops to `anchor` in the shape they already
  // keep, or in their nation's own if they keep none.
  [[nodiscard]] static auto
  standing_order(Engine::Core::World& world,
                 const std::vector<EntityID>& members,
                 const QVector3D& anchor,
                 bool after_current_march = false) -> ArmyFormationRequest;

  [[nodiscard]] static auto facing_from(const QVector3D& centroid,
                                        const QVector3D& anchor) -> float;

  // The way to face at `anchor` when nobody says: the way there, except that an
  // army shifting its ground a little keeps its front.
  [[nodiscard]] static auto auto_facing(Engine::Core::World& world,
                                        const std::vector<EntityID>& members,
                                        const QVector3D& anchor,
                                        bool after_current_march = false) -> float;

  [[nodiscard]] static auto
  availability(Engine::Core::World& world,
               const std::vector<EntityID>& members,
               ArmyFormationIntent intent,
               const FormationDoctrineId& doctrine = {}) -> std::string;

  [[nodiscard]] static auto
  doctrine_for_selection(Engine::Core::World& world,
                         const std::vector<EntityID>& members,
                         MixedDoctrinePolicy policy) -> FormationDoctrineId;

  static void release(Engine::Core::World& world, const std::vector<EntityID>& members);

private:
  [[nodiscard]] static auto build(Engine::Core::World& world,
                                  const ArmyFormationRequest& request,
                                  bool commit_group,
                                  bool after_current_march) -> ArmyFormationResult;
};

} // namespace Game::Formation
