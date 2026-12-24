#include "mission_stage_tracker.h"

#include <QJsonArray>

#include <algorithm>
#include <cmath>
#include <limits>

#include "game/core/component_commander.h"
#include "game/core/world.h"
#include "game/session/session_context.h"
#include "game/systems/cursed_gold_vein_system.h"
#include "game/systems/nation_registry.h"
#include "game/systems/owner_registry.h"
#include "game/systems/player_resource_registry.h"
#include "game/systems/undead_awakening_system.h"
#include "units/spawn_type.h"

namespace Game::Mission {

namespace {

constexpr float k_default_reach_radius = 6.0F;

constexpr float k_target_structure_match_radius = 30.0F;

auto matches_type(const std::vector<QString>& wanted, const QString& type) -> bool {
  return std::any_of(wanted.begin(), wanted.end(), [&type](const QString& candidate) {
    return candidate.compare(type, Qt::CaseInsensitive) == 0;
  });
}

auto out_of(int progress, int required) -> StageProgress {
  const int needed = std::max(1, required);
  return {.progress = std::clamp(progress, 0, needed), .required = needed};
}

} // namespace

// What counts for one stage among everything on the map.
struct MissionStageTracker::StageTally {
  int our_structures = 0;
  int enemy_structures = 0;
  int enemy_commanders = 0;
  int our_troops_there = 0;
  // The wanted structure closest to the place the stage points to.
  float place_distance = std::numeric_limits<float>::max();
  bool place_is_ours = false;
};

void MissionStageTracker::configure(const MissionDefinition& mission,
                                    int local_owner_id,
                                    const MissionPositionToWorld& to_world) {
  clear();
  m_local_owner_id = local_owner_id;

  m_rules.reserve(mission.stages.size());
  m_stages.reserve(mission.stages.size());

  for (const auto& authored : mission.stages) {
    m_rules.push_back({.authored = authored});

    auto& stage = m_stages.emplace_back();
    stage.id = authored.id;
    stage.title = authored.title;
    stage.description = authored.description;
    stage.hint = authored.hint;
    stage.type = authored.type.trimmed().toLower();
    stage.required = std::max(1, authored.required_count.value_or(1));
    stage.has_target = authored.target.has_value();
    if (authored.target && to_world) {
      stage.target = to_world(*authored.target);
    }
  }
}

void MissionStageTracker::clear() {
  m_rules.clear();
  m_stages.clear();
}

auto MissionStageTracker::active_index() const -> int {
  const auto open = std::ranges::find(m_stages, false, &StageStatus::complete);
  return open != m_stages.end() ? static_cast<int>(open - m_stages.begin()) : -1;
}

auto MissionStageTracker::active_target() const -> std::optional<QVector3D> {
  const int active = active_index();
  if (active < 0 || !m_stages[static_cast<std::size_t>(active)].has_target) {
    return std::nullopt;
  }
  return m_stages[static_cast<std::size_t>(active)].target;
}

auto MissionStageTracker::serialize() const -> QJsonObject {
  QJsonArray stages;
  for (std::size_t i = 0; i < m_stages.size(); ++i) {
    QJsonObject entry;
    entry["id"] = m_stages[i].id;
    entry["progress"] = m_stages[i].progress;
    entry["complete"] = m_stages[i].complete;
    if (m_rules[i].baseline) {
      entry["baseline"] = *m_rules[i].baseline;
    }
    stages.append(entry);
  }

  QJsonObject root;
  root["stages"] = stages;
  return root;
}

void MissionStageTracker::restore(const QJsonObject& state) {
  const QJsonArray saved = state.value("stages").toArray();
  for (int i = 0; i < saved.size(); ++i) {
    const QJsonObject entry = saved.at(i).toObject();
    const QString id = entry.value("id").toString();

    // Stages without a name are told apart by their order.
    const auto match =
        id.isEmpty()
            ? m_stages.begin() + std::min<std::ptrdiff_t>(i, std::ssize(m_stages))
            : std::ranges::find(m_stages, id, &StageStatus::id);
    if (match == m_stages.end()) {
      continue;
    }

    match->complete = entry.value("complete").toBool();
    match->progress =
        match->complete
            ? match->required
            : std::clamp(entry.value("progress").toInt(), 0, match->required);
    if (entry.contains("baseline")) {
      m_rules[static_cast<std::size_t>(match - m_stages.begin())].baseline =
          entry.value("baseline").toInt();
    }
  }
}

auto MissionStageTracker::take_stock(Game::Session::SessionContext& session) const
    -> std::vector<StageTally> {
  auto& world = session.world();
  const auto& owners = session.owners();
  const auto& nations = session.nations();
  const auto* nation = nations.get_nation_for_player(m_local_owner_id);
  const auto our_nation = nation != nullptr ? nation->id : nations.default_nation_id();
  const auto* veins = world.get_system<Game::Systems::CursedGoldVeinSystem>();

  std::vector<StageTally> tallies(m_stages.size());
  for (auto [entity, unit, transform] :
       world.entity_view<const Engine::Core::UnitComponent,
                         const Engine::Core::TransformComponent>()) {
    const bool is_ours = unit.owner_id == m_local_owner_id;
    if (unit.health <= 0 ||
        (!is_ours && !owners.are_enemies(m_local_owner_id, unit.owner_id))) {
      continue;
    }

    const bool is_commander = entity.has_component<Engine::Core::CommanderComponent>();
    const auto* building = entity.get_component<Engine::Core::BuildingComponent>();
    const bool never_taken =
        is_ours && (building == nullptr || building->original_nation_id == our_nation);
    // The anchor of a gold vein and a purified shrine of the dead are nobody's camp.
    const bool is_landmark = (veins != nullptr && veins->is_anchor(entity.get_id())) ||
                             (is_ours && Game::Systems::is_sepulcher_shrine(unit));
    const QString unit_type = Game::Units::spawn_typeToQString(unit.spawn_type);

    for (std::size_t i = 0; i < m_stages.size(); ++i) {
      const auto& stage = m_stages[i];
      const auto& asked = m_rules[i].authored;
      auto& tally = tallies[i];
      const float distance = stage.has_target
                                 ? std::hypot(transform.position.x - stage.target.x(),
                                              transform.position.z - stage.target.z())
                                 : std::numeric_limits<float>::max();

      tally.enemy_commanders += !is_ours && is_commander ? 1 : 0;
      tally.our_troops_there +=
          is_ours && !is_commander &&
                  distance <= asked.target_radius.value_or(k_default_reach_radius)
              ? 1
              : 0;

      if (is_landmark || !matches_type(asked.structure_types, unit_type) ||
          (never_taken && stage.type == QStringLiteral("capture_structures"))) {
        continue;
      }
      tally.our_structures += is_ours ? 1 : 0;
      tally.enemy_structures += is_ours ? 0 : 1;
      if (distance <= k_target_structure_match_radius &&
          distance < tally.place_distance) {
        tally.place_distance = distance;
        tally.place_is_ours = is_ours;
      }
    }
  }
  return tallies;
}

auto MissionStageTracker::measure(std::size_t index,
                                  const StageTally& tally,
                                  const StageWorldFacts& facts,
                                  Game::Session::SessionContext& session)
    -> StageProgress {
  auto& rule = m_rules[index];
  const auto& asked = rule.authored;
  const QString& type = m_stages[index].type;
  const int wanted = asked.required_count.value_or(1);
  const auto lost = [&rule](int left) {
    rule.baseline = rule.baseline.value_or(left);
    return *rule.baseline - left;
  };

  if (type == QStringLiteral("capture_structures") && asked.target) {
    return out_of(tally.place_is_ours ? 1 : 0, 1);
  }
  if (type == QStringLiteral("capture_structures") ||
      type == QStringLiteral("control_structures")) {
    return out_of(tally.our_structures, wanted);
  }
  if (type == QStringLiteral("destroy_structures")) {
    return out_of(lost(tally.enemy_structures), wanted);
  }
  if (type == QStringLiteral("eliminate_commanders")) {
    const int killed = lost(tally.enemy_commanders);
    return out_of(killed, asked.required_count.value_or(*rule.baseline));
  }
  if (type == QStringLiteral("reach_position")) {
    return out_of(tally.our_troops_there, 1);
  }
  if (type == QStringLiteral("survive_time")) {
    return out_of(static_cast<int>(std::floor(facts.elapsed_seconds)),
                  static_cast<int>(std::ceil(asked.duration.value_or(0.0F))));
  }
  if (type == QStringLiteral("survive_waves")) {
    return out_of(facts.cleared_wave_count, asked.wave_count.value_or(1));
  }
  if (type == QStringLiteral("survive_undead_wave")) {
    const auto* the_dead =
        session.world().get_system<Game::Systems::UndeadAwakeningSystem>();
    const QString zone = asked.zone_id.value_or(QString());
    return out_of(the_dead != nullptr ? the_dead->completed_wave_count(zone) : 0,
                  asked.wave_count.value_or(1));
  }
  if (type == QStringLiteral("accumulate_resources")) {
    const auto goods = Game::Systems::resource_tally(
        session.economy().get_harvested_all(m_local_owner_id),
        asked.resources.value_or(Game::Systems::ResourceAmounts{}));
    return {.progress = std::min(goods.met, std::max(1, goods.kinds)),
            .required = std::max(1, goods.kinds),
            .fraction = goods.fraction,
            .detail = goods.text,
            .compact_detail = goods.numbers};
  }
  return out_of(0, wanted);
}

auto MissionStageTracker::update(Game::Session::SessionContext& session,
                                 const StageWorldFacts& facts) -> bool {
  const auto tallies = take_stock(session);
  bool changed = false;
  // A route marker lies behind the player once he holds a place further on.
  bool further_on = false;

  for (std::size_t i = m_stages.size(); i-- > 0;) {
    auto now = m_stages[i];
    static_cast<StageProgress&>(now) = measure(i, tallies[i], facts, session);
    const bool passed = further_on && now.type == QStringLiteral("reach_position");
    now.complete = now.complete || passed || now.progress >= now.required;
    if (now.complete) {
      now.progress = now.required;
    }
    now.target_structure_present =
        tallies[i].place_distance <= k_target_structure_match_radius;
    now.target_structure_is_local = tallies[i].place_is_ours;

    further_on = further_on || (now.complete && now.has_target);
    changed = changed || now != m_stages[i];
    m_stages[i] = std::move(now);
  }

  return changed;
}

} // namespace Game::Mission
