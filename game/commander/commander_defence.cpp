#include "game/commander/commander_defence.h"

#include <QString>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <utility>

#include "game/audio/cue_ids.h"
#include "game/commander/commander_entity_access.h"
#include "game/commander/commander_heading.h"
#include "game/core/component.h"
#include "game/core/fighter_cue.h"
#include "game/systems/combat_actions/commander_defense_timeline.h"

namespace Game::Commander {

void CommanderDefence::advance_upkeep(Engine::Core::Entity& commander,
                                      bool guard_held,
                                      float dt) {
  if (auto* guard = commander.get_component<Engine::Core::CommanderGuardComponent>()) {
    guard->perfect_guard_remaining =
        std::max(0.0F, guard->perfect_guard_remaining - dt);
    if (!guard_held) {
      guard->rearm_requires_release = false;
    }
  }
}

void CommanderDefence::hold_for_rally(Engine::Core::Entity& commander, float dt) {
  m_guard_press_consumed = false;
  if (auto* guard = commander.get_component<Engine::Core::CommanderGuardComponent>()) {
    guard->active = false;
    guard->perfect_guard_remaining =
        std::max(0.0F, guard->perfect_guard_remaining - dt);
    guard->rearm_requires_release = false;
  }
  if (auto* rpg = commander.get_component<Engine::Core::RpgHealthComponent>()) {
    rpg->dodge_grace_remaining = 0.0F;
  }
}

void CommanderDefence::apply_guard(Engine::Core::Entity& commander,
                                   const GuardTickInput& input,
                                   CommanderLatencyProbe* probe) {
  using Guard = Engine::Core::CommanderGuardComponent;
  if (!input.guard_held) {
    m_guard_press_consumed = false;
    if (auto* guard = commander.get_component<Guard>()) {
      guard->active = false;
      guard->perfect_guard_remaining = 0.0F;
    }
    return;
  }
  auto* guard = Engine::Core::get_or_add_component<Guard>(&commander);
  if (guard == nullptr) {
    return;
  }
  auto const timing = body_allows_now(commander);
  // A counter gets its whole swing, even when guard stays held. Only a
  // fresh press can cancel a windup or earn another parry window.
  bool const counter =
      m_guard_press_consumed && !guard->active && !timing.accepts_attack;
  guard->active = !counter && timing.accepts_guard && !guard->rearm_requires_release &&
                  guard->guard_break_remaining <= 0.0F && !input.dodging &&
                  !input.airborne && !input.staggered;
  if (!guard->active) {
    guard->perfect_guard_remaining = 0.0F;
    return;
  }

  if (auto* stamina = commander.get_component<Engine::Core::StaminaComponent>()) {
    stamina->spend(Engine::Core::CombatStateComponent::k_stamina_cost_guard_per_second *
                   input.dt);
  }
  if (m_guard_press_consumed) {
    return;
  }
  m_guard_press_consumed = true;
  cancel_current_attack(commander);
  if (auto* queue =
          commander.get_component<Engine::Core::CombatIntentQueueComponent>()) {
    queue->clear();
  }
  guard->perfect_guard_remaining =
      Game::Systems::CombatActions::k_commander_guard_timeline.perfect_window_seconds;
  publish_cue(commander, Game::Audio::Cue::k_combat_guard_raise);
  if (probe != nullptr) {
    probe->note_guard_start();
    probe->note_pose_response();
  }
}

auto CommanderDefence::advance_dodge_grace(Engine::Core::Entity& commander,
                                           float dt) -> float {
  if (auto* rpg = commander.get_component<Engine::Core::RpgHealthComponent>()) {
    rpg->dodge_grace_remaining = std::max(0.0F, rpg->dodge_grace_remaining - dt);
    return rpg->dodge_grace_remaining;
  }
  return 0.0F;
}

auto CommanderDefence::observe_blow(Engine::Core::Entity& commander,
                                    Engine::Core::EntityID commander_id,
                                    const Engine::Core::TransformComponent& transform,
                                    Game::Core::PlayerFeedbackBus* bus) -> QVector3D {
  auto const* rpg = commander.get_component<Engine::Core::RpgHealthComponent>();
  if (rpg == nullptr) {
    return {};
  }
  auto const& blow = rpg->last_blow;
  bool const adopted = std::exchange(m_blows_adopted, true);
  if (std::exchange(m_blow_sequence_seen, blow.sequence) == blow.sequence || !adopted) {
    return {};
  }

  struct Response {
    std::optional<Game::Core::PlayerFeedbackType> feedback;
    const char* reason;
    float push;
  };
  using Game::Core::PlayerFeedbackType;
  // Indexed by RpgContactOutcome. A blow that hurt pushes the view by how much
  // of the commander it took, and a blow to the head harder still.
  float const hurt = std::clamp(0.35F + blow.severity * 6.0F, 0.35F, 1.0F) *
                     (blow.region == Engine::Core::BodyRegion::Head ? 1.25F : 1.0F);
  std::array<Response, Engine::Core::k_rpg_contact_outcome_count> const responses{{
      {std::nullopt, "", hurt},
      {PlayerFeedbackType::WeaponContact, "guard_block", 0.28F},
      {PlayerFeedbackType::PerfectGuard, "perfect_guard", 0.42F},
      {PlayerFeedbackType::DodgeSuccess, "iframe_reject", 0.0F},
      {PlayerFeedbackType::GuardBroken, "guard_break", 1.0F},
  }};
  auto const& response = responses[static_cast<std::size_t>(blow.outcome)];
  if (bus != nullptr && response.feedback.has_value()) {
    Game::Core::PlayerFeedbackEvent event;
    event.type = *response.feedback;
    event.entity = commander_id;
    event.has_world_position = true;
    event.world_position =
        QVector3D(transform.position.x, transform.position.y, transform.position.z);
    event.reason = QString::fromLatin1(response.reason);
    bus->publish(std::move(event));
  }
  float const from =
      (transform.rotation.y + blow.bearing_degrees) * k_degrees_to_radians;
  return QVector3D(std::sin(from), 0.0F, std::cos(from)) * -response.push;
}

} // namespace Game::Commander
