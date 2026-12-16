#pragma once

#include <string>
#include <unordered_map>
#include <vector>

#include "army_formation_types.h"
#include "formation_roles.h"

namespace Game::Formation {

enum class LinePlacement : std::uint8_t {
  CentreBlock,
  SplitFlanks
};

// One line of a doctrine's array: which troops stand in it and the role they
// take there. Lines stand front to back in the order the doctrine lists them;
// the shape itself is the intent's, not the line's.
struct DoctrineLineRule {
  ArmyRole role{ArmyRole::Centre};
  RoleTagSet match_any{0U};
  RoleTagSet match_all{0U};
  RoleTagSet exclude{0U};

  // A centre block stands in ranks; split flanks ride out to either wing,
  // `right_side_weight` of them to the right.
  LinePlacement placement{LinePlacement::CentreBlock};
  float right_side_weight{0.5F};

  // How many abreast the line's ranks stand, which decides how many troops
  // make up the rear rank a doctrine holds back as its reserve.
  int max_per_row{6};
  int min_per_row{1};

  [[nodiscard]] auto matches(RoleTagSet troop_roles) const -> bool;
};

struct DoctrineIntentTemplate {
  ArmyFormationIntent intent{ArmyFormationIntent::FactionDefault};
  std::vector<DoctrineLineRule> lines;

  float frontage_scale{1.0F};
  float depth_scale{1.0F};
  float spacing_scale{1.0F};
  int reserve_rows{0};

  float unit_files_aspect{0.0F};

  float max_depth{0.0F};

  float max_frontage{0.0F};

  FlankPreference default_flank{FlankPreference::Balanced};
  RangedPlacement default_ranged{RangedPlacement::Rear};

  RoleTagSet required_roles{0U};
  std::string requirement_hint;
};

struct FormationDoctrine {
  FormationDoctrineId id{k_neutral_doctrine};
  std::string display_name{"Neutral"};
  ArmyFormationIntent default_intent{ArmyFormationIntent::Line};
  std::unordered_map<int, DoctrineIntentTemplate> intents;

  [[nodiscard]] auto
  find_template(ArmyFormationIntent intent) const -> const DoctrineIntentTemplate*;

  [[nodiscard]] auto
  resolve_template(ArmyFormationIntent intent) const -> const DoctrineIntentTemplate*;

  [[nodiscard]] auto supports(ArmyFormationIntent intent) const -> bool;
};

class DoctrineRegistry {
public:
  static auto instance() -> DoctrineRegistry&;

  void reset_to_defaults();
  void clear();

  void register_doctrine(FormationDoctrine doctrine);

  [[nodiscard]] auto
  find(const FormationDoctrineId& id) const -> const FormationDoctrine*;

  [[nodiscard]] auto
  get_or_neutral(const FormationDoctrineId& id) const -> const FormationDoctrine&;

  [[nodiscard]] auto ids() const -> std::vector<FormationDoctrineId>;

  [[nodiscard]] auto availability_reason(const FormationDoctrineId& doctrine,
                                         ArmyFormationIntent intent,
                                         RoleTagSet available_roles,
                                         int member_count) const -> std::string;

private:
  DoctrineRegistry();

  std::unordered_map<FormationDoctrineId, FormationDoctrine> m_doctrines;
  FormationDoctrine m_neutral;
};

[[nodiscard]] auto make_neutral_doctrine() -> FormationDoctrine;
[[nodiscard]] auto make_rome_doctrine() -> FormationDoctrine;
[[nodiscard]] auto make_carthage_doctrine() -> FormationDoctrine;
[[nodiscard]] auto make_iron_sepulcher_doctrine() -> FormationDoctrine;

} // namespace Game::Formation
