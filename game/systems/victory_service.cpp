#include "victory_service.h"

#include <QCoreApplication>
#include <QDebug>
#include <QJsonArray>
#include <qglobal.h>

#include <algorithm>
#include <set>
#include <variant>

#include "core/event_manager.h"
#include "game/core/component_commander.h"
#include "game/core/ownership_constants.h"
#include "game/core/world.h"
#include "game/map/map_definition.h"
#include "game/systems/cursed_gold_vein_system.h"
#include "game/systems/economy/nation_economy_system.h"
#include "game/systems/global_stats_registry.h"
#include "game/systems/nation_registry.h"
#include "game/systems/owner_registry.h"
#include "game/systems/player_resource_registry.h"
#include "game/systems/undead_shrine.h"
#include "game/systems/victory_rule_builder.h"
#include "game/systems/victory_rule_traits.h"
#include "units/spawn_type.h"

namespace Game::Systems {

namespace {

constexpr float k_startup_delay_seconds = 0.35F;

constexpr float k_spectator_poll_seconds = 0.5F;

template <class... Ts>
struct Overloaded : Ts... {
  using Ts::operator()...;
};
template <class... Ts>
Overloaded(Ts...) -> Overloaded<Ts...>;

auto count_matching_structures(const QHash<QString, int>& structure_counts,
                               const std::vector<QString>& structure_types) -> int {
  int matching_count = 0;
  for (const auto& structure_type : structure_types) {
    matching_count += structure_counts.value(structure_type, 0);
  }
  return matching_count;
}

} // namespace

VictoryService::VictoryService(Services services)
    : m_unit_spawned_subscription(
          [this](const Engine::Core::UnitSpawnedEvent& e) { on_unit_spawned(e); })
    , m_unit_died_subscription(
          [this](const Engine::Core::UnitDiedEvent& e) { on_unit_died(e); })
    , m_barrack_captured_subscription(
          [this](const Engine::Core::BarrackCapturedEvent& e) {
            on_barrack_captured(e);
          })
    , m_stats_registry(services.stats)
    , m_owner_registry(services.owners)
    , m_nations(services.nations)
    , m_economy(services.economy) {
}

VictoryService::~VictoryService() = default;

void VictoryService::reset() {
  m_rule_set = {};
  m_traits = {};
  m_tracked_enemy_spawn_types.fill(false);
  m_tracked_local_spawn_types.fill(false);
  m_elapsed_time = 0.0;
  m_startup_delay = 0.0F;
  m_only_commander_defeat_armed = false;
  m_eliminate_commanders_armed = false;
  m_assassination = false;
  m_world_state_dirty = false;
  m_spectator_mode = false;
  m_spectator_saw_rivals = false;
  m_spectator_poll_timer = 0.0F;
  m_last_world_summary = {};
  m_has_world_summary = false;
  m_objective_complete.clear();
  m_optional_complete.clear();
  m_published_progress.clear();
  m_objective_owner = 1;
  m_victory_state.clear();
  m_outcome_reason.clear();
  m_world_ptr = nullptr;
}

void VictoryService::set_spectator_mode(bool enabled) {
  if (m_spectator_mode == enabled) {
    return;
  }
  m_spectator_mode = enabled;
  m_spectator_saw_rivals = false;
  m_spectator_poll_timer = k_spectator_poll_seconds;
  if (enabled) {

    m_traits.has_world_based_rules = true;
    m_world_state_dirty = true;
  }
}

void VictoryService::configure(const Game::Map::VictoryConfig& config,
                               int objective_owner) {
  configure(build_rule_set_from_config(config), objective_owner);
  m_shared_team_objectives = true;
}

void VictoryService::configure(const VictoryRuleSet& rules, int objective_owner) {
  reset();

  m_objective_owner = objective_owner;
  m_shared_team_objectives = false;
  m_rule_set = rules;
  if (m_rule_set.victory_rules.empty()) {
    qWarning() << "Configured empty victory rule set - defaulting to elimination";
    m_rule_set.victory_rules.emplace_back(
        EliminationVictoryRule{{QStringLiteral("barracks")}});
  }

  refresh_rule_metadata();
  m_world_state_dirty = true;
  m_startup_delay = k_startup_delay_seconds;
}

void VictoryService::use_commander_assassination() {
  VictoryRuleSet rules;
  rules.victory_rules.emplace_back(EliminateCommandersVictoryRule{});
  rules.defeat_rules.emplace_back(NoCommanderDefeatRule{});
  configure(rules, m_objective_owner);
  m_shared_team_objectives = true;
  m_assassination = true;
}

auto VictoryService::serialize_state() const -> QJsonObject {
  QJsonObject state;
  if (m_assassination) {
    state["assassination"] = true;
  }
  state["elapsed_time"] = m_elapsed_time;
  state["startup_delay"] = static_cast<double>(m_startup_delay);
  state["spectator_poll_timer"] = static_cast<double>(m_spectator_poll_timer);
  state["only_commander_defeat_armed"] = m_only_commander_defeat_armed;
  state["eliminate_commanders_armed"] = m_eliminate_commanders_armed;
  state["spectator_saw_rivals"] = m_spectator_saw_rivals;
  state["victory_state"] = m_victory_state;
  state["defeat_description"] = m_outcome_reason;
  QJsonArray complete;
  for (const bool done : m_objective_complete) {
    complete.append(done);
  }
  state["objective_complete"] = complete;
  QJsonArray optional_complete;
  for (const bool done : m_optional_complete) {
    optional_complete.append(done);
  }
  state["optional_complete"] = optional_complete;
  return state;
}

void VictoryService::restore_state(const QJsonObject& state) {
  if (state.isEmpty()) {
    return;
  }
  if (state.value("assassination").toBool()) {
    use_commander_assassination();
  }
  m_elapsed_time = state.value("elapsed_time").toDouble(0.0);
  m_startup_delay = static_cast<float>(state.value("startup_delay").toDouble(0.0));
  m_spectator_poll_timer =
      static_cast<float>(state.value("spectator_poll_timer").toDouble(0.0));
  m_only_commander_defeat_armed =
      state.value("only_commander_defeat_armed").toBool(false);
  m_eliminate_commanders_armed =
      state.value("eliminate_commanders_armed").toBool(false);
  m_spectator_saw_rivals = state.value("spectator_saw_rivals").toBool(false);
  m_victory_state = state.value("victory_state").toString();
  m_outcome_reason = state.value("defeat_description").toString();
  m_objective_complete.clear();
  m_published_progress.clear();
  for (const auto value : state.value("objective_complete").toArray()) {
    m_objective_complete.push_back(value.toBool(false));
  }
  m_optional_complete.clear();
  for (const auto value : state.value("optional_complete").toArray()) {
    m_optional_complete.push_back(value.toBool(false));
  }
  mark_world_dirty();
}

void VictoryService::update(Engine::Core::World& world, float delta_time) {
  if (!m_victory_state.isEmpty() ||
      (!m_spectator_mode && m_rule_set.victory_rules.empty())) {
    return;
  }

  m_world_ptr = &world;

  if ((m_traits.has_only_commander_defeat_rule && !m_only_commander_defeat_armed) ||
      (m_traits.has_eliminate_commanders_rule && !m_eliminate_commanders_armed)) {
    update_rule_arming(summarize_world(world));
  }

  if (m_startup_delay > 0.0F) {
    m_startup_delay = std::max(0.0F, m_startup_delay - delta_time);
    if (m_startup_delay > 0.0F) {
      return;
    }
    mark_world_dirty();
  }

  m_elapsed_time += static_cast<double>(delta_time);

  if (m_spectator_mode) {

    m_spectator_poll_timer += delta_time;
    if (m_spectator_poll_timer >= k_spectator_poll_seconds) {
      m_spectator_poll_timer = 0.0F;
      evaluate_spectator_state();
    }
    return;
  }

  if (m_shared_team_objectives && !m_assassination) {
    if (const auto* economy = world.get_system<NationEconomySystem>();
        economy != nullptr && economy->domination_winner() >= 0) {
      const bool won = are_friends(
          &m_owner_registry, m_objective_owner, economy->domination_winner());
      if (won) {
        finalize_game(
            QStringLiteral("victory"),
            QCoreApplication::translate("VictoryService",
                                        "Your side held every camp for 90 seconds."));
      } else {
        finalize_game(
            QStringLiteral("defeat"),
            QCoreApplication::translate("VictoryService",
                                        "The enemy held every camp for 90 seconds."));
      }
      return;
    }
  }

  if (m_world_state_dirty || !m_has_world_summary) {
    evaluate_world_state(world);
    return;
  }

  if (m_traits.has_time_based_victory || m_traits.has_undead_zone_rules ||
      m_traits.has_resource_victory || m_traits.has_wave_victory ||
      m_traits.has_time_limit_defeat || m_traits.has_convoy_rules ||
      m_traits.has_evacuation_rules) {
    evaluate_polled_rules();
  }
}

void VictoryService::on_unit_spawned(const Engine::Core::UnitSpawnedEvent& event) {
  Q_UNUSED(event);
  mark_world_dirty();
  reevaluate_world_state();
}

void VictoryService::on_unit_died(const Engine::Core::UnitDiedEvent& event) {
  Q_UNUSED(event);
  mark_world_dirty();
  reevaluate_world_state();
}

void VictoryService::on_barrack_captured(
    const Engine::Core::BarrackCapturedEvent& event) {
  Q_UNUSED(event);
  mark_world_dirty();
  reevaluate_world_state();
}

void VictoryService::mark_world_dirty() {
  if (m_traits.has_world_based_rules) {
    m_world_state_dirty = true;
  }
}

void VictoryService::reevaluate_world_state() {
  if (can_evaluate()) {
    evaluate_world_state(*m_world_ptr);
  }
}

void VictoryService::refresh_rule_metadata() {
  m_traits = analyze_rule_traits(m_rule_set);
  refresh_tracked_spawn_types();
}

void VictoryService::refresh_tracked_spawn_types() {
  for (std::size_t index = 0; index < Game::Units::k_spawn_type_count; ++index) {
    QString const name =
        Game::Units::spawn_typeToQString(static_cast<Game::Units::SpawnType>(index));
    m_tracked_enemy_spawn_types[index] =
        m_traits.tracked_enemy_structure_types.contains(name);
    m_tracked_local_spawn_types[index] =
        m_traits.tracked_local_structure_types.contains(name);
  }
}

void VictoryService::update_rule_arming(const WorldSummary& summary) {
  if (m_traits.has_only_commander_defeat_rule && !m_only_commander_defeat_armed &&
      (summary.local_non_commander_troop_count > 0 ||
       count_matching_structures(summary.local_owned_structure_counts,
                                 m_traits.only_commander_structure_types) > 0)) {
    m_only_commander_defeat_armed = true;
  }

  if (m_traits.has_eliminate_commanders_rule && !m_eliminate_commanders_armed &&
      summary.enemy_commander_count > 0) {
    m_eliminate_commanders_armed = true;
  }
}

void VictoryService::evaluate_polled_rules() {
  evaluate_rules(m_last_world_summary);
}

void VictoryService::evaluate_world_state(Engine::Core::World& world) {
  m_last_world_summary = summarize_world(world);
  m_has_world_summary = true;
  update_rule_arming(m_last_world_summary);
  m_world_state_dirty = false;
  evaluate_rules(m_last_world_summary);
}

void VictoryService::evaluate_rules(const WorldSummary& summary) {
  if (m_spectator_mode) {

    evaluate_spectator_state();
    return;
  }

  if (!m_rule_set.victory_rules.empty()) {
    bool objectives_changed = false;
    if (m_objective_complete.size() != m_rule_set.victory_rules.size()) {
      m_objective_complete.assign(m_rule_set.victory_rules.size(), false);
      objectives_changed = true;
    }

    bool all_satisfied = true;
    bool any_satisfied = false;
    for (std::size_t index = 0; index < m_rule_set.victory_rules.size(); ++index) {
      const bool satisfied =
          check_victory_rule(m_rule_set.victory_rules[index].rule, summary);
      if (m_objective_complete[index] != satisfied) {
        m_objective_complete[index] = satisfied;
        objectives_changed = true;
      }
      all_satisfied = all_satisfied && satisfied;
      any_satisfied = any_satisfied || satisfied;
    }

    const bool won =
        m_rule_set.require_all_victory_rules ? all_satisfied : any_satisfied;
    if (m_optional_complete.size() != m_rule_set.optional_rules.size()) {
      m_optional_complete.resize(m_rule_set.optional_rules.size(), false);
      objectives_changed = true;
    }
    for (std::size_t index = 0; index < m_rule_set.optional_rules.size(); ++index) {
      const auto& rule = m_rule_set.optional_rules[index].rule;
      // A survival condition is earned at the verdict, never at the opening.
      // Other optional goals (including an evacuation) stay earned.
      const bool complete =
          std::holds_alternative<ProtectGateVictoryRule>(rule)
              ? won && check_victory_rule(rule, summary)
              : m_optional_complete[index] || check_victory_rule(rule, summary);
      if (m_optional_complete[index] != complete) {
        m_optional_complete[index] = complete;
        objectives_changed = true;
      }
    }

    fill_progress_fingerprint(m_progress_scratch);
    if (m_progress_scratch != m_published_progress) {
      m_published_progress.swap(m_progress_scratch);
      objectives_changed = true;
    }

    if (objectives_changed && m_objectives_changed_callback) {
      m_objectives_changed_callback();
    }

    if (won) {
      finalize_game(QStringLiteral("victory"));
      return;
    }
  }

  for (const auto& condition : m_rule_set.defeat_rules) {
    if (check_defeat_rule(condition.rule, summary)) {
      finalize_game(QStringLiteral("defeat"), condition.description);
      return;
    }
  }
}

namespace {

auto team_for_owner(const OwnerRegistry& owners, int owner) -> CompetingTeam {
  const int team = owners.get_owner_team(owner);
  return {.team_id = team, .unteamed_owner = team == 0 ? owner : 0};
}

} // namespace

auto living_competing_teams(const Engine::Core::World& world,
                            const OwnerRegistry& owners) -> std::vector<CompetingTeam> {
  std::set<CompetingTeam> live_teams;
  for (auto [entity_id, unit_ref] : world.view<Engine::Core::UnitComponent>()) {
    const auto* unit = &unit_ref;
    if (unit->health <= 0 || Game::Core::is_neutral_owner(unit->owner_id)) {
      continue;
    }
    const auto owner_type = owners.get_owner_type(unit->owner_id);
    if (owner_type != OwnerType::Player && owner_type != OwnerType::AI) {
      continue;
    }
    if (unit->nation_id == Game::Systems::NationID::IronSepulcher) {
      continue;
    }
    live_teams.insert(team_for_owner(owners, unit->owner_id));
  }
  return {live_teams.begin(), live_teams.end()};
}

auto team_elimination_outcomes(const Engine::Core::World& world,
                               const OwnerRegistry& owners)
    -> std::vector<TeamOutcome> {
  std::set<CompetingTeam> participants;
  for (const auto& owner : owners.get_all_owners()) {
    if (!Game::Core::is_neutral_owner(owner.owner_id) &&
        (owner.type == OwnerType::Player || owner.type == OwnerType::AI)) {
      participants.insert(team_for_owner(owners, owner.owner_id));
    }
  }
  const auto alive = living_competing_teams(world, owners);
  std::vector<TeamOutcome> outcomes;
  outcomes.reserve(participants.size());
  for (const auto& team : participants) {
    auto outcome = EliminationOutcome::Playing;
    if (!std::binary_search(alive.begin(), alive.end(), team)) {
      outcome = EliminationOutcome::Defeat;
    } else if (participants.size() > 1 && alive.size() == 1) {
      outcome = EliminationOutcome::Victory;
    }
    outcomes.push_back({team, outcome});
  }
  return outcomes;
}

void VictoryService::evaluate_spectator_state() {
  if (m_world_ptr == nullptr) {
    return;
  }

  if (living_competing_teams(*m_world_ptr, m_owner_registry).size() >= 2U) {
    m_spectator_saw_rivals = true;
    return;
  }

  if (!m_spectator_saw_rivals) {

    return;
  }

  finalize_game(QStringLiteral("spectator"));
}

void VictoryService::finalize_game(const QString& state, const QString& reason) {
  m_victory_state = state;
  m_outcome_reason = reason;
  if (state == QLatin1String("victory")) {
    qInfo() << "VICTORY! Conditions met.";
  } else if (state == QLatin1String("spectator")) {
    qInfo() << "SPECTATOR: one side is left standing.";
  } else {
    qInfo() << "DEFEAT! Condition met.";
  }

  const auto& all_owners = m_owner_registry.get_all_owners();
  for (const auto& owner : all_owners) {
    if (owner.type == Game::Systems::OwnerType::Player ||
        owner.type == Game::Systems::OwnerType::AI) {
      m_stats_registry.mark_game_end(owner.owner_id);
    }
  }

  const auto* stats = m_stats_registry.get_stats(m_objective_owner);
  if (stats != nullptr) {
    qInfo() << "Final Stats - Troops Recruited:" << stats->troops_recruited
            << "Enemies Killed:" << stats->enemies_killed << "Losses:" << stats->losses
            << "(to wild:" << stats->losses_to_wild << ")"
            << "Barracks Owned:" << stats->barracks_owned
            << "Play Time:" << stats->play_time_sec << "seconds";
  }

  if (m_victory_callback) {
    m_victory_callback(m_victory_state);
  }
}

auto VictoryService::can_evaluate() const -> bool {
  return m_world_ptr != nullptr && m_startup_delay <= 0.0F && m_victory_state.isEmpty();
}

auto VictoryService::summarize_world(Engine::Core::World& world) const -> WorldSummary {
  WorldSummary summary;
  bool const track_enemy_structures = !m_traits.tracked_enemy_structure_types.isEmpty();
  bool const track_local_structures = !m_traits.tracked_local_structure_types.isEmpty();
  bool const track_structures = track_enemy_structures || track_local_structures;

  auto& nation_registry = m_nations;
  const auto* local_nation = nation_registry.get_nation_for_player(m_objective_owner);
  Game::Systems::NationID const local_nation_id =
      (local_nation != nullptr) ? local_nation->id
                                : nation_registry.default_nation_id();

  const auto* veins = world.get_system<CursedGoldVeinSystem>();

  for (auto [entity_id, unit_ref] : world.view<Engine::Core::UnitComponent>()) {
    const auto* unit = &unit_ref;
    if (unit->health <= 0) {
      continue;
    }

    const bool is_commander = world.has<Engine::Core::CommanderComponent>(entity_id);
    const bool is_local_unit =
        unit->owner_id == m_objective_owner ||
        (m_shared_team_objectives &&
         m_owner_registry.are_allies(m_objective_owner, unit->owner_id));
    if (is_local_unit) {
      // Refugees are never defenders, including during their spawn events.
      if (m_traits.has_evacuation_rules &&
          unit->spawn_type == Game::Units::SpawnType::Civilian) {
        continue;
      }
      summary.local_has_units = true;
      if (is_commander) {
        summary.local_commander_count += 1;
      } else if (Game::Units::is_troop_spawn(unit->spawn_type)) {
        summary.local_non_commander_troop_count += 1;
      }
    } else if (is_commander &&
               m_owner_registry.are_enemies(m_objective_owner, unit->owner_id)) {
      if (m_rule_set.include_ambient_undead ||
          unit->nation_id != Game::Systems::NationID::IronSepulcher) {
        summary.enemy_commander_count += 1;
      }
    }

    if (!track_structures) {
      continue;
    }

    auto const spawn_index = static_cast<std::size_t>(unit->spawn_type);
    if (spawn_index >= Game::Units::k_spawn_type_count) {
      continue;
    }
    bool const tracked_local = is_local_unit && track_local_structures &&
                               m_tracked_local_spawn_types[spawn_index];
    bool const tracked_enemy =
        track_enemy_structures && m_tracked_enemy_spawn_types[spawn_index];
    if (!tracked_local && !tracked_enemy) {
      continue;
    }
    // A shrine is a camp to the dead alone, and theirs count once they are a party to
    // this war.
    if ((veins != nullptr && veins->is_anchor(entity_id)) ||
        (is_sepulcher_shrine(*unit) &&
         (is_local_unit || !m_rule_set.include_ambient_undead))) {
      continue;
    }
    QString const unit_type = Game::Units::spawn_typeToQString(unit->spawn_type);

    if (tracked_local) {
      summary.local_owned_structure_counts[unit_type] += 1;
      if (m_traits.requires_captured_structure_tracking) {
        const auto* building =
            world.try_get<Engine::Core::BuildingComponent>(entity_id);
        if (building != nullptr && building->original_nation_id != local_nation_id) {
          summary.local_captured_structure_counts[unit_type] += 1;
        }
      }
      continue;
    }

    if (tracked_enemy &&
        m_owner_registry.are_enemies(m_objective_owner, unit->owner_id)) {
      summary.enemy_structure_counts[unit_type] += 1;
    }
  }

  return summary;
}

auto VictoryService::counted_progress(const VictoryRule& rule) const
    -> std::optional<CountedProgress> {
  return std::visit(
      Overloaded{
          [](const auto&) -> std::optional<CountedProgress> { return std::nullopt; },
          [this](const SurviveUndeadWaveVictoryRule& wave_rule)
              -> std::optional<CountedProgress> {
            return CountedProgress{
                .progress =
                    m_undead_zone_query != nullptr
                        ? m_undead_zone_query->completed_wave_count(wave_rule.zone_id)
                        : 0,
                .required = std::max(1, wave_rule.required_wave_count)};
          },
          [this](const SurviveWavesVictoryRule& wave_rule)
              -> std::optional<CountedProgress> {
            const int cleared = m_mission_wave_query != nullptr
                                    ? m_mission_wave_query->cleared_wave_count()
                                    : 0;
            const bool endless =
                m_mission_wave_query != nullptr && m_mission_wave_query->endless();
            const int required =
                endless ? cleared + 1 : std::max(1, wave_rule.required_wave_count);
            return CountedProgress{.progress = cleared, .required = required};
          },
          [this](
              const EvacuateCiviliansVictoryRule&) -> std::optional<CountedProgress> {
            if (m_evacuation_query == nullptr ||
                m_evacuation_query->civilian_count() == 0) {
              return std::nullopt;
            }
            return CountedProgress{.progress = m_evacuation_query->safe_count(),
                                   .required = m_evacuation_query->civilian_count()};
          },
          [this](const EscortConvoyVictoryRule& convoy_rule)
              -> std::optional<CountedProgress> {
            return CountedProgress{.progress = m_convoy_query != nullptr
                                                   ? m_convoy_query->delivered_wagons()
                                                   : 0,
                                   .required = convoy_rule.required_wagons};
          },
          [this](const ControlStructuresVictoryRule& control_rule)
              -> std::optional<CountedProgress> {
            return CountedProgress{
                .progress = count_matching_structures(
                    m_last_world_summary.local_owned_structure_counts,
                    control_rule.target.structure_types),
                .required = std::max(1, control_rule.target.required_count)};
          },
          [this](const CaptureStructuresVictoryRule& capture_rule)
              -> std::optional<CountedProgress> {
            return CountedProgress{
                .progress = count_matching_structures(
                    m_last_world_summary.local_captured_structure_counts,
                    capture_rule.target.structure_types),
                .required = std::max(1, capture_rule.target.required_count)};
          }},
      rule);
}

void VictoryService::fill_progress_fingerprint(std::vector<int>& out) const {
  out.clear();
  append_progress_fingerprint(m_rule_set.victory_rules, out);
  append_progress_fingerprint(m_rule_set.optional_rules, out);
}

void VictoryService::append_progress_fingerprint(
    const std::vector<VictoryObjective>& rules, std::vector<int>& out) const {
  for (const auto& objective : rules) {
    if (const auto* resources =
            std::get_if<AccumulateResourcesVictoryRule>(&objective.rule)) {
      const auto harvested = m_economy.get_harvested_all(m_objective_owner);
      for (const auto type : k_all_resource_types) {
        const int required = resources->required.get(type);
        if (required > 0) {
          out.push_back(std::min(harvested.get(type), required));
        }
      }
    } else if (const auto counted = counted_progress(objective.rule)) {
      out.push_back(std::clamp(counted->progress, 0, counted->required));
    }
  }
}

auto VictoryService::objectives() const -> std::vector<ObjectiveStatus> {
  return statuses_for(m_rule_set.victory_rules, m_objective_complete);
}

auto VictoryService::optional_objectives() const -> std::vector<ObjectiveStatus> {
  return statuses_for(m_rule_set.optional_rules, m_optional_complete);
}

auto VictoryService::statuses_for(const std::vector<VictoryObjective>& rules,
                                  const std::vector<bool>& complete_flags) const
    -> std::vector<ObjectiveStatus> {
  std::vector<ObjectiveStatus> out;
  out.reserve(rules.size());
  for (std::size_t index = 0; index < rules.size(); ++index) {
    const auto& objective = rules[index];
    const bool complete = index < complete_flags.size() && complete_flags[index];

    ObjectiveStatus status{.id = objective.id,
                           .description = objective.description,
                           .source_index = objective.source_index,
                           .progress = complete ? 1 : 0,
                           .required = 1,
                           .complete = complete};

    if (const auto* resources =
            std::get_if<AccumulateResourcesVictoryRule>(&objective.rule)) {
      const auto tally = resource_tally(m_economy.get_harvested_all(m_objective_owner),
                                        resources->required);
      status.detail = tally.text;
      status.compact_detail = tally.numbers;
      status.fraction = tally.fraction;
      status.required = std::max(1, tally.kinds);
      status.progress = tally.met;
    } else if (const auto counted = counted_progress(objective.rule)) {
      status.progress = counted->progress;
      status.required = counted->required;
    }

    status.progress = std::clamp(status.progress, 0, status.required);
    if (status.complete) {
      status.progress = status.required;
    }
    if (!std::holds_alternative<AccumulateResourcesVictoryRule>(objective.rule)) {
      status.fraction = static_cast<double>(status.progress) /
                        static_cast<double>(std::max(1, status.required));
    }
    if (status.complete) {
      status.fraction = 1.0;
    }
    out.push_back(std::move(status));
  }
  return out;
}

auto VictoryService::check_victory_rule(const VictoryRule& rule,
                                        const WorldSummary& summary) const -> bool {
  return std::visit(
      Overloaded{
          [&summary](const EliminationVictoryRule& elimination_rule) {
            return count_matching_structures(summary.enemy_structure_counts,
                                             elimination_rule.structure_types) == 0;
          },
          [this](const SurviveTimeVictoryRule& survive_rule) {
            return m_elapsed_time >= static_cast<double>(survive_rule.duration);
          },
          [&summary](const ControlStructuresVictoryRule& control_rule) {
            return count_matching_structures(summary.local_owned_structure_counts,
                                             control_rule.target.structure_types) >=
                   std::max(1, control_rule.target.required_count);
          },
          [&summary](const CaptureStructuresVictoryRule& capture_rule) {
            return count_matching_structures(summary.local_captured_structure_counts,
                                             capture_rule.target.structure_types) >=
                   std::max(1, capture_rule.target.required_count);
          },
          [this](const ClearUndeadZoneVictoryRule& zone_rule) {
            return m_undead_zone_query != nullptr &&
                   m_undead_zone_query->is_zone_cleared(zone_rule.zone_id);
          },
          [this](const PurifyShrineVictoryRule& zone_rule) {
            return m_undead_zone_query != nullptr &&
                   m_undead_zone_query->is_shrine_purified(zone_rule.zone_id);
          },
          [this](const SurviveUndeadWaveVictoryRule& zone_rule) {
            return m_undead_zone_query != nullptr &&
                   m_undead_zone_query->completed_wave_count(zone_rule.zone_id) >=
                       std::max(1, zone_rule.required_wave_count);
          },
          [this](const SurviveWavesVictoryRule& wave_rule) {
            if (m_mission_wave_query == nullptr || m_mission_wave_query->endless()) {
              return false;
            }
            return m_mission_wave_query->cleared_wave_count() >=
                   std::max(1, wave_rule.required_wave_count);
          },
          [this](const ProtectGateVictoryRule&) {
            return m_evacuation_query != nullptr && m_evacuation_query->gate_stands();
          },
          [this](const EvacuateCiviliansVictoryRule&) {
            return m_evacuation_query != nullptr && m_evacuation_query->bonus() > 0;
          },
          [this, &summary](const EscortConvoyVictoryRule& convoy_rule) {
            if (m_convoy_query == nullptr || summary.local_commander_count == 0) {
              return false;
            }
            const int delivered = m_convoy_query->delivered_wagons();
            return delivered >= convoy_rule.required_wagons &&
                   delivered == m_convoy_query->available_wagons();
          },
          [this](const AccumulateResourcesVictoryRule& resource_rule) {
            return m_economy.has_harvested_at_least(m_objective_owner,
                                                    resource_rule.required);
          },
          [this, &summary](const EliminateCommandersVictoryRule&) {
            return m_eliminate_commanders_armed && summary.enemy_commander_count == 0;
          }},
      rule);
}

auto VictoryService::overrun_status() const -> OverrunStatus {
  for (const auto& condition : m_rule_set.defeat_rules) {
    if (const auto* rule = std::get_if<SepulcherOverrunDefeatRule>(&condition.rule)) {
      return {.lost = m_undead_zone_query != nullptr
                          ? std::min(m_undead_zone_query->converted_outpost_count(),
                                     rule->outposts)
                          : 0,
              .limit = rule->outposts};
    }
  }
  return {};
}

auto VictoryService::seconds_until_deadline() const -> float {
  float shortest = -1.0F;
  for (const auto& condition : m_rule_set.defeat_rules) {
    if (const auto* rule = std::get_if<TimeLimitDefeatRule>(&condition.rule)) {
      const float remaining = std::max(
          0.0F,
          static_cast<float>(static_cast<double>(rule->duration) - m_elapsed_time));
      if (shortest < 0.0F || remaining < shortest) {
        shortest = remaining;
      }
    }
  }
  return shortest;
}

auto VictoryService::check_defeat_rule(const DefeatRule& rule,
                                       const WorldSummary& summary) const -> bool {
  return std::visit(
      Overloaded{
          [&summary](const NoUnitsDefeatRule&) { return !summary.local_has_units; },
          [&summary](const NoCommanderDefeatRule&) {
            return summary.local_commander_count == 0;
          },
          [&summary](const NoKeyStructuresDefeatRule& no_structures_rule) {
            return count_matching_structures(summary.local_owned_structure_counts,
                                             no_structures_rule.structure_types) == 0;
          },
          [this,
           &summary](const OnlyCommanderRemainingDefeatRule& isolated_commander_rule) {
            if (!m_only_commander_defeat_armed) {
              return false;
            }
            return summary.local_commander_count > 0 &&
                   summary.local_non_commander_troop_count == 0 &&
                   count_matching_structures(summary.local_owned_structure_counts,
                                             isolated_commander_rule.structure_types) ==
                       0;
          },
          [this](const TimeLimitDefeatRule& time_limit_rule) {
            return m_elapsed_time >= static_cast<double>(time_limit_rule.duration);
          },
          [this](const LoseConvoyDefeatRule& convoy_rule) {
            return m_convoy_query != nullptr &&
                   m_convoy_query->available_wagons() < convoy_rule.required_wagons;
          },
          [this](const SepulcherOverrunDefeatRule& overrun_rule) {
            return m_undead_zone_query != nullptr &&
                   m_undead_zone_query->converted_outpost_count() >=
                       overrun_rule.outposts;
          }},
      rule);
}

} // namespace Game::Systems
