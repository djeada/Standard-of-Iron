#include "mission_victory_rules.h"

#include <QDebug>
#include <QStringList>

#include <algorithm>

namespace Game::Mission {

namespace {

auto normalize_structure_types(const Condition& condition,
                               std::vector<QString> fallback = {
                                   "barracks"}) -> std::vector<QString> {
  std::vector<QString> structure_types;
  if (!condition.structure_types.empty()) {
    structure_types = condition.structure_types;
  } else if (condition.structure_type.has_value()) {
    structure_types.push_back(*condition.structure_type);
  } else {
    structure_types = std::move(fallback);
  }

  std::vector<QString> normalized;
  for (auto& structure_type : structure_types) {
    QString normalized_type = structure_type.trimmed().toLower();
    if (normalized_type == "village") {
      normalized_type = "barracks";
    }
    if (normalized_type.isEmpty()) {
      continue;
    }
    if (std::find(normalized.begin(), normalized.end(), normalized_type) ==
        normalized.end()) {
      normalized.push_back(std::move(normalized_type));
    }
  }

  if (normalized.empty()) {
    normalized.push_back(QStringLiteral("barracks"));
  }

  return normalized;
}

auto is_trackable_objective_type(const QString& type) -> bool {
  static const QStringList k_types{QStringLiteral("destroy_all_enemies"),
                                   QStringLiteral("survive_duration"),
                                   QStringLiteral("control_structures"),
                                   QStringLiteral("capture_structures"),
                                   QStringLiteral("clear_undead_zone"),
                                   QStringLiteral("purify_shrine"),
                                   QStringLiteral("survive_undead_wave"),
                                   QStringLiteral("survive_waves"),
                                   QStringLiteral("escort_convoy"),
                                   QStringLiteral("accumulate_resources"),
                                   QStringLiteral("eliminate_commanders")};
  return k_types.contains(type);
}

void append_victory_condition(const Condition& condition,
                              Game::Systems::VictoryRuleSet& rules) {
  QString const type = condition.type.trimmed().toLower();
  if (type == "destroy_all_enemies") {
    rules.victory_rules.emplace_back(
        Game::Systems::EliminationVictoryRule{{QStringLiteral("barracks")}});
    return;
  }

  if (type == "survive_duration") {
    if (!condition.duration.has_value()) {
      qWarning() << "Mission victory condition survive_duration is missing duration";
      return;
    }
    rules.victory_rules.emplace_back(
        Game::Systems::SurviveTimeVictoryRule{std::max(0.0F, *condition.duration)});
    return;
  }

  if (type == "control_structures" || type == "capture_structures") {
    Game::Systems::StructureRequirement const target{
        normalize_structure_types(condition), condition.min_count.value_or(1)};
    if (type == "control_structures") {
      rules.victory_rules.emplace_back(
          Game::Systems::ControlStructuresVictoryRule{target});
    } else {
      rules.victory_rules.emplace_back(
          Game::Systems::CaptureStructuresVictoryRule{target});
    }
    return;
  }

  if (type == "clear_undead_zone" || type == "purify_shrine") {
    if (!condition.zone_id.has_value() || condition.zone_id->isEmpty()) {
      qWarning() << "Mission victory condition" << condition.type
                 << "is missing zone_id";
      return;
    }
    if (type == "clear_undead_zone") {
      rules.victory_rules.emplace_back(
          Game::Systems::ClearUndeadZoneVictoryRule{*condition.zone_id});
    } else {
      rules.victory_rules.emplace_back(
          Game::Systems::PurifyShrineVictoryRule{*condition.zone_id});
    }
    return;
  }

  if (type == "survive_undead_wave") {
    if (!condition.zone_id.has_value() || condition.zone_id->isEmpty()) {
      qWarning() << "Mission victory condition survive_undead_wave is missing zone_id";
      return;
    }
    rules.victory_rules.emplace_back(Game::Systems::SurviveUndeadWaveVictoryRule{
        *condition.zone_id, std::max(1, condition.wave_count.value_or(1))});
    return;
  }

  if (type == "survive_waves") {
    rules.victory_rules.emplace_back(Game::Systems::SurviveWavesVictoryRule{
        std::max(1, condition.wave_count.value_or(1))});
    return;
  }

  if (type == "escort_convoy") {
    rules.victory_rules.emplace_back(Game::Systems::EscortConvoyVictoryRule{
        std::max(1, condition.min_count.value_or(1))});
    return;
  }

  if (type == "accumulate_resources") {
    if (!condition.resources.has_value() || condition.resources->empty()) {
      qWarning() << "Mission victory condition accumulate_resources declares no "
                    "positive resource amounts";
      return;
    }
    rules.victory_rules.emplace_back(
        Game::Systems::AccumulateResourcesVictoryRule{*condition.resources});
    return;
  }

  if (type == "eliminate_commanders") {
    rules.victory_rules.emplace_back(Game::Systems::EliminateCommandersVictoryRule{});
    return;
  }

  qWarning() << "Unsupported mission victory condition type" << condition.type;
}

} // namespace

auto build_victory_rules(const MissionDefinition& mission)
    -> Game::Systems::VictoryRuleSet {
  Game::Systems::VictoryRuleSet rules;
  rules.include_ambient_undead = mission.include_ambient_undead;

  QString const victory_mode = mission.victory_mode.trimmed().toLower();
  if (victory_mode == "all") {
    rules.require_all_victory_rules = true;
  } else if (!victory_mode.isEmpty() && victory_mode != "any") {
    qWarning() << "Unsupported mission victory_mode" << mission.victory_mode
               << "- defaulting to any";
  }

  for (std::size_t source = 0; source < mission.victory_conditions.size(); ++source) {
    const auto& condition = mission.victory_conditions[source];
    const std::size_t before = rules.victory_rules.size();
    append_victory_condition(condition, rules);
    for (std::size_t index = before; index < rules.victory_rules.size(); ++index) {
      rules.victory_rules[index].id =
          condition.zone_id.value_or(condition.type.trimmed().toLower());
      rules.victory_rules[index].description = condition.description;
      rules.victory_rules[index].source_index = static_cast<int>(source);
    }
  }

  for (std::size_t source = 0; source < mission.optional_objectives.size(); ++source) {
    const auto& condition = mission.optional_objectives[source];
    const QString type = condition.type.trimmed().toLower();
    Game::Systems::VictoryRuleSet optional;
    // Both branches are strictly optional. Winning never requires a breach.
    if (mission.evacuation && type == "evacuate_civilians") {
      optional.victory_rules.emplace_back(
          Game::Systems::EvacuateCiviliansVictoryRule{});
    } else if (mission.evacuation && type == "control_structures" &&
               condition.protect_original &&
               normalize_structure_types(condition) ==
                   std::vector<QString>{QStringLiteral("wall_gate")}) {
      optional.victory_rules.emplace_back(Game::Systems::ProtectGateVictoryRule{});
    } else if (is_trackable_objective_type(type)) {
      append_victory_condition(condition, optional);
    }
    for (auto& objective : optional.victory_rules) {
      objective.id = condition.zone_id.value_or(condition.type.trimmed().toLower());
      objective.description = condition.description;
      objective.source_index = static_cast<int>(source);
      rules.optional_rules.push_back(std::move(objective));
    }
  }

  if (rules.victory_rules.empty()) {
    qWarning()
        << "Mission has no supported victory conditions - defaulting to elimination";
    rules.victory_rules.emplace_back(
        Game::Systems::EliminationVictoryRule{{QStringLiteral("barracks")}});
  }

  for (const auto& condition : mission.defeat_conditions) {
    QString const type = condition.type.trimmed().toLower();
    const auto add_defeat_rule = [&rules, &condition](Game::Systems::DefeatRule rule) {
      rules.defeat_rules.emplace_back(std::move(rule), condition.description);
    };

    if (type == "lose_all_units") {
      add_defeat_rule(Game::Systems::NoUnitsDefeatRule{});
      continue;
    }

    if (type == "lose_commander") {
      add_defeat_rule(Game::Systems::NoCommanderDefeatRule{});
      continue;
    }

    if (type == "lose_convoy") {
      add_defeat_rule(Game::Systems::LoseConvoyDefeatRule{
          std::max(1, condition.min_count.value_or(1))});
      continue;
    }

    if (type == "sepulcher_overrun") {
      add_defeat_rule(Game::Systems::SepulcherOverrunDefeatRule{
          std::max(1, condition.min_count.value_or(3))});
      continue;
    }

    if (type == "only_commander_remaining") {
      add_defeat_rule(Game::Systems::OnlyCommanderRemainingDefeatRule{
          normalize_structure_types(condition)});
      continue;
    }

    if (type == "time_limit") {
      if (!condition.duration.has_value()) {
        qWarning() << "Mission defeat condition time_limit is missing duration";
        continue;
      }
      add_defeat_rule(
          Game::Systems::TimeLimitDefeatRule{std::max(0.0F, *condition.duration)});
      continue;
    }

    if (type == "lose_structure") {
      add_defeat_rule(Game::Systems::NoKeyStructuresDefeatRule{
          normalize_structure_types(condition)});
      continue;
    }

    qWarning() << "Unsupported mission defeat condition type" << condition.type;
  }

  if (rules.defeat_rules.empty()) {
    rules.defeat_rules.emplace_back(Game::Systems::NoCommanderDefeatRule{});
    rules.defeat_rules.emplace_back(
        Game::Systems::OnlyCommanderRemainingDefeatRule{{QStringLiteral("barracks")}});
  }

  return rules;
}

} // namespace Game::Mission
