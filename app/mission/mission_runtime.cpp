#include "app/mission/mission_runtime.h"

#include <QVariant>

#include <algorithm>
#include <cmath>
#include <utility>

#include "app/viewmodels/mission_view_model.h"
#include "app/viewmodels/wave_view_model.h"
#include "app/world/minimap_manager.h"
#include "game/audio/audio_cues.h"
#include "game/core/component_gameplay.h"
#include "game/core/event_manager.h"
#include "game/core/world.h"
#include "game/mission/campaign_manager.h"
#include "game/mission/skirmish_setup.h"
#include "game/session/session_context.h"
#include "game/systems/player_feedback.h"
#include "game/systems/undead_awakening_system.h"
#include "game/systems/victory_service.h"
#include "game/units/spawn_type.h"
#include "game/util/asset_text.h"

namespace App::Mission {

namespace {

constexpr float k_stage_poll_seconds = 0.25F;
constexpr float k_field_poll_seconds = 0.1F;
constexpr float k_announcement_spacing_seconds = 4.5F;

auto treasury_anchor(Engine::Core::World& world,
                     int owner_id) -> Engine::Core::EntityID {
  for (auto [id, building, unit] :
       world.view<Engine::Core::BuildingComponent, Engine::Core::UnitComponent>()) {
    (void)building;
    if (unit.owner_id == owner_id &&
        unit.spawn_type == Game::Units::SpawnType::Barracks && unit.health > 0 &&
        !world.has<Engine::Core::PendingRemovalComponent>(id)) {
      return id;
    }
  }
  return Engine::Core::NULL_ENTITY;
}

auto has_minimap(const MissionBinding& binding) -> bool {
  return binding.minimap != nullptr && binding.minimap->has_minimap();
}

} // namespace

MissionRuntime::MissionRuntime(App::ViewModels::MissionViewModel* mission_view_model,
                               App::ViewModels::WaveViewModel* wave_view_model,
                               Announce announce)
    : m_mission_view_model(mission_view_model)
    , m_wave_view_model(wave_view_model)
    , m_announce(std::move(announce))
    , m_setup(std::make_unique<Game::Mission::MissionSetupCoordinator>()) {
}

auto MissionRuntime::resolve_difficulty(const CampaignManager* campaign,
                                        const QVariantList& player_configs)
    -> Game::Mission::MatchDifficulty {
  if (campaign != nullptr && campaign->current_mission_context().has_mission()) {
    Game::Mission::MatchDifficulty difficulty;
    difficulty.set_baseline(campaign->current_mission_context().difficulty);
    return difficulty;
  }

  return Game::Mission::skirmish_difficulty(player_configs);
}

void MissionRuntime::reset() {
  m_waves.reset();
  m_stages.clear();
  m_stage_poll_accumulator = 0.0F;
  m_field_poll_accumulator = 0.0F;
  m_pending_announcements.clear();
  m_announcement_cooldown = 0.0F;
  if (m_wave_view_model != nullptr) {
    m_wave_view_model->clear();
  }
  if (m_mission_view_model != nullptr) {
    m_mission_view_model->clear();
  }
}

auto MissionRuntime::wave_binding(const MissionBinding& binding)
    -> Game::Mission::MissionWaveBinding {
  return {.world = binding.world,
          .level = binding.level,
          .campaign = binding.campaign,
          .victory_service = binding.victory_service,
          .local_owner_id = binding.local_owner_id,
          .terrain = binding.session ? &binding.session->terrain() : nullptr};
}

auto MissionRuntime::stage_facts() -> Game::Mission::StageWorldFacts {
  return {.elapsed_seconds = m_waves.elapsed(),
          .cleared_wave_count = m_waves.director().cleared_wave_count()};
}

auto MissionRuntime::bind_setup(const MissionBinding& binding, int& selected_player_id)
    -> std::optional<Game::Mission::MissionSetupEffects> {
  if (binding.world == nullptr || binding.campaign == nullptr) {
    return std::nullopt;
  }

  std::vector<Game::Mission::PendingMissionWave> waves;
  auto effects = m_setup->apply_mission_setup({*binding.world,
                                               *binding.campaign,
                                               *binding.level,
                                               selected_player_id,
                                               binding.local_owner_id,
                                               waves,
                                               &m_difficulty});
  std::vector<Game::Mission::PendingMissionEvent> events;
  if (binding.campaign->current_mission_definition().has_value()) {
    events = Game::Mission::build_pending_mission_events(
        *binding.campaign->current_mission_definition());
  }
  m_waves.bind_after_setup(wave_binding(binding), std::move(waves), std::move(events));
  return effects;
}

void MissionRuntime::apply_skirmish_commander_setup(
    const MissionBinding& binding, const QVariantList& player_configs) {
  if (binding.world == nullptr) {
    return;
  }

  const auto effects = m_setup->apply_skirmish_commander_setup(
      {*binding.world, binding.campaign, *binding.level, binding.local_owner_id},
      player_configs);
  for (const auto& announcement : effects.mission_announcements) {
    queue_announcement(announcement);
  }
}

void MissionRuntime::configure_stages(const MissionBinding& binding) {
  m_stages.clear();
  m_stage_poll_accumulator = 0.0F;

  if (binding.campaign == nullptr ||
      !binding.campaign->current_mission_definition().has_value()) {
    publish_stages(binding);
    return;
  }

  const auto& mission = *binding.campaign->current_mission_definition();
  m_stages.configure(mission,
                     binding.local_owner_id,
                     Game::Mission::make_mission_position_to_world(*binding.level));

  if (binding.session != nullptr && m_stages.has_stages()) {
    m_stages.update(*binding.session, stage_facts());
  }
  publish_stages(binding);
}

void MissionRuntime::restore_stages(const MissionBinding& binding,
                                    const QJsonObject& stage_state) {
  m_stages.restore(stage_state);
  publish_stages(binding);
}

void MissionRuntime::restore_waves(const MissionBinding& binding,
                                   const QJsonObject& wave_state) {
  m_waves.restore(wave_binding(binding), wave_state);
}

auto MissionRuntime::advance_waves(const MissionBinding& binding,
                                   float dt,
                                   bool tutorial_holds_clock,
                                   const std::function<void()>& on_reward_granted)
    -> WaveFrameResult {
  WaveFrameResult result;
  const auto effects = m_waves.advance(wave_binding(binding), dt, tutorial_holds_clock);

  for (const auto& announcement : effects.announcements) {
    queue_announcement(announcement);
  }
  for (const auto& beat : effects.incoming_waves) {
    Engine::Core::EventManager::instance().publish(
        Engine::Core::MissionWaveIncomingEvent(
            beat.owner_id, beat.phase_index, beat.phase_count, beat.final_wave));
  }
  for (const auto& beat : effects.cleared_waves) {
    Engine::Core::EventManager::instance().publish(
        Engine::Core::MissionWaveClearedEvent(
            beat.owner_id, beat.phase_index, beat.phase_count, beat.final_wave));
  }
  for (const auto& cue : effects.audio_cues) {
    Game::Audio::play_cue(cue.toStdString());
  }
  if (effects.reward_granted) {
    Game::Systems::grant_resources(
        binding.local_owner_id,
        treasury_anchor(*binding.world, binding.local_owner_id),
        effects.reward);
    result.reward_granted = true;
    on_reward_granted();
  }
  pay_side_task(binding, effects.errand.gold + effects.haunting.gold);
  if (effects.wave_status_changed) {
    publish_wave_status(binding);
  }
  m_field_poll_accumulator += dt;
  if (m_field_poll_accumulator >= k_field_poll_seconds) {
    m_field_poll_accumulator = 0.0F;
    publish_convoy(binding);
    publish_errands();
  }
  result.owner_info_changed = effects.owner_info_changed;
  return result;
}

void MissionRuntime::advance_stages(const MissionBinding& binding, float dt) {
  const bool watch_active =
      m_mission_view_model != nullptr && m_mission_view_model->outposts_limit() > 0;
  if ((!m_stages.has_stages() && !watch_active) || binding.session == nullptr) {
    return;
  }

  m_stage_poll_accumulator += dt;
  if (m_stage_poll_accumulator < k_stage_poll_seconds) {
    return;
  }
  m_stage_poll_accumulator = 0.0F;

  if (m_stages.has_stages() && m_stages.update(*binding.session, stage_facts())) {
    publish_stages(binding);
  } else if (watch_active) {
    publish_watch(binding);
  }
}

void MissionRuntime::publish_deadline(const MissionBinding& binding) {
  if (m_mission_view_model == nullptr) {
    return;
  }
  const float remaining = binding.victory_service != nullptr
                              ? binding.victory_service->seconds_until_deadline()
                              : -1.0F;
  m_mission_view_model->set_seconds_until_deadline(
      remaining < 0.0F ? -1.0 : std::floor(static_cast<double>(remaining)));
  const auto overrun = binding.victory_service != nullptr
                           ? binding.victory_service->overrun_status()
                           : Game::Systems::VictoryService::OverrunStatus{};
  m_mission_view_model->set_overrun(overrun.lost, overrun.limit);
}

void MissionRuntime::publish_optional_objectives(const MissionBinding& binding) {
  QVariantList optional;
  if (binding.victory_service != nullptr) {
    for (const auto& objective : binding.victory_service->optional_objectives()) {
      QVariantMap entry;
      entry["index"] = objective.source_index;
      entry["detail"] = objective.detail;
      entry["progress"] = objective.progress;
      entry["required"] = objective.required;
      entry["fraction"] = objective.fraction;
      entry["complete"] = objective.complete;
      optional.append(entry);
    }
  }
  m_mission_view_model->set_optional(optional);
}

void MissionRuntime::publish_stages(const MissionBinding& binding) {
  if (m_mission_view_model == nullptr) {
    return;
  }
  publish_optional_objectives(binding);
  if (binding.victory_service != nullptr &&
      binding.victory_service->overrun_status().limit > 0) {
    publish_watch(binding);
  }
  if (!m_stages.has_stages()) {
    publish_victory_objectives(binding);
    return;
  }

  const bool minimap_ready = has_minimap(binding);

  QVariantList stages;
  int index = 0;
  for (const auto& status : m_stages.stages()) {
    QVariantMap entry;
    entry["id"] = status.id;
    entry["index"] = index;
    entry["type"] = status.type;
    entry["title"] = Game::Util::tr_asset(Game::Util::k_missions_context, status.title);
    entry["description"] =
        Game::Util::tr_asset(Game::Util::k_missions_context, status.description);
    entry["hint"] = Game::Util::tr_asset(Game::Util::k_missions_context, status.hint);
    entry["detail"] = status.detail;
    entry["compact_detail"] = status.compact_detail;
    entry["fraction"] = status.fraction >= 0.0 ? status.fraction
                                               : static_cast<double>(status.progress) /
                                                     std::max(1, status.required);
    entry["progress"] = status.progress;
    entry["required"] = status.required;
    entry["complete"] = status.complete;
    entry["active"] = index == m_stages.active_index();
    entry["has_target"] = status.has_target;
    entry["target_structure_present"] = status.target_structure_present;
    entry["target_structure_is_local"] = status.target_structure_is_local;
    if (status.has_target) {
      entry["world_x"] = status.target.x();
      entry["world_z"] = status.target.z();
      if (minimap_ready) {
        float nx = 0.0F;
        float ny = 0.0F;
        (void)binding.minimap->world_to_normalized(
            status.target.x(), status.target.z(), nx, ny);
        entry["nx"] = std::clamp(nx, 0.0F, 1.0F);
        entry["ny"] = std::clamp(ny, 0.0F, 1.0F);
      }
    }
    stages.append(entry);
    ++index;
  }

  m_mission_view_model->set_stages(stages);
}

void MissionRuntime::publish_victory_objectives(const MissionBinding& binding) {
  if (binding.victory_service == nullptr) {
    m_mission_view_model->clear();
    return;
  }

  const auto objectives = binding.victory_service->objectives();
  // An objective that names an undead zone is at that zone's shrine, so the
  // minimap and the compass can point the way to it.
  std::vector<Game::Systems::UndeadAwakeningSystem::ShrineMarker> shrines;
  if (binding.world != nullptr) {
    if (auto* undead =
            binding.world->get_system<Game::Systems::UndeadAwakeningSystem>()) {
      shrines = undead->shrine_markers();
    }
  }
  const bool minimap_ready = has_minimap(binding);
  QVariantList stages;
  int index = 0;
  for (const auto& objective : objectives) {
    if (objective.description.isEmpty()) {
      ++index;
      continue;
    }
    QVariantMap entry;
    entry["id"] = objective.id;
    entry["index"] = index;
    entry["type"] = QStringLiteral("victory_condition");
    entry["title"] =
        Game::Util::tr_asset(Game::Util::k_missions_context, objective.description);
    entry["description"] = entry["title"];
    entry["hint"] = QString();
    entry["detail"] = objective.detail;
    entry["compact_detail"] = objective.compact_detail;
    entry["fraction"] = objective.fraction;
    entry["progress"] = objective.progress;
    entry["required"] = objective.required;
    entry["complete"] = objective.complete;
    entry["has_target"] = false;
    entry["target_structure_present"] = false;
    entry["target_structure_is_local"] = false;
    const auto shrine = std::ranges::find_if(shrines, [&objective](const auto& marker) {
      return marker.zone_id == objective.id;
    });
    if (shrine != shrines.end()) {
      const float world_x = shrine->world_position.x();
      const float world_z = shrine->world_position.z();
      entry["has_target"] = true;
      entry["world_x"] = world_x;
      entry["world_z"] = world_z;
      float nx = 0.0F;
      float ny = 0.0F;
      if (minimap_ready &&
          binding.minimap->world_to_normalized(world_x, world_z, nx, ny)) {
        entry["nx"] = std::clamp(nx, 0.0F, 1.0F);
        entry["ny"] = std::clamp(ny, 0.0F, 1.0F);
      }
    }
    stages.append(entry);
    ++index;
  }

  if (stages.isEmpty()) {
    m_mission_view_model->clear();
    return;
  }

  m_mission_view_model->set_stages(stages, true);
}

void MissionRuntime::publish_wave_status(const MissionBinding& binding) {
  publish_convoy(binding);
  if (m_wave_view_model == nullptr) {
    return;
  }

  QVariantMap status = m_waves.status();
  QVariantList alerts = status.value("alerts").toList();
  if (!alerts.isEmpty() && has_minimap(binding)) {
    QVariantList normalized;
    for (const auto& value : alerts) {
      QVariantMap alert = value.toMap();
      float nx = 0.0F;
      float ny = 0.0F;
      (void)binding.minimap->world_to_normalized(
          alert.value("x").toFloat(), alert.value("z").toFloat(), nx, ny);
      alert["nx"] = std::clamp(nx, 0.0F, 1.0F);
      alert["ny"] = std::clamp(ny, 0.0F, 1.0F);
      normalized.append(alert);
    }
    status["alerts"] = normalized;
  }

  m_wave_view_model->set_status(status);
}

void MissionRuntime::publish_convoy(const MissionBinding& binding) {
  if (m_mission_view_model == nullptr || !m_waves.has_convoy()) {
    return;
  }
  auto status = m_waves.convoy_status();
  if (binding.campaign != nullptr &&
      binding.campaign->current_mission_definition().has_value()) {
    const auto& mission = *binding.campaign->current_mission_definition();
    for (const auto& goal : mission.victory_conditions) {
      if (goal.type == QStringLiteral("escort_convoy")) {
        status.insert("required", goal.min_count.value_or(1));
        break;
      }
    }
  }
  if (has_minimap(binding)) {
    QVariantList pins;
    const auto add_pin = [&](float x, float z, const QString& title, bool checkpoint) {
      float nx = 0.0F;
      float ny = 0.0F;
      if (binding.minimap->world_to_normalized(x, z, nx, ny)) {
        pins.append(QVariantMap{{"nx", std::clamp(nx, 0.0F, 1.0F)},
                                {"ny", std::clamp(ny, 0.0F, 1.0F)},
                                {"title", title},
                                {"active", checkpoint},
                                {"wagon", !checkpoint}});
      }
    };
    const auto wagons = status.value("wagons").toList();
    for (const auto& value : wagons) {
      const auto wagon = value.toMap();
      if (wagon.contains("world_x")) {
        add_pin(wagon.value("world_x").toFloat(),
                wagon.value("world_z").toFloat(),
                wagon.value("name").toString(),
                false);
      }
    }
    add_pin(status.value("target_x").toFloat(),
            status.value("target_z").toFloat(),
            status.value("destination").toString(),
            true);
    status.insert("pins", pins);
  }
  m_mission_view_model->set_convoy(status);
}

void MissionRuntime::publish_errands() {
  if (m_mission_view_model != nullptr) {
    m_mission_view_model->set_errands(m_waves.side_tasks());
  }
}

void MissionRuntime::pay_side_task(const MissionBinding& binding, int gold) {
  if (gold > 0) {
    Game::Systems::ResourceAmounts purse;
    purse.set(Game::Systems::ResourceType::Gold, gold);
    Game::Systems::grant_resources(
        binding.local_owner_id,
        treasury_anchor(*binding.world, binding.local_owner_id),
        purse);
  }
}

void MissionRuntime::queue_announcement(const QString& text, bool headline) {
  if (text.isEmpty()) {
    return;
  }
  // Watch notices expire against the mission clock in the HUD. A second
  // queue here would give old waves a fresh lifetime when finally delivered.
  if (m_mission_view_model != nullptr && m_mission_view_model->outposts_limit() > 0) {
    m_announce(text, headline);
    return;
  }
  if (headline ||
      (m_announcement_cooldown <= 0.0F && m_pending_announcements.isEmpty())) {
    m_announcement_cooldown = k_announcement_spacing_seconds;
    m_announce(text, headline);
    return;
  }
  if (m_pending_announcements.contains(text)) {
    return;
  }
  m_pending_announcements.append(text);
}

void MissionRuntime::flush_announcements(float dt) {
  m_announcement_cooldown =
      std::max(0.0F, m_announcement_cooldown - std::max(dt, 0.0F));
  if (m_announcement_cooldown > 0.0F || m_pending_announcements.isEmpty()) {
    return;
  }
  const QString text = m_pending_announcements.takeFirst();
  m_announcement_cooldown = k_announcement_spacing_seconds;
  m_announce(text, false);
}

} // namespace App::Mission
