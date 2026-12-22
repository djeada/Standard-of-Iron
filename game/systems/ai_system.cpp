#include "ai_system.h"

#include <QDebug>
#include <QJsonArray>
#include <queue>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>

#include "../command/command_queue.h"
#include "../core/ambient_session.h"
#include "../core/component_combat.h"
#include "../core/component_core.h"
#include "../core/component_gameplay.h"
#include "../core/world.h"
#include "../session/session_context.h"
#include "../units/spawn_type.h"
#include "ai_system/ai_command_applier.h"
#include "ai_system/ai_doctrine_catalog.h"
#include "ai_system/ai_doctrine_rules.h"
#include "ai_system/ai_snapshot_builder.h"
#include "ai_system/ai_strategy.h"
#include "ai_system/ai_tribute.h"
#include "ai_system/behaviors/ally_aid_behavior.h"
#include "ai_system/behaviors/assault_behavior.h"
#include "ai_system/behaviors/attack_behavior.h"
#include "ai_system/behaviors/builder_behavior.h"
#include "ai_system/behaviors/commander_behavior.h"
#include "ai_system/behaviors/defend_behavior.h"
#include "ai_system/behaviors/economy_behavior.h"
#include "ai_system/behaviors/expand_behavior.h"
#include "ai_system/behaviors/garrison_behavior.h"
#include "ai_system/behaviors/gather_behavior.h"
#include "ai_system/behaviors/gold_vein_behavior.h"
#include "ai_system/behaviors/harass_behavior.h"
#include "ai_system/behaviors/local_engagement_behavior.h"
#include "ai_system/behaviors/mercenary_behavior.h"
#include "ai_system/behaviors/production_behavior.h"
#include "ai_system/behaviors/rampart_behavior.h"
#include "ai_system/behaviors/retreat_behavior.h"
#include "ai_system/behaviors/sepulcher_expedition_behavior.h"
#include "ai_system/behaviors/squad_discipline_behavior.h"
#include "core/event_manager.h"
#include "economy/marketplace_system.h"
#include "economy/nation_recruitment.h"
#include "economy/production_service.h"
#include "nation_registry.h"
#include "owner_registry.h"
#include "player_resource_registry.h"
#include "systems/ai_system/ai_types.h"
#include "systems/ai_system/ai_worker.h"
#include "systems/economy/nation_economy_system.h"

