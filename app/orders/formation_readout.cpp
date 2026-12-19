#include "app/orders/formation_readout.h"

#include <algorithm>
#include <string_view>

#include "game/core/component_core.h"
#include "game/core/component_gameplay.h"
#include "game/core/entity.h"
#include "game/core/world.h"
#include "game/formation/army_formation_registry.h"
#include "game/formation/formation_doctrine.h"
#include "game/formation/unit_layout.h"
#include "game/formation/unit_layout_state_system.h"
#include "game/systems/defensive_unit_layout_service.h"
#include "game/systems/troop_profile_service.h"
#include "game/units/spawn_type.h"
#include "game/util/asset_text.h"

namespace App::Controllers {

auto to_variant_map(const FormationOptionsReadout& readout) -> QVariantMap {
  QVariantMap map;
  map["intent"] = readout.intent;
  map["doctrine"] = readout.doctrine;
  map["doctrine_display_name"] = readout.doctrine_display_name;
  map["doctrine_locked"] = readout.doctrine_locked;
  map["frontage_scale"] = readout.frontage_scale;
  map["depth_scale"] = readout.depth_scale;
  map["spacing_scale"] = readout.spacing_scale;
  map["reserve_rows"] = readout.reserve_rows;
  map["preserve_member_order"] = readout.preserve_member_order;
  map["flank"] = readout.flank;
  map["ranged"] = readout.ranged;
  map["mixed"] = readout.mixed;
  map["frontage"] = readout.frontage;
  map["blocked_slots"] = readout.blocked_slots;
  map["adjusted_slots"] = readout.adjusted_slots;
  map["narrowed"] = readout.narrowed;
  map["shifted"] = readout.shifted;
  map["unavailable_reasons"] = readout.unavailable_reasons;
  map["warning"] = readout.warning;
  map["frontage_index"] = readout.frontage_index;
  map["depth_index"] = readout.depth_index;
  map["spacing_index"] = readout.spacing_index;
  map["flank_index"] = readout.flank_index;
  map["ranged_index"] = readout.ranged_index;
  map["reserve_index"] = readout.reserve_index;
  map["mixed_index"] = readout.mixed_index;
  map["preserve_index"] = readout.preserve_index;
  map["intent_display_name"] = readout.intent_display_name;
  map["unit_count"] = readout.unit_count;
  map["single_unit"] = readout.single_unit;
  map["unit_label"] = readout.unit_label;
  map["gesture"] = readout.gesture;
  map["facing_degrees"] = readout.facing_degrees;
  map["facing_explicit"] = readout.facing_explicit;
  map["aim_distance"] = readout.aim_distance;
  map["placed_count"] = readout.placed_count;
  map["slot_count"] = readout.slot_count;
  map["ranks"] = readout.ranks;
  map["files"] = readout.files;
  map["plan_frontage"] = readout.plan_frontage;
  map["plan_depth"] = readout.plan_depth;
  map["plan_valid"] = readout.plan_valid;
  return map;
}

auto to_variant_map(const SelectedFormationStatus& status) -> QVariantMap {
  QVariantMap map;
  map["active"] = status.active;
  if (!status.unit_layout.isEmpty()) {
    map["unit_layout"] = status.unit_layout;
    map["guard_layout"] = status.guard_layout;
    map["stance"] = status.stance;
    map["layout_phase"] = status.layout_phase;
    map["layout_progress"] = status.layout_progress;
    map["guarded_march"] = status.guarded_march;
    map["in_passage"] = status.in_passage;
  }
  if (!status.active) {
    return map;
  }
  map["intent"] = status.intent;
  map["intent_display_name"] = status.intent_display_name;
  map["doctrine_display_name"] = status.doctrine_display_name;
  map["cohesion"] = status.cohesion;
  map["phase"] = status.phase;
  map["member_count"] = status.member_count;
  map["selected_in_group"] = status.selected_in_group;
  map["mixed_groups"] = status.mixed_groups;
  map["blocked_slots"] = status.blocked_slots;
  map["compressed"] = status.compressed;
  return map;
}

namespace {

auto phase_name(const Engine::Core::UnitLayoutStateComponent& layout)
    -> std::string_view {
  using Game::Formation::LayoutPhase;
  switch (static_cast<LayoutPhase>(layout.phase)) {
  case LayoutPhase::Forming:
    return "forming";
  case LayoutPhase::Breaking:
    return "breaking";
  case LayoutPhase::Disrupted:
    return "disrupted";
  case LayoutPhase::Formed:
    return "formed";
  }
  return {};
}

// Fold the live selection in the membership pass. Keep IDs as views until
// publication, so large selections don't allocate a string per company.
struct TroopReadout {
  bool first = true;
  std::string_view shape;
  std::string_view defence;
  std::string_view stance;
  std::string_view phase;

