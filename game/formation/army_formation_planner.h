#pragma once

#include <QVector3D>

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "../units/troop_type.h"
#include "army_formation_types.h"
#include "formation_doctrine.h"

namespace Engine::Core {
class Entity;
class World;
} // namespace Engine::Core

namespace Game::Formation {

struct ArmyFormationMember {
  EntityID entity_id{0};
  Game::Units::TroopType troop_type{Game::Units::TroopType::Swordsman};
  RoleTagSet roles{0U};
  QVector3D current_position;
  float footprint{1.0F};

  float half_width{0.5F};
  float half_depth{0.5F};

  int individuals{1};
  int files{1};
  float soldier_file_step{1.0F};
  float soldier_rank_step{1.0F};
  float soldier_body_radius{0.5F};
  bool heavy{false};
  std::vector<std::pair<float, float>> extents_by_files;
  FormationDoctrineId doctrine;

  bool allied{false};
};

// Ground that is somebody else's.
struct HeldGround {
  QVector3D centre;
  float radius{0.5F};
};

struct ArmyFormationRequest {
  std::vector<EntityID> members;

  QVector3D anchor;
  float facing{0.0F};
  float frontage{0.0F};

  ArmyFormationIntent intent{ArmyFormationIntent::FactionDefault};
  FormationDoctrineId doctrine;
  ArmyFormationOptions options;

  float spacing{1.0F};
  bool resolve_terrain{true};
  std::vector<HeldGround> held_by_others;
};

struct ArmyFormationLayout {
  bool valid{false};
  std::string rejection_reason;

  FormationDoctrineId doctrine{k_neutral_doctrine};
  ArmyFormationIntent intent{ArmyFormationIntent::FactionDefault};

  float spacing{1.0F};
  float slot_spacing{1.0F};
  float frontage{0.0F};
  float depth{0.0F};
  float footprint_gap{0.0F};
  // Drawn with less of a front than asked for.
  bool narrowed{false};

  std::vector<FormationSlot> slot_list;

  std::uint64_t signature{0U};
};

// A layout stood on the ground at `anchor`, turned to `facing`.
struct ArmyFormationPlan : ArmyFormationLayout {
  QVector3D anchor;
  float facing{0.0F};

  int blocked_count{0};
  int adjusted_count{0};

  // Makes the steps aside that the ground asked for part of the shape.
  void bend_to_ground();

  [[nodiscard]] auto keeps_shape() const -> bool;
  [[nodiscard]] auto slot_for(EntityID entity) const -> const FormationSlot*;
  [[nodiscard]] auto placed_count() const -> int;
  [[nodiscard]] auto depth_bands() const -> std::vector<int>;
  [[nodiscard]] auto rank_count() const -> int;
  [[nodiscard]] auto file_count() const -> int;
};

// Ranks count from the front; troops standing about level with each other share one.
void number_ranks(std::vector<FormationSlot>& slot_list, float slot_spacing);

class ArmyFormationPlanner {
public:
  [[nodiscard]] static auto
  plan(Engine::Core::World& world,
       const ArmyFormationRequest& request) -> ArmyFormationPlan;

  [[nodiscard]] static auto
  plan(const std::vector<ArmyFormationMember>& members,
       const ArmyFormationRequest& request) -> ArmyFormationPlan;

  [[nodiscard]] static auto
  fit_to_ground(const ArmyFormationLayout& first_layout,
                const std::vector<ArmyFormationMember>& members,
                const ArmyFormationRequest& request) -> ArmyFormationPlan;

  // Troops of one kind can stand in for each other.
  [[nodiscard]] static auto kind_of(const ArmyFormationMember& member) -> std::uint64_t;

  [[nodiscard]] static auto
  footprints_overlap(const FormationSlot& a, const FormationSlot& b, float gap) -> bool;

  [[nodiscard]] static auto first_overlap(const std::vector<FormationSlot>& slot_list,
                                          float gap) -> std::pair<int, int>;

  [[nodiscard]] static auto
  build_layout(const std::vector<ArmyFormationMember>& members,
               const ArmyFormationRequest& request) -> ArmyFormationLayout;

  // Stands a layout on the ground. Whoever cannot stand where he is drawn gets the
  // nearest room there is. If that is not enough for all of them they stand closer,
  // before anybody stays outside.
  [[nodiscard]] static auto
  place(const ArmyFormationLayout& layout,
        const ArmyFormationRequest& request) -> ArmyFormationPlan;

  // Whether everybody can stand right where he is drawn.
  [[nodiscard]] static auto fits(const ArmyFormationLayout& layout,
                                 const ArmyFormationRequest& request) -> bool;

  [[nodiscard]] static auto scatter_offsets(int count,
                                            float spacing) -> std::vector<QVector3D>;

  // Close together in no particular order, everybody on as much ground as he takes.
  [[nodiscard]] static auto scatter_layout(
      const std::vector<ArmyFormationMember>& members) -> ArmyFormationLayout;

  // As they stand now, seen by somebody looking along `facing`.
  [[nodiscard]] static auto
  present_layout(const std::vector<ArmyFormationMember>& members,
                 float facing) -> ArmyFormationLayout;

  [[nodiscard]] static auto
  layout_signature(const std::vector<ArmyFormationMember>& members,
                   const ArmyFormationRequest& request) -> std::uint64_t;

  [[nodiscard]] static auto
  make_member(EntityID entity_id,
              Game::Units::TroopType troop_type,
              const QVector3D& position,
              const FormationDoctrineId& doctrine) -> ArmyFormationMember;

  [[nodiscard]] static auto collect_members(Engine::Core::World& world,
                                            const std::vector<EntityID>& entities)
      -> std::vector<ArmyFormationMember>;

  [[nodiscard]] static auto
  resolve_doctrine(const std::vector<ArmyFormationMember>& members,
                   const ArmyFormationRequest& request) -> FormationDoctrineId;

  [[nodiscard]] static auto
  combined_roles(const std::vector<ArmyFormationMember>& members) -> RoleTagSet;

  static void measure_footprint(const Engine::Core::Entity& entity,
                                float fallback_radius,
                                ArmyFormationMember& member);

  static void shape_member_for_intent(ArmyFormationMember& member, float aspect);
};

} // namespace Game::Formation