namespace Game::Systems {

namespace {

auto initial_ai_update_timer(std::size_t index,
                             std::size_t count,
                             float update_interval) -> float {
  if ((count <= 1U) || (update_interval <= 0.0F)) {
    return 0.0F;
  }

  return update_interval * static_cast<float>(index) / static_cast<float>(count);
}

void apply_nation_default_strategy(AI::AIContext& context,
                                   const Game::Systems::NationRegistry& nations) {
  const auto* nation = nations.get_nation_for_player(context.player_id);
  if (nation == nullptr) {
    return;
  }

  context.nation = nation;
  if (nation->ai_profile.empty()) {
    return;
  }

  context.strategy_config =
      AI::AIStrategyFactory::create_config(AI::AIStrategyFactory::parse_strategy(
          QString::fromStdString(nation->ai_profile)));
}

} // namespace

AISystem::AISystem(Services services)
    : m_services(services) {

  AI::ensure_ai_doctrine_catalog_loaded();

  m_building_attacked_subscription =
      Engine::Core::ScopedEventSubscription<Engine::Core::BuildingAttackedEvent>(
          [this](const Engine::Core::BuildingAttackedEvent& event) {
            this->on_building_attacked(event);
          });

  if (m_services.authority) {
    initialize_ai_players();
  }
}

void AISystem::populate_behavior_registry(AI::AIBehaviorRegistry& registry) {
  registry.register_behavior(std::make_unique<AI::GarrisonBehavior>());
  registry.register_behavior(std::make_unique<AI::RetreatBehavior>());
  registry.register_behavior(std::make_unique<AI::SepulcherExpeditionBehavior>());
  registry.register_behavior(std::make_unique<AI::DefendBehavior>());
  registry.register_behavior(std::make_unique<AI::AllyAidBehavior>());
  registry.register_behavior(std::make_unique<AI::AssaultBehavior>());
  registry.register_behavior(std::make_unique<AI::ProductionBehavior>());
  registry.register_behavior(std::make_unique<AI::BuilderBehavior>());
  registry.register_behavior(std::make_unique<AI::EconomyBehavior>());
  registry.register_behavior(std::make_unique<AI::MercenaryBehavior>());
  registry.register_behavior(std::make_unique<AI::SquadDisciplineBehavior>());
  registry.register_behavior(std::make_unique<AI::CommanderBehavior>());
  registry.register_behavior(std::make_unique<AI::ExpandBehavior>());
  registry.register_behavior(std::make_unique<AI::GoldVeinBehavior>());
  registry.register_behavior(std::make_unique<AI::RampartBehavior>());
  registry.register_behavior(std::make_unique<AI::HarassBehavior>());
  registry.register_behavior(std::make_unique<AI::AttackBehavior>());
  registry.register_behavior(std::make_unique<AI::LocalEngagementBehavior>());
  registry.register_behavior(std::make_unique<AI::GatherBehavior>());
}

void AISystem::reinitialize() {
  shutdown_workers();

  m_total_game_time = 0.0F;
  m_update_count = 0;
  m_last_any_plea_at = -1.0e9F;
  m_latest_appeal_id = 0;
  m_alliance = nullptr;
  m_command_filter.reset();
  m_completed_decision_count = 0;
  m_applied_command_count = 0;
  m_refused_command_count = 0;
  m_decisions_over_wait_budget = 0;
  m_longest_decision_wait_us = 0;
  m_snapshot_build_count = 0;
  m_initial_decisions_prepared = false;
  m_initial_decisions_ready.store(false, std::memory_order_release);

  if (m_services.authority) {
    initialize_ai_players();
  }
}

namespace {

void submit_effect(Engine::Core::World& world,
                   int owner,
                   Game::Command::Payload payload) {
  Game::Command::submit(world, Game::Command::Source::AI, owner, std::move(payload));
}

// Use one scholar for both projects in succession. A second scholar already
// in the field can begin the remaining project on the next decision.
void plan_temple_study(Engine::Core::World& world,
                       const AI::AISnapshot& snapshot,
                       const BuildingResearch& research) {
  using Game::Units::SpawnType;
  constexpr auto scholar = Game::Units::TroopType::Philosopher;
  const int owner = snapshot.player_id;
  const auto housing = research.project(owner, ResearchTopic::Housing);
  const auto masonry = research.project(owner, ResearchTopic::Masonry);
  const bool need_housing = !housing.completed() && !housing.active();
  const bool need_masonry = !masonry.completed() && !masonry.active();
  if (!need_housing && !need_masonry) {
    return;
  }

  Engine::Core::EntityID temple = 0;
  Engine::Core::EntityID idle = 0;
  bool has_scholar = false;
  bool has_home = false;
  for (const auto& unit : snapshot.friendly_units) {
    if (unit.owner_id != owner || unit.health <= 0) {
      continue;
    }
    if (unit.spawn_type == SpawnType::Home) {
      has_home = true;
    } else if (unit.spawn_type == SpawnType::Philosopher) {
      has_scholar = true;
      if (!research.busy(unit.id)) {
        idle = unit.id;
      }
    } else if (unit.spawn_type == SpawnType::Temple && unit.production.has_component) {
      const auto& prod = unit.production;
      has_scholar |= (prod.in_progress && prod.product_type == scholar) ||
                     std::ranges::find(prod.queued, scholar) != prod.queued.end();
      if (!prod.in_progress && prod.manpower_available > 0) {
        temple = unit.id;
      }
    }
  }
  if (idle != 0) {
    const auto topic = need_housing && (has_home || !need_masonry)
                           ? ResearchTopic::Housing
                           : ResearchTopic::Masonry;
    submit_effect(
        world, owner, Game::Command::Research{.philosopher = idle, .topic = topic});
  } else if (!has_scholar && temple != 0 &&
             ProductionService::can_start_production(world, temple, scholar) ==
                 ProductionResult::Success) {
    submit_effect(
        world, owner, Game::Command::Produce{.building = temple, .product = scholar});
  }
}

} // namespace

auto AISystem::submit_decision_job(AIInstance& ai,
                                   Engine::Core::World& world,
                                   float delta_time) -> bool {
  AI::AISnapshot snapshot = Game::Systems::AI::AISnapshotBuilder::build(
      world, ai.context.player_id, &ai.known_objectives);
  snapshot.game_time = m_total_game_time;
  if (const auto* levy = world.get_system<NationEconomySystem>()) {
    snapshot.seconds_to_next_levy =
        levy->seconds_to_next_levy(world, ai.context.player_id);
    if (Game::Session::session_for(world).rules().mode ==
            Game::Session::MatchMode::Skirmish &&
        !AI::is_no_economy_nation(ai.context)) {
      plan_temple_study(world, snapshot, levy->research());
    }
  }
  snapshot.pledges = ai.pledges;
  if (ai.context.strategy_config.posture == AI::AIPosture::Garrison) {
    const float lx = snapshot.ward.x;
    const float lz = snapshot.ward.z;
    const float lhx = snapshot.has_ward ? snapshot.ward.reach_half_x() : 0.0F;
    const float lhz = snapshot.has_ward ? snapshot.ward.reach_half_z() : 0.0F;
    const auto& prev = ai.last_leash;
    const bool changed =
        !prev.sent || std::abs(prev.x - lx) > 0.25F || std::abs(prev.z - lz) > 0.25F ||
        std::abs(prev.half_x - lhx) > 0.25F || std::abs(prev.half_z - lhz) > 0.25F;
    if (changed) {
      ai.last_leash = {.sent = true, .x = lx, .z = lz, .half_x = lhx, .half_z = lhz};
      submit_effect(world,
                    ai.context.player_id,
                    Game::Command::SetGarrisonLeash{
                        .x = lx, .z = lz, .half_x = lhx, .half_z = lhz});
    }
  }
  ++m_snapshot_build_count;

  AI::AIJob job;
  job.snapshot = std::move(snapshot);
  job.context = ai.context;
  job.context.nation = nullptr;
  job.delta_time = delta_time;
  const auto* bound = Game::Session::services_for_or_null(world);
  job.session = bound != nullptr ? bound->session : nullptr;
  merge_building_attacks(ai, job.context);

  if (!ai.worker->try_submit(std::move(job))) {
    return false;
  }

  ai.job_pending = true;
  ai.job_due_update = m_update_count + k_decision_latency_updates;
  return true;
}

void AISystem::prepare_initial_decisions(Engine::Core::World& world) {
  m_initial_decisions_prepared = true;
  if (Game::Session::session_for(world).log_follower() || m_ai_instances.empty()) {
    m_initial_decisions_ready.store(true, std::memory_order_release);
    return;
  }

  const std::size_t count = m_ai_instances.size();
  for (std::size_t index = 0; index < count; ++index) {
    auto& ai = m_ai_instances[index];
    if (ai.job_pending) {
      continue;
    }
    const float stagger = initial_ai_update_timer(index, count, m_update_interval);
    if (submit_decision_job(ai, world, m_update_interval)) {
      ai.update_timer = -stagger;
    }
  }
}

auto AISystem::await_initial_decisions(std::chrono::milliseconds budget) -> bool {
  if (!m_initial_decisions_prepared) {
    return false;
  }

  const auto deadline = std::chrono::steady_clock::now() + budget;
  bool all_idle = true;
  for (auto& ai : m_ai_instances) {
    if (!ai.job_pending) {
      continue;
    }
    const auto now = std::chrono::steady_clock::now();
    const auto remaining =
        now >= deadline
            ? std::chrono::microseconds{0}
            : std::chrono::duration_cast<std::chrono::microseconds>(deadline - now);
    if (!ai.worker->wait_idle(remaining)) {
      all_idle = false;
    }
  }

  m_initial_decisions_ready.store(all_idle, std::memory_order_release);
  return all_idle;
}

auto AISystem::initial_decisions_ready() const -> bool {
  return m_initial_decisions_ready.load(std::memory_order_acquire);
}

void AISystem::wait_for_decisions() {
  for (auto& ai : m_ai_instances) {
    if (ai.worker) {
      ai.worker->wait_idle();
    }
  }
}

void AISystem::shutdown_workers() {
  for (auto& ai : m_ai_instances) {
    if (ai.worker) {
      ai.worker->stop();
    }
    ai.context.nation = nullptr;
  }
  m_ai_instances.clear();
  m_worker_pool.reset();
}

auto AISystem::decision_thread_count() const -> std::size_t {
  return (m_worker_pool != nullptr) ? m_worker_pool->thread_count() : 0U;
}

void AISystem::initialize_ai_players() {
  auto& registry = m_services.owners;
  const auto& ai_owner_ids = registry.get_ai_owner_ids();

  if (ai_owner_ids.empty()) {
    return;
  }

  m_worker_pool = std::make_unique<AI::AIWorkerPool>(
      AI::AIWorkerPool::default_thread_count(ai_owner_ids.size()));

  for (std::size_t index = 0; index < ai_owner_ids.size(); ++index) {
    uint32_t const player_id = ai_owner_ids[index];
    AIInstance instance;
    instance.context.player_id = player_id;
    instance.context.state = AI::AIState::Idle;
    instance.behavior_registry = std::make_unique<AI::AIBehaviorRegistry>();
    populate_behavior_registry(*instance.behavior_registry);
    instance.worker =
        std::make_unique<AI::AIWorker>(*m_worker_pool, *instance.behavior_registry);
    instance.update_timer =
        initial_ai_update_timer(index, ai_owner_ids.size(), m_update_interval);
    apply_nation_default_strategy(instance.context, m_services.nations);

    m_ai_instances.push_back(std::move(instance));
  }
}

void AISystem::sync_new_ai_owners() {
  if (!m_services.authority) {
    return;
  }
  const auto& ai_owner_ids = m_services.owners.get_ai_owner_ids();
  if (ai_owner_ids.empty()) {
    return;
  }
  for (uint32_t const player_id : ai_owner_ids) {
    const auto existing =
        std::find_if(m_ai_instances.begin(),
                     m_ai_instances.end(),
                     [player_id](const AIInstance& inst) {
                       return inst.context.player_id == static_cast<int>(player_id);
                     });
    if (existing != m_ai_instances.end()) {
      if (existing->context.nation == nullptr) {
        apply_nation_default_strategy(existing->context, m_services.nations);
      }
      continue;
    }
    if (m_worker_pool == nullptr) {
      m_worker_pool = std::make_unique<AI::AIWorkerPool>(
          AI::AIWorkerPool::default_thread_count(ai_owner_ids.size()));
    }
    AIInstance instance;
    instance.context.player_id = static_cast<int>(player_id);
    instance.context.state = AI::AIState::Idle;
    instance.behavior_registry = std::make_unique<AI::AIBehaviorRegistry>();
    populate_behavior_registry(*instance.behavior_registry);
    instance.worker =
        std::make_unique<AI::AIWorker>(*m_worker_pool, *instance.behavior_registry);
    instance.update_timer = 0.0F;
    apply_nation_default_strategy(instance.context, m_services.nations);
    m_ai_instances.push_back(std::move(instance));
  }
}

AISystem::~AISystem() = default;

void AISystem::set_ai_profile(int player_id, const AI::AIPlayerProfile& profile) {
  for (auto& ai : m_ai_instances) {
    if (ai.context.player_id == player_id) {
      auto config = AI::AIStrategyFactory::create_config(profile);
      ai.context.strategy_config = config;
      if (ai.job_pending) {
        ai.pending_strategy_config = std::move(config);
      } else {
        ai.pending_strategy_config.reset();
      }
      break;
    }
  }
}

auto AISystem::ai_player_state(int player_id) const -> AIPlayerState {
  for (const auto& ai : m_ai_instances) {
    if (ai.context.player_id != player_id) {
      continue;
    }
    const auto& config = ai.context.strategy_config;
    return {.valid = true,
            .strategy = config.strategy,
            .posture = config.posture,
            .state = ai.context.state,
            .aggression_modifier = config.aggression_modifier,
            .defense_modifier = config.defense_modifier,
            .proactive_attack_size = config.proactive_attack_size,
            .reactive_attack_size = config.reactive_attack_size,
            .difficulty_level = config.difficulty.level,
            .update_interval_multiplier = config.difficulty.update_interval_multiplier,
            .production_rate_multiplier = config.difficulty.production_rate_multiplier,
            .scouting_distance_multiplier =
                config.difficulty.scouting_distance_multiplier};
  }
  return {};
}

auto AISystem::serialize_state() const -> QJsonObject {
  QJsonObject state;
  state["update_count"] = static_cast<double>(m_update_count);
  state["total_game_time"] = static_cast<double>(m_total_game_time);
  QJsonArray players;
  for (const auto& ai : m_ai_instances) {
    QJsonObject entry;
    entry["player_id"] = ai.context.player_id;
    entry["update_timer"] = static_cast<double>(ai.update_timer);
    entry["state"] = static_cast<int>(ai.context.state);

    const auto& config = ai.context.strategy_config;
    QJsonObject profile;
    profile["strategy"] = AI::AIStrategyFactory::strategy_to_string(config.strategy);
    profile["posture"] = AI::AIStrategyFactory::posture_to_string(config.posture);
    if (!config.runs_economy) {
      profile["economy"] = false;
    }
    profile["aggression"] = static_cast<double>(config.personality.aggression);
    profile["defense"] = static_cast<double>(config.personality.defense);
    profile["harassment"] = static_cast<double>(config.personality.harassment);
    profile["difficulty"] = config.difficulty.level;
    if (config.doctrine != nullptr) {
      profile["doctrine"] = QString::fromStdString(config.doctrine->id);
    }
    entry["profile"] = profile;
    if (!ai.marketplace_asked.empty()) {
      QJsonArray asked;
      for (const int human : ai.marketplace_asked) {
        asked.append(human);
      }
      entry["marketplace_asked"] = asked;
    }
    if (!ai.context.sepulcher_expeditions.empty()) {
      QJsonArray expeditions;
      for (const auto& exp : ai.context.sepulcher_expeditions) {
        QJsonObject exp_obj;
        exp_obj["target_barracks_id"] = static_cast<qint64>(exp.target_barracks_id);
        exp_obj["origin_shrine_id"] = static_cast<qint64>(exp.origin_shrine_id);
        exp_obj["started_at"] = static_cast<double>(exp.started_at);
        QJsonArray members;
        for (const auto id : exp.members) {
          members.append(static_cast<qint64>(id));
        }
        exp_obj["members"] = members;
        expeditions.append(exp_obj);
      }
      entry["sepulcher_expeditions"] = expeditions;
    }
    if (!ai.context.sepulcher_target_cooldowns.empty()) {
      QJsonArray cooldowns;
      for (const auto& [target_id, until] : ai.context.sepulcher_target_cooldowns) {
        QJsonObject cd_obj;
        cd_obj["target_id"] = static_cast<qint64>(target_id);
        cd_obj["until"] = static_cast<double>(until);
        cooldowns.append(cd_obj);
      }
      entry["sepulcher_cooldowns"] = cooldowns;
    }

    players.append(entry);
  }
  state["players"] = players;
  return state;
}

void AISystem::restore_state(const QJsonObject& state) {
  if (state.isEmpty()) {
    return;
  }
  sync_new_ai_owners();
  m_command_filter.reset();
  m_update_count =
      static_cast<std::uint64_t>(state.value("update_count").toDouble(0.0));
  m_total_game_time = static_cast<float>(state.value("total_game_time").toDouble(0.0));
  m_last_any_plea_at = m_total_game_time;
  for (auto& ai : m_ai_instances) {
    ai.last_plea_at = m_total_game_time;
    ai.last_defend_appeal_at = m_total_game_time;
    ai.last_attack_appeal_at = m_total_game_time;
    ai.appealed_wave_committed_at = m_total_game_time;
  }
  for (const auto value : state.value("players").toArray()) {
    const auto entry = value.toObject();
    const int player_id = entry.value("player_id").toInt(-1);
    for (auto& ai : m_ai_instances) {
      if (ai.context.player_id != player_id) {
        continue;
      }
      ai.update_timer = static_cast<float>(entry.value("update_timer").toDouble(0.0));
      ai.context.state = static_cast<AI::AIState>(
          entry.value("state").toInt(static_cast<int>(AI::AIState::Idle)));
      ai.marketplace_asked.clear();
      for (const auto human : entry.value("marketplace_asked").toArray()) {
        ai.marketplace_asked.push_back(human.toInt());
      }
      ai.context.sepulcher_expeditions.clear();
      for (const auto exp_val : entry.value("sepulcher_expeditions").toArray()) {
        const auto exp_obj = exp_val.toObject();
        AI::AIContext::SepulcherExpedition exp;
        exp.target_barracks_id = static_cast<Engine::Core::EntityID>(
            exp_obj.value("target_barracks_id").toVariant().toULongLong());
        exp.origin_shrine_id = static_cast<Engine::Core::EntityID>(
            exp_obj.value("origin_shrine_id").toVariant().toULongLong());
        exp.started_at = static_cast<float>(exp_obj.value("started_at").toDouble(0.0));
        for (const auto m_val : exp_obj.value("members").toArray()) {
          exp.members.push_back(
              static_cast<Engine::Core::EntityID>(m_val.toVariant().toULongLong()));
        }
        if (exp.target_barracks_id != 0 && !exp.members.empty()) {
          ai.context.sepulcher_expeditions.push_back(std::move(exp));
        }
      }
      ai.context.sepulcher_target_cooldowns.clear();
      for (const auto cd_val : entry.value("sepulcher_cooldowns").toArray()) {
        const auto cd_obj = cd_val.toObject();
        const auto tid = static_cast<Engine::Core::EntityID>(
            cd_obj.value("target_id").toVariant().toULongLong());
        const auto until = static_cast<float>(cd_obj.value("until").toDouble(0.0));
        if (tid != 0) {
          ai.context.sepulcher_target_cooldowns[tid] = until;
        }
      }

      if (entry.contains("profile")) {
        const auto saved = entry.value("profile").toObject();
        AI::AIPlayerProfile profile;
        profile.strategy =
            AI::AIStrategyFactory::parse_strategy(saved.value("strategy").toString());
        profile.posture = AI::AIStrategyFactory::parse_posture(
            saved.value("posture").toString(), AI::AIPosture::Field);
        profile.runs_economy = saved.value("economy").toBool(true);
        profile.personality.aggression =
            static_cast<float>(saved.value("aggression").toDouble(0.5));
        profile.personality.defense =
            static_cast<float>(saved.value("defense").toDouble(0.5));
        profile.personality.harassment =
            static_cast<float>(saved.value("harassment").toDouble(0.5));
        profile.difficulty = saved.value("difficulty").toString();
        const QString doctrine_id = saved.value("doctrine").toString();
        if (!doctrine_id.isEmpty()) {
          profile.doctrine = AI::authored_doctrine(doctrine_id.toStdString());
        }
        ai.context.strategy_config = AI::AIStrategyFactory::create_config(profile);
      }
      break;
    }
  }
}

void AISystem::update(Engine::Core::World* world, float delta_time) {
  if (world == nullptr) {
    return;
  }
  auto& session = Game::Session::session_for(*world);
  if (session.log_follower() || session.rules().economy_only()) {
    return;
  }

  sync_new_ai_owners();

  m_alliance = &session.alliance();
  m_total_game_time += delta_time;
  ++m_update_count;

  m_command_filter.update(m_total_game_time);

  process_results(*world);
  answer_ally_requests(*world);
  answer_ally_calls(*world);
  read_appeal_answers(*world);
  withdraw_unpayable_pleas(*world);
  follow_up_appeals(*world);
  plead_with_allies(*world);
  appeal_for_military_aid(*world);

  for (auto& ai : m_ai_instances) {

    ai.update_timer += delta_time;
    const float effective_update_interval =
        m_update_interval *
        std::max(0.25F,
                 ai.context.strategy_config.difficulty.update_interval_multiplier);

    if (ai.update_timer < effective_update_interval) {
      continue;
    }

    if (ai.job_pending) {
      continue;
    }

    if (submit_decision_job(ai, *world, ai.update_timer)) {
      ai.update_timer = 0.0F;
    }
  }
}

void AISystem::answer_ally_requests(Engine::Core::World& world) {
  auto& session = Game::Session::session_for(world);
  auto& marketplace = session.marketplace();
  for (auto& ai : m_ai_instances) {
    const int giver = ai.context.player_id;
    auto stock = session.economy().get_all(giver);
    for (const auto& request : marketplace.ally_requests_for(giver)) {
      auto answer = AI::answer_ally_request(
          ai.context.strategy_config,
          stock,
          request,
          ai.context.barracks_under_threat,
          session.alliance().goodwill(giver, request.requester));
      stock.set(request.resource, stock.get(request.resource) - answer.granted);
      submit_effect(world, giver, answer);
    }
  }
}

void AISystem::answer_ally_calls(Engine::Core::World& world) {
  auto& board = Game::Session::session_for(world).alliance();
  for (auto& ai : m_ai_instances) {
    std::erase_if(ai.pledges, [this](const AI::AllyPledge& pledge) {
      return pledge.expires_at < m_total_game_time;
    });
    for (const auto& call : board.calls_for(ai.context.player_id)) {
      const int garrison = static_cast<int>(ai.context.garrison_unit_ids.size());
      const int in_wave = static_cast<int>(ai.context.wave.members.size());
      const AI::AllyCallStanding standing{
          .under_threat = ai.context.barracks_under_threat,
          .spare_units = call.kind == AllyCallKind::Attack
                             ? ai.context.combat_units - garrison
                             : ai.context.combat_units - garrison - in_wave};
      const auto verdict =
          AI::answer_ally_call(ai.context.strategy_config,
                               standing,
                               call.kind,
                               board.goodwill(ai.context.player_id, call.requester));
      if (verdict == AllyCallVerdict::Accepted) {
        std::erase_if(ai.pledges, [&call](const AI::AllyPledge& pledge) {
          return pledge.kind == call.kind;
        });
        ai.pledges.push_back({.kind = call.kind,
                              .requester = call.requester,
                              .target = call.target,
                              .pos_x = call.target_x,
                              .pos_z = call.target_z,
                              .expires_at = m_total_game_time + k_ally_pledge_seconds});
        if (call.kind == AllyCallKind::Attack) {
          remember_called_target(world, ai, call);
        }
      }
      submit_effect(world,
                    ai.context.player_id,
                    AllyCallAnswer{.call_id = call.call_id,
                                   .requester = call.requester,
                                   .ally = call.ally,
                                   .kind = call.kind,
                                   .target = call.target,
                                   .verdict = verdict});
    }
  }
}

void AISystem::remember_called_target(Engine::Core::World& world,
                                      AIInstance& ai,
                                      const AllyCallRequest& call) {
  const auto* unit = world.try_get<Engine::Core::UnitComponent>(call.target);
  if (unit == nullptr || unit->health <= 0) {
    return;
  }
  AI::ContactSnapshot contact;
  contact.id = call.target;
  contact.owner_id = unit->owner_id;
  contact.is_building = Game::Units::is_building_spawn(unit->spawn_type);
  contact.pos_x = call.target_x;
  contact.pos_z = call.target_z;
  contact.health = unit->health;
  contact.max_health = unit->max_health;
  contact.spawn_type = unit->spawn_type;
  ai.known_objectives[call.target] = contact;
}

namespace {

constexpr float k_plea_interval = 300.0F;
constexpr float k_plea_after_marketplace_built = 20.0F;
constexpr std::uint64_t k_marketplace_check_updates = 30;

} // namespace

void AISystem::plead_with_allies(Engine::Core::World& world) {
  constexpr float k_first_plea_at = 240.0F;
  constexpr float k_any_plea_interval = 120.0F;
  if (m_update_count % k_marketplace_check_updates == 0) {
    for (auto& ai : m_ai_instances) {
      notice_built_marketplaces(world, ai);
    }
  }
  if (m_total_game_time < k_first_plea_at) {
    return;
  }

  const bool human_may_hear =
      m_total_game_time - m_last_any_plea_at >= k_any_plea_interval;
  auto& session = Game::Session::session_for(world);
  const auto& owners = session.owners();
  for (auto& ai : m_ai_instances) {
    const int owner = ai.context.player_id;
    if (m_total_game_time - ai.last_plea_at < k_plea_interval ||
        ai.context.nation == nullptr || !ai.context.nation->has_economy ||
        ai.context.total_units == 0) {
      continue;
    }

    int giver = 0;
    int giver_without_marketplace = 0;
    std::optional<AI::AllyPleaNeed> need;
    int best_stock = -1;
    for (const int ally : owners.get_allies_of(owner)) {
      const bool human = owners.is_player(ally);
      if ((human && !human_may_hear) || (!human && !owners.is_ai(ally))) {
        continue;
      }
      const auto& ally_stock = session.economy().get_all(ally);
      const auto candidate =
          AI::pick_ally_plea(session.economy().get_all(owner), ally_stock);
      if (!candidate.has_value()) {
        continue;
      }
      if (human && !MarketplaceSystem::owner_has_marketplace(world, ally)) {
        if (giver_without_marketplace == 0) {
          giver_without_marketplace = ally;
        }
        continue;
      }
      const int stock = ally_stock.get(candidate->resource);
      if (stock > best_stock || (stock == best_stock && human)) {
        best_stock = stock;
        giver = ally;
        need = candidate;
      }
    }
    if (!need.has_value()) {
      if (giver_without_marketplace != 0 &&
          ask_for_marketplace(world, ai, giver_without_marketplace)) {
        ai.last_plea_at = m_total_game_time;
        m_last_any_plea_at = m_total_game_time;
        return;
      }
      continue;
    }
    ai.last_plea_at = m_total_game_time;
    if (!owners.is_player(giver)) {

      submit_effect(world,
                    owner,
                    Game::Command::AllyTribute{.ally_owner = giver,
                                               .resource = need->resource,
                                               .amount = need->amount,
                                               .request = true});
      continue;
    }
    auto& board = session.alliance();
    const auto appeal_id = next_appeal_id(board);
    submit_effect(world,
                  owner,
                  AllyAppeal{.appeal_id = appeal_id,
                             .from_ally = owner,
                             .to_owner = giver,
                             .kind = AllyAppealKind::Resources,
                             .resource = need->resource,
                             .amount = need->amount});
    ai.appeals.push_back({.appeal_id = appeal_id,
                          .to_owner = giver,
                          .kind = Game::Systems::AllyAppealKind::Resources,
                          .resource = need->resource,
                          .asked_at = m_total_game_time});
    m_last_any_plea_at = m_total_game_time;
    return;
  }
}

void AISystem::notice_built_marketplaces(Engine::Core::World& world,
                                         AIInstance& ai) const {
  const auto built = std::erase_if(ai.marketplace_asked, [&world](int human) {
    return MarketplaceSystem::owner_has_marketplace(world, human);
  });
  if (built == 0) {
    return;
  }
  ai.last_plea_at =
      std::min(ai.last_plea_at,
               m_total_game_time - k_plea_interval + k_plea_after_marketplace_built);
}

auto AISystem::ask_for_marketplace(Engine::Core::World& world,
                                   AIInstance& ai,
                                   int human) -> bool {
  if (std::find(ai.marketplace_asked.begin(), ai.marketplace_asked.end(), human) !=
      ai.marketplace_asked.end()) {
    return false;
  }
  const auto* nation = owner_nation(world, human);
  if (nation == nullptr || !nation->has_economy ||
      MarketplaceSystem::owner_is_raising_marketplace(world, human)) {
    return false;
  }
  const int owner = ai.context.player_id;
  const auto appeal_id = next_appeal_id(Game::Session::session_for(world).alliance());
  submit_effect(world,
                owner,
                AllyAppeal{.appeal_id = appeal_id,
                           .from_ally = owner,
                           .to_owner = human,
                           .kind = AllyAppealKind::BuildMarketplace});
  ai.appeals.push_back({.appeal_id = appeal_id,
                        .to_owner = human,
                        .kind = AllyAppealKind::BuildMarketplace,
                        .asked_at = m_total_game_time});
  ai.marketplace_asked.push_back(human);
  return true;
}

void AISystem::withdraw_unpayable_pleas(Engine::Core::World& world) {
  using Game::Systems::AllyAppealFollowUp;
  using Game::Systems::AllyAppealKind;
  for (auto& ai : m_ai_instances) {
    const int owner = ai.context.player_id;
    std::erase_if(ai.appeals, [&](const auto& appeal) {
      if (appeal.kind != AllyAppealKind::Resources || appeal.accepted ||
          MarketplaceSystem::owner_has_marketplace(world, appeal.to_owner)) {
        return false;
      }
      submit_effect(world,
                    owner,
                    Game::Command::AIAllyAppealReply{
                        .reply = {.appeal_id = appeal.appeal_id,
                                  .from_ally = owner,
                                  .to_owner = appeal.to_owner,
                                  .kind = appeal.kind,
                                  .follow_up = AllyAppealFollowUp::MarketplaceLost,
                                  .resource = appeal.resource}});
      std::erase(ai.marketplace_asked, appeal.to_owner);
      return true;
    });
  }
}

namespace {

constexpr float k_defend_appeal_interval = 90.0F;
constexpr float k_attack_appeal_interval = 150.0F;
constexpr int k_defend_appeal_min_threats = 2;
constexpr int k_attack_appeal_min_wave = 4;
constexpr float k_defend_aid_window = 75.0F;
constexpr float k_attack_aid_window = 150.0F;
constexpr float k_defend_aid_radius = 20.0F;
constexpr float k_attack_aid_radius = 25.0F;
constexpr int k_aid_min_soldiers = 1;

auto human_soldiers_near(
    Engine::Core::World& world, int owner, float x, float z, float radius) -> int {
  const float radius_sq = radius * radius;
  int count = 0;
  for (auto [entity_id, unit, transform] :
       world.view<Engine::Core::UnitComponent, Engine::Core::TransformComponent>()) {
    (void)entity_id;
    if (unit.owner_id != owner || unit.health <= 0 ||
        !Game::Units::is_troop_spawn(unit.spawn_type)) {
      continue;
    }
    const float dx = transform.position.x - x;
    const float dz = transform.position.z - z;
    if (dx * dx + dz * dz <= radius_sq) {
      ++count;
    }
  }
  return count;
}

} // namespace

auto AISystem::ally_goodwill(int ai_owner, int owner) const -> float {
  return m_alliance != nullptr ? m_alliance->goodwill(ai_owner, owner) : 0.0F;
}

auto AISystem::next_appeal_id(const AllianceBoard& board) -> std::uint32_t {
  m_latest_appeal_id = std::max(m_latest_appeal_id, board.last_appeal_id()) + 1;
  return m_latest_appeal_id;
}

void AISystem::appeal_for_military_aid(Engine::Core::World& world) {
  auto& session = Game::Session::session_for(world);
  const auto& owners = session.owners();
  auto& board = session.alliance();
  for (auto& ai : m_ai_instances) {
    const int owner = ai.context.player_id;
    std::vector<int> humans;
    std::vector<int> commanders;
    for (const int ally : owners.get_allies_of(owner)) {
      if (owners.is_player(ally)) {
        humans.push_back(ally);
      } else if (owners.is_ai(ally)) {
        commanders.push_back(ally);
      }
    }
    if ((humans.empty() && commanders.empty()) || ai.context.total_units == 0) {
      continue;
    }
    const auto has_open = [&ai](Game::Systems::AllyAppealKind kind) {
      return std::any_of(ai.appeals.begin(), ai.appeals.end(), [kind](const auto& a) {
        return a.kind == kind;
      });
    };

    struct Ask {
      Game::Systems::AllyAppealKind kind;
      Engine::Core::EntityID target;
      float x;
      float z;
    };
    std::optional<Ask> ask;
    if (ai.context.barracks_under_threat &&
        ai.context.nearby_threat_count >= k_defend_appeal_min_threats &&
        m_total_game_time - ai.last_defend_appeal_at >= k_defend_appeal_interval &&
        !has_open(Game::Systems::AllyAppealKind::Defend)) {
      ai.last_defend_appeal_at = m_total_game_time;
      ask = Ask{Game::Systems::AllyAppealKind::Defend,
                Engine::Core::NULL_ENTITY,
                ai.context.base_pos_x,
                ai.context.base_pos_z};
    } else if (const auto& wave = ai.context.wave;
               wave.committed && wave.target_id != 0 &&
               wave.committed_at > ai.appealed_wave_committed_at &&
               wave.initial_size >= k_attack_appeal_min_wave &&
               m_total_game_time - ai.last_attack_appeal_at >=
                   k_attack_appeal_interval &&
               !has_open(Game::Systems::AllyAppealKind::Attack)) {
      ai.appealed_wave_committed_at = wave.committed_at;
      ai.last_attack_appeal_at = m_total_game_time;
      ask = Ask{Game::Systems::AllyAppealKind::Attack,
                wave.target_id,
                wave.target_x,
                wave.target_z};
    }
    if (!ask.has_value()) {
      continue;
    }

    if (!commanders.empty()) {
      const auto* target_unit =
          ask->target != Engine::Core::NULL_ENTITY
              ? world.try_get<Engine::Core::UnitComponent>(ask->target)
              : nullptr;
      const int target_owner = target_unit != nullptr ? target_unit->owner_id : owner;
      submit_effect(
          world,
          owner,
          Game::Command::AIAllyCall{.kind = ask->kind == AllyAppealKind::Attack
                                                ? AllyCallKind::Attack
                                                : AllyCallKind::Defend,
                                    .target = ask->target,
                                    .target_owner = target_owner,
                                    .target_x = ask->x,
                                    .target_z = ask->z});
    }
    for (const int human : humans) {
      const auto appeal_id = next_appeal_id(board);
      submit_effect(world,
                    owner,
                    AllyAppeal{.appeal_id = appeal_id,
                               .from_ally = owner,
                               .to_owner = human,
                               .kind = ask->kind,
                               .target = ask->target,
                               .target_x = ask->x,
                               .target_z = ask->z});
      ai.appeals.push_back({.appeal_id = appeal_id,
                            .to_owner = human,
                            .kind = ask->kind,
                            .target_x = ask->x,
                            .target_z = ask->z,
                            .asked_at = m_total_game_time});
    }
  }
}

void AISystem::read_appeal_answers(Engine::Core::World& world) {
  using Game::Systems::AllyAppealFollowUp;
  using Game::Systems::AllyAppealKind;
  auto& board = Game::Session::session_for(world).alliance();
  for (auto& ai : m_ai_instances) {
    const int owner = ai.context.player_id;
    for (const auto& answer : board.appeal_answers_for(owner)) {
      auto open =
          std::find_if(ai.appeals.begin(), ai.appeals.end(), [&](const auto& a) {
            return a.appeal_id == answer.appeal_id;
          });
      if (open == ai.appeals.end()) {
        continue;
      }
      Game::Systems::AllyAppealReply reply{.appeal_id = answer.appeal_id,
                                           .from_ally = owner,
                                           .to_owner = answer.answerer,
                                           .kind = open->kind,
                                           .resource = open->resource};
      float goodwill_change = 0.0F;
      if (open->kind == AllyAppealKind::BuildMarketplace) {
        reply.follow_up = answer.accepted ? AllyAppealFollowUp::MarketplacePromised
                                          : AllyAppealFollowUp::MarketplaceDeclined;
        ai.appeals.erase(open);
      } else if (open->kind == AllyAppealKind::Resources) {
        if (answer.accepted && answer.given > 0) {
          reply.follow_up = AllyAppealFollowUp::Grateful;
          reply.amount = answer.given;
          goodwill_change = 0.1F + static_cast<float>(answer.given) / 1000.0F;
        } else {
          reply.follow_up = AllyAppealFollowUp::ManageWithout;
          goodwill_change =
              MarketplaceSystem::owner_has_marketplace(world, answer.answerer) ? -0.1F
                                                                               : 0.0F;
        }
        ai.appeals.erase(open);
      } else if (answer.accepted) {
        reply.follow_up = AllyAppealFollowUp::AwaitingAid;
        open->accepted = true;
        open->accepted_at = m_total_game_time;
      } else {
        reply.follow_up = open->kind == AllyAppealKind::Defend
                              ? AllyAppealFollowUp::HoldAlone
                              : AllyAppealFollowUp::MarchAlone;
        goodwill_change = open->kind == AllyAppealKind::Defend ? -0.1F : -0.05F;
        ai.appeals.erase(open);
      }
      submit_effect(world,
                    owner,
                    Game::Command::AIAllyAppealReply{.reply = reply,
                                                     .goodwill_change = goodwill_change,
                                                     .answers_player = true});
    }
  }
}

void AISystem::follow_up_appeals(Engine::Core::World& world) {
  using Game::Systems::AllyAppealFollowUp;
  using Game::Systems::AllyAppealKind;
  for (auto& ai : m_ai_instances) {
    const int owner = ai.context.player_id;
    std::erase_if(ai.appeals, [&](const auto& appeal) {
      Game::Systems::AllyAppealReply reply{.appeal_id = appeal.appeal_id,
                                           .from_ally = owner,
                                           .to_owner = appeal.to_owner,
                                           .kind = appeal.kind};
      if (!appeal.accepted) {
        if (m_total_game_time - appeal.asked_at <
            Game::Systems::k_ally_appeal_answer_seconds) {
          return false;
        }
        reply.follow_up = AllyAppealFollowUp::Withdrawn;
        submit_effect(
            world,
            owner,
            Game::Command::AIAllyAppealReply{
                .reply = reply,
                .goodwill_change =
                    appeal.kind == AllyAppealKind::BuildMarketplace ? 0.0F : -0.05F});
        return true;
      }
      const bool defend = appeal.kind == AllyAppealKind::Defend;
      if (human_soldiers_near(world,
                              appeal.to_owner,
                              appeal.target_x,
                              appeal.target_z,
                              defend ? k_defend_aid_radius : k_attack_aid_radius) >=
          k_aid_min_soldiers) {
        reply.follow_up = AllyAppealFollowUp::AidArrived;
        submit_effect(
            world,
            owner,
            Game::Command::AIAllyAppealReply{.reply = reply, .goodwill_change = 0.2F});
        return true;
      }
      if (m_total_game_time - appeal.accepted_at <
          (defend ? k_defend_aid_window : k_attack_aid_window)) {
        return false;
      }
      reply.follow_up = AllyAppealFollowUp::AidNeverCame;
      submit_effect(
          world,
          owner,
          Game::Command::AIAllyAppealReply{.reply = reply, .goodwill_change = -0.25F});
      return true;
    });
  }
}

void AISystem::process_results(Engine::Core::World& world) {

  for (auto& ai : m_ai_instances) {
    if (!ai.job_pending || m_update_count < ai.job_due_update) {
      continue;
    }

    const auto wait_started = std::chrono::steady_clock::now();
    ai.worker->wait_idle();
    const auto waited = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now() - wait_started);
    m_longest_decision_wait_us = std::max(m_longest_decision_wait_us,
                                          static_cast<std::uint64_t>(waited.count()));
    if (waited > m_decision_wait_budget) {
      ++m_decisions_over_wait_budget;
    }

    ai.job_pending = false;

    std::queue<AI::AIResult> results;
    ai.worker->drain_results(results);

    while (!results.empty()) {
      auto& result = results.front();

      const auto* nation = ai.context.nation;
      ai.context = result.context;
      ai.context.nation = nation;
      if (ai.pending_strategy_config.has_value()) {
        ai.context.strategy_config = *ai.pending_strategy_config;
        ai.pending_strategy_config.reset();
      }
      merge_building_attacks(ai, ai.context);
      ai.unmerged_building_attacks.clear();

      auto filtered_commands =
          m_command_filter.filter(result.commands, m_total_game_time);

      ++m_completed_decision_count;
      m_applied_command_count += filtered_commands.size();

      const auto report = Game::Systems::AI::AICommandApplier::apply(
          world, ai.context.player_id, filtered_commands);
      m_refused_command_count += report.refused_production;

      results.pop();
    }
  }
}

auto AISystem::plan_for(int player_id) const -> const AI::AIContext* {
  for (const auto& ai : m_ai_instances) {
    if (ai.context.player_id == player_id) {
      return &ai.context;
    }
  }
  return nullptr;
}

void AISystem::merge_building_attacks(const AIInstance& ai, AI::AIContext& context) {
  for (const auto& [building_id, time] : ai.unmerged_building_attacks) {
    auto& recorded = context.buildings_under_attack[building_id];
    recorded = std::max(recorded, time);
    context.last_local_threat_time = std::max(context.last_local_threat_time, time);
    if (building_id == context.primary_barracks) {
      context.barracks_under_threat = true;
    }
  }
}

void AISystem::on_building_attacked(const Engine::Core::BuildingAttackedEvent& event) {
  for (auto& ai : m_ai_instances) {
    if (ai.context.player_id == event.owner_id) {
      ai.unmerged_building_attacks[event.building_id] = m_total_game_time;
      break;
    }
  }
}

} // namespace Game::Systems