  void include(const Engine::Core::World& world,
               const Engine::Core::Entity& entity,
               SelectedFormationStatus& status) {
    const auto* layout =
        world.try_get<Engine::Core::UnitLayoutStateComponent>(entity.get_id());
    const auto& library = Game::Formation::UnitLayoutLibrary::instance();
    if (layout == nullptr || layout->layout_id >= library.size()) {
      return;
    }
    const auto* guard =
        world.try_get<Engine::Core::GuardModeComponent>(entity.get_id());
    const auto* hold = world.try_get<Engine::Core::HoldModeComponent>(entity.get_id());
    const auto* profile =
        Game::Systems::DefensiveUnitLayoutService::profile_for(entity);
    const auto* passage =
        world.try_get<Engine::Core::UnitTraversalLayoutStateComponent>(entity.get_id());
    const bool guarding = guard != nullptr && guard->active;
    const bool defensive =
        layout->state ==
        static_cast<std::uint8_t>(Game::Formation::UnitLayoutState::Defensive);
    const std::string_view guard_id =
        profile ? std::string_view(profile->id) : std::string_view{};
    const std::string_view layout_id =
        Game::Formation::layout_shape_to_string(library.style(layout->layout_id).shape);
    const auto current_phase = phase_name(*layout);
    auto merge = [this](std::string_view& field, std::string_view value) {
      if (first) {
        field = value;
      } else if (field != value) {
        field = "mixed";
      }
    };
    merge(shape,
          profile && (defensive || current_phase == "breaking") ? guard_id : layout_id);
    merge(defence, guard_id);
    merge(stance, guarding ? "guard" : hold && hold->active ? "hold" : "free");
    merge(phase, current_phase);
    first = false;
    status.in_passage |= passage != nullptr && passage->active;
    if (guarding) {
      const auto* movement =
          world.try_get<Engine::Core::MovementComponent>(entity.get_id());
      status.guarded_march |= movement && movement->get_has_target();
    }
    if (!layout->is_formed()) {
      // Only a completed transition may claim 100%, even on a reversal.
      status.layout_progress = std::min(
          status.layout_progress,
          std::clamp(static_cast<int>(layout->transition_progress * 100.0F), 0, 99));
    }
  }

  void publish(SelectedFormationStatus& status) const {
    status.unit_layout = QString::fromLatin1(shape);
    status.guard_layout = QString::fromLatin1(defence);
    status.stance = QString::fromLatin1(stance);
    status.layout_phase = QString::fromLatin1(phase);
  }
};

} // namespace

auto read_selected_formation(Engine::Core::World& world,
                             const std::vector<std::uint64_t>& selected)
    -> SelectedFormationStatus {
  auto& registry = Game::Formation::ArmyFormationRegistry::for_world(world);

  Game::Formation::FormationGroupID group = Game::Formation::k_invalid_group;
  int in_group = 0;
  SelectedFormationStatus status;
  TroopReadout troops;
  for (auto const id : selected) {
    if (const auto* entity = world.get_entity(id)) {
      troops.include(world, *entity, status);
    }
    auto const owner = registry.group_of(id);
    if (owner == Game::Formation::k_invalid_group) {
      continue;
    }
    if (group == Game::Formation::k_invalid_group) {
      group = owner;
    }
    if (owner == group) {
      ++in_group;
    }
  }
  troops.publish(status);
  const auto* formation = registry.find(group);
  if (formation == nullptr) {
    return status;
  }

  status.active = true;
  status.intent =
      QString::fromLatin1(Game::Formation::intent_to_string(formation->intent));
  status.intent_display_name = Game::Formation::intent_display_name(formation->intent);
  status.doctrine_display_name =
      QString::fromStdString(Game::Formation::DoctrineRegistry::instance()
                                 .get_or_neutral(formation->doctrine)
                                 .display_name);
  status.cohesion = formation->cohesion;
  status.phase = QString::fromLatin1(phase_to_string(formation->phase));
  status.member_count = static_cast<int>(formation->members.size());
  status.selected_in_group = in_group;
  status.mixed_groups = in_group < static_cast<int>(selected.size());
  status.blocked_slots = formation->blocked_slot_count();
  status.compressed = formation->compressed;
  return status;
}

auto single_unit_label(Engine::Core::World* world,
                       const std::vector<std::uint64_t>& units) -> QString {
  if (world == nullptr || units.size() != 1) {
    return {};
  }
  const auto* unit = world->try_get<Engine::Core::UnitComponent>(units.front());
  if (unit == nullptr) {
    return {};
  }
  const auto troop_type = Game::Units::spawn_typeToTroopType(unit->spawn_type);
  if (!troop_type.has_value()) {
    return QString::fromStdString(Game::Units::spawn_typeToString(unit->spawn_type));
  }
  const auto profile = Game::Systems::TroopProfileService::instance().get_profile(
      unit->nation_id, *troop_type);
  return Game::Util::tr_asset(Game::Util::k_units_context, profile.display_name);
}

} // namespace App::Controllers
