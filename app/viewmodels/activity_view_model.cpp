#include "app/viewmodels/activity_view_model.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>
#include <vector>

#include "app/commander/commander_finale.h"
#include "app/core/client_context.h"
#include "app/core/player_feedback.h"
#include "app/economy/unit_profile.h"
#include "app/input/cursor_manager.h"
#include "app/input/input_command_handler.h"
#include "app/world/focus_target.h"
#include "app/world/unit_queries.h"
#include "app/world/visibility_coordinator.h"
#include "app/world/world_feedback_events.h"
#include "game/accessibility/motion_settings.h"
#include "game/core/component_combat.h"
#include "game/core/component_commander.h"
#include "game/core/component_core.h"
#include "game/core/component_structures.h"
#include "game/core/event_manager.h"
#include "game/core/world.h"
#include "game/map/render_visibility_rules.h"
#include "game/render_bridge/selection_controller.h"
#include "game/session/selection_service.h"
#include "game/session/session_context.h"
#include "game/systems/match_snapshot.h"
#include "game/systems/owner_registry.h"
#include "game/units/spawn_type.h"

namespace App::ViewModels {
namespace {

namespace Tactics = App::Core::Tactics;
using Tactics::Notice;
using Tactics::Signal;
constexpr float k_death_seconds = 1.45F;

auto activity_to_variant(const Game::Systems::UnitActivity& activity) -> QVariantMap {
  const auto kind = Game::Systems::activity_kind_id(activity.kind);
  const auto state = Game::Systems::activity_state_id(activity.state);
  QVariantMap result;
  result[QStringLiteral("activity")] =
      QString::fromUtf8(kind.data(), static_cast<int>(kind.size()));
  result[QStringLiteral("state")] =
      QString::fromUtf8(state.data(), static_cast<int>(state.size()));
  result[QStringLiteral("queued")] = activity.queued_orders;
  return result;
}

} // namespace

ActivityViewModel::ActivityViewModel(const App::Core::ClientContext& context,
                                     App::Core::ClientHost& host,
                                     QObject* parent)
    : QObject(parent)
    , m_context(context)
    , m_host(host) {
}

auto ActivityViewModel::unit(qulonglong unit_id) const -> QVariantMap {
  const auto frame_lock = m_host.lock_frame();
  return activity_to_variant(App::World::unit_activity(
      m_context.world, static_cast<Engine::Core::EntityID>(unit_id)));
}

auto ActivityViewModel::unit_profile(const QString& unit_type,
                                     const QString& nation_id) const -> QVariantMap {
  const auto frame_lock = m_host.lock_frame();
  return App::Economy::unit_profile(m_context.session->nations(), unit_type, nation_id);
}

auto ActivityViewModel::selection_summary() const -> QVariantMap {
  const auto frame_lock = m_host.lock_frame();
  QVariantMap summary;
  summary[QStringLiteral("activity")] = QStringLiteral("idle");
  summary[QStringLiteral("state")] = QStringLiteral("active");
  summary[QStringLiteral("count")] = 0;
  summary[QStringLiteral("total")] = 0;
  summary[QStringLiteral("mixed")] = false;
  if (m_context.world == nullptr || m_context.selection == nullptr) {
    return summary;
  }

  std::vector<Engine::Core::EntityID> selected;
  m_context.selection->get_selected_unit_ids(selected);
  if (selected.empty()) {
    return summary;
  }

  std::map<std::pair<QString, QString>, int> tally;
  for (const auto id : selected) {
    const auto entry =
        activity_to_variant(App::World::unit_activity(m_context.world, id));
    tally[{entry[QStringLiteral("activity")].toString(),
           entry[QStringLiteral("state")].toString()}] += 1;
  }

  auto best = tally.begin();
  for (auto it = tally.begin(); it != tally.end(); ++it) {
    if (it->second > best->second) {
      best = it;
    }
  }

  summary[QStringLiteral("activity")] = best->first.first;
  summary[QStringLiteral("state")] = best->first.second;
  summary[QStringLiteral("count")] = best->second;
  summary[QStringLiteral("total")] = static_cast<int>(selected.size());
  summary[QStringLiteral("mixed")] = tally.size() > 1;
  return summary;
}

void ActivityViewModel::begin_repair_order() {
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  auto* cursor = m_context.cursor;
  if (cursor == nullptr) {
    return;
  }
  m_host.set_cursor_mode(cursor->mode() == CursorMode::Repair ? CursorMode::Normal
                                                              : CursorMode::Repair);
}

void ActivityViewModel::begin_dismantle_order() {
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  auto* cursor = m_context.cursor;
  if (cursor == nullptr) {
    return;
  }
  m_host.set_cursor_mode(cursor->mode() == CursorMode::Dismantle
                             ? CursorMode::Normal
                             : CursorMode::Dismantle);
}

void ActivityViewModel::confirm_dismantle_at(qreal sx, qreal sy) {
  if (m_context.input == nullptr || m_context.active_camera == nullptr) {
    return;
  }
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  m_context.input->on_builder_dismantle_click(
      sx, sy, m_context.local_owner_id, *m_context.viewport);
}

void ActivityViewModel::confirm_repair_at(qreal sx, qreal sy) {
  if (m_context.input == nullptr || m_context.active_camera == nullptr) {
    return;
  }
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  m_context.input->on_builder_repair_click(
      sx, sy, m_context.local_owner_id, *m_context.viewport);
}

void ActivityViewModel::divide_selected_squads() {
  if (m_context.input == nullptr) {
    return;
  }
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  m_context.input->divide_selected_squads();
}

void ActivityViewModel::merge_selected_squads() {
  if (m_context.input == nullptr) {
    return;
  }
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  m_context.input->merge_selected_squads();
}

void ActivityViewModel::toggle_auto_gather(const QString& priority_product_type) {
  if (m_context.input == nullptr) {
    return;
  }
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  m_context.input->on_auto_gather_command(priority_product_type);
}

void ActivityViewModel::set_auto_gather(bool active,
                                        const QString& priority_product_type) {
  if (m_context.input == nullptr) {
    return;
  }
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  m_context.input->set_auto_gather(active, priority_product_type);
}

void ActivityViewModel::clear_inspect_target() {
  {
    const auto frame_lock = m_host.lock_frame();
    auto* world = m_context.world;
    if (world == nullptr) {
      return;
    }
    auto* selection_system = &Game::Session::session_for(*world).selection();
    if (selection_system == nullptr) {
      return;
    }
    if (selection_system->inspected_entity() == Engine::Core::NULL_ENTITY) {
      return;
    }
    selection_system->clear_inspected_entity();
  }
  emit inspect_target_cleared();
}

auto ActivityViewModel::pop_player_feedback_events() -> QVariantList {
  QVariantList out;
  if (m_context.feedback == nullptr) {
    return out;
  }

  const auto events = m_context.feedback->drain();
  out.reserve(static_cast<qsizetype>(events.size()));
  for (const auto& event : events) {
    out.append(App::Core::to_variant_map(event));
  }
  return out;
}

auto ActivityViewModel::pop_feedback_ticks() -> QVariantList {
  return App::Core::WorldFeedbackStore::to_variant(m_feedback.pop_ready());
}

void ActivityViewModel::record_hit(const Engine::Core::CombatHitEvent& event,
                                   App::Core::FeedbackStyle style) {
  auto* world = m_context.world;
  if (world == nullptr ||
      (m_context.level != nullptr && m_context.level->is_spectator_mode)) {
    return;
  }
  // Led in person, the player sees the numbers of his own fight only: they are drawn
  // over walls, and would point out every skirmish in the city.
  for (auto [id, commander] : world->view<const Engine::Core::CommanderComponent>()) {
    if (commander.fpv_controlled && id != event.attacker_id && id != event.target_id) {
      return;
    }
  }
  const auto* transform =
      world->try_get<Engine::Core::TransformComponent>(event.target_id);
  const auto* target_unit =
      world->try_get<Engine::Core::UnitComponent>(event.target_id);
  if (transform == nullptr || target_unit == nullptr) {
    return;
  }

  const int owner = m_context.local_owner_id;
  const bool fog_exempt = style == App::Core::FeedbackStyle::Struck;
  const bool target_visible = [&]() {
    if (fog_exempt || target_unit->owner_id == owner ||
        m_context.visibility == nullptr) {
      return true;
    }
    const auto snapshot = m_context.visibility->current_snapshot();
    if (snapshot == nullptr || !snapshot->initialized) {
      return true;
    }
    return Game::Map::should_render_non_local_unit(
        *snapshot, transform->position.x, transform->position.z);
  }();
  if (!target_visible) {
    return;
  }

  auto mapped = App::Core::combat_feedback_tick(*world, event, style);
  if (!mapped.has_value()) {
    return;
  }
  App::Core::WorldFeedbackTick hit = *mapped;
  const auto audience = m_context.audience();
  hit.incoming = audience.is_local(target_unit->owner_id);
  hit.outgoing = audience.is_local(event.attacker_owner_id);
  if (!audience.involves(event.attacker_owner_id, target_unit->owner_id)) {
    return;
  }

  if (auto* selection_system = &Game::Session::session_for(*world).selection()) {
    const auto& selected = selection_system->get_selected_units();
    hit.focused = selection_system->inspected_entity() == event.target_id ||
                  std::find(selected.begin(), selected.end(), event.target_id) !=
                      selected.end() ||
                  App::Core::primary_attack_target(world, selected) == event.target_id;
  }
  if (style == App::Core::FeedbackStyle::Tick && event.is_killing_blow &&
      world->has<Engine::Core::CommanderComponent>(event.target_id)) {
    if (!m_context.networked &&
        !Game::Accessibility::MotionSettings::reduced_motion()) {
      m_death_time_left = k_death_seconds;
    }
    m_notice =
        hit.incoming ? tr("Our commander has fallen") : tr("Enemy commander defeated");
    m_notice_left = 3.6F;
  }

  // A formation gets credit for actually landing a blow outside the front
  // arc. An arrow, a burn, or merely issuing an order does not earn one.
  if (style == App::Core::FeedbackStyle::Tick && hit.outgoing &&
      !event.target_is_structure && !event.over_time && event.damage > 0) {
    auto& strike = m_strikes[event.target_id];
    strike.hit = 3.0F;
    auto const* attack =
        world->try_get<Engine::Core::AttackComponent>(event.attacker_id);
    auto const* from =
        world->try_get<Engine::Core::TransformComponent>(event.attacker_id);
    if (attack && from && !event.on_shield &&
        (attack->melee_locked_on(event.target_id) || attack->attacks_in_melee())) {
      float const dx = from->position.x - transform->position.x;
      float const dz = from->position.z - transform->position.z;
      float const distance = std::hypot(dx, dz);
      if (distance > 0.1F && distance <= 7.0F &&
          Tactics::flank(Tactics::bearing(dx, dz), transform->rotation.y)) {
        strike.flank = 2.4F;
      }
    }
  }
  m_feedback.push(hit);
}

void ActivityViewModel::clear_feedback() {
  m_feedback.clear();
  m_strikes.clear();
  m_announcer = {};
  m_marks.clear();
  m_notice.clear();
  m_notice_left = m_sample_time = m_death_time_left = 0.0F;
}

auto ActivityViewModel::death_time_scale() const -> float {
  return m_death_time_left > 0.0F ? App::Core::CommanderFinale::fallen_time_scale(
                                        1.0F - m_death_time_left / k_death_seconds)
                                  : 1.0F;
}

auto ActivityViewModel::tactical_frame() const -> QVariantMap {
  const auto lock = m_host.try_lock_frame();
  if (!lock.owns_lock()) {
    return {{QStringLiteral("busy"), true}};
  }
  return {{QStringLiteral("marks"), m_marks}, {QStringLiteral("notice"), m_notice}};
}

auto ActivityViewModel::advance_tactics(float dt, bool commander_mode) -> Notice {
  using namespace Engine::Core;
  if (commander_mode) {
    // A view change must not replay old announcements or resume a slowed
    // world after the player has already fought elsewhere in person.
    m_marks.clear();
    m_strikes.clear();
    m_notice.clear();
    m_notice_left = m_sample_time = m_death_time_left = 0.0F;
    return {};
  }
  auto* world = m_context.world;
  if (!world || !m_context.session || dt <= 0.0F ||
      (m_context.level && m_context.level->is_spectator_mode)) {
    return {};
  }
  m_death_time_left = std::max(0.0F, m_death_time_left - dt);
  m_sample_time += dt;
  if (m_sample_time < 0.20F) {
    return {};
  }
  float const elapsed = std::exchange(m_sample_time, 0.0F);
  m_announcer.advance(elapsed);
  m_marks.clear();
  m_notice_left -= elapsed;
  if (m_notice_left <= 0.0F) {
    m_notice.clear();
  }
  for (auto& entry : m_strikes) {
    entry.second.hit -= elapsed;
    entry.second.flank -= elapsed;
  }
  std::erase_if(m_strikes, [](const auto& pair) { return pair.second.hit <= 0.0F; });

  int const local = m_context.local_owner_id;
  auto const snapshot =
      m_context.visibility ? m_context.visibility->current_snapshot() : nullptr;
  auto const visible = [&](const UnitComponent& unit, const TransformComponent& at) {
    return unit.health > 0 && Game::Units::is_combatant_spawn(unit.spawn_type) &&
           (unit.owner_id == local || (!snapshot || !snapshot->initialized ||
                                       Game::Map::should_render_non_local_unit(
                                           *snapshot, at.position.x, at.position.z)));
  };

  struct Engagement {
    std::vector<float> approaches;
    int opponent = -1;
  };
  std::map<EntityID, Engagement> contacts;
  // Follow actual melee locks. Counting every nearby enemy would include
  // neutral passers-by, bowmen and enemies behind walls in the same ring.
  for (auto [id, attack] : world->view<const AttackComponent>()) {
    if (!attack.in_melee_lock || attack.melee_lock_separation_time > 0.5F) {
      continue;
    }
    auto const target = attack.melee_lock_target_id;
    auto const* attacker = world->try_get<UnitComponent>(id);
    auto const* defender = world->try_get<UnitComponent>(target);
    auto const* from = world->try_get<TransformComponent>(id);
    auto const* to = world->try_get<TransformComponent>(target);
    const auto hidden = [&](EntityID member) {
      const auto* cover = world->try_get<ForestCoverComponent>(member);
      return cover && cover->hidden_from(local);
    };
    if (!attacker || !defender || !from || !to || hidden(id) || hidden(target) ||
        (attacker->owner_id != local && defender->owner_id != local) ||
        !m_context.session->owners().are_enemies(attacker->owner_id,
                                                 defender->owner_id) ||
        !visible(*attacker, *from) || !visible(*defender, *to)) {
      continue;
    }
    float const dx = from->position.x - to->position.x;
    float const dz = from->position.z - to->position.z;
    float const distance = std::hypot(dx, dz);
    if (distance <= 0.1F || distance > 7.0F) {
      continue;
    }
    auto& group = contacts[target];
    group.approaches.push_back(Tactics::bearing(dx, dz));
    group.opponent =
        defender->owner_id == local ? attacker->owner_id : defender->owner_id;
  }

  for (auto [id, unit] : world->view<const UnitComponent>()) {
    auto const* morale = world->try_get<MoraleComponent>(id);
    auto const contact = contacts.find(id);
    auto const strike = m_strikes.find(id);
    if ((!morale || (!morale->routing && !morale->wavering)) &&
        contact == contacts.end() && strike == m_strikes.end()) {
      continue;
    }
    auto const* at = world->try_get<TransformComponent>(id);
    bool const own = unit.owner_id == local;
    const auto* cover = world->try_get<ForestCoverComponent>(id);
    if (!at || !visible(unit, *at) || (!own && cover && cover->hidden_from(local)) ||
        (!own && !m_context.session->owners().are_enemies(local, unit.owner_id))) {
      continue;
    }
    auto const pressure = contact != contacts.end()
                              ? Tactics::pressure(contact->second.approaches)
                              : Tactics::Pressure::Front;
    Signal signal = Signal::None;
    QString caption;
    if (morale && morale->routing) {
      signal = own ? Signal::Routing : Signal::Routed;
      auto const* motion = world->try_get<MotionPresentationComponent>(id);
      caption = motion && motion->has_velocity ? tr("FLEEING") : tr("ROUTING");
    } else if (pressure == Tactics::Pressure::Surrounded) {
      signal = own ? Signal::Trapped : Signal::Encircled;
      caption = own ? tr("SURROUNDED") : tr("ENCIRCLED");
    } else if (own && pressure == Tactics::Pressure::Pincer) {
      signal = Signal::Closing;
      caption = tr("FLANKS AT RISK");
    } else if (!own && strike != m_strikes.end() && strike->second.flank > 0.0F) {
      signal = Signal::Flanked;
      caption = tr("FLANKED");
    } else if (morale && morale->wavering) {
      signal = Signal::Wavering;
      caption = tr("WAVERING");
    } else {
      continue;
    }
    if (own || strike != m_strikes.end() || signal == Signal::Encircled) {
      int const opponent =
          !own ? unit.owner_id
               : (contact == contacts.end() ? -1 : contact->second.opponent);
      m_announcer.observe(id, signal, opponent);
    }
    QVariantMap const mark{{QStringLiteral("x"), at->position.x},
                           {QStringLiteral("y"), at->position.y + 2.2F},
                           {QStringLiteral("z"), at->position.z},
                           {QStringLiteral("label"), caption},
                           {QStringLiteral("own"), own},
                           {QStringLiteral("routing"), morale && morale->routing}};
    if (own && signal >= Signal::Closing) {
      m_marks.prepend(mark);
    } else {
      m_marks.append(mark);
    }
  }

  auto const notice = m_announcer.finish();
  switch (notice.signal) {
  case Signal::Closing:
    m_notice = tr("Enemies on both sides. Pull back before the gap closes.");
    break;
  case Signal::Trapped:
    m_notice = tr("A formation is surrounded. Break through from outside.");
    break;
  case Signal::Routing:
    m_notice = tr("Our line is breaking. Rally the fleeing troops.");
    break;
  case Signal::Flanked:
    m_notice = tr("Flank attack landed");
    break;
  case Signal::Encircled:
    m_notice = tr("Enemy formation encircled");
    break;
  case Signal::Routed:
    m_notice = tr("Enemy formation routed");
    break;
  default:
    return {};
  }
  m_notice_left = 3.6F;
  return notice;
}

void ActivityViewModel::record_world_feedback(
    const Engine::Core::WorldFeedbackEvent& event) {
  auto* world = m_context.world;
  if (world == nullptr || event.amount == 0) {
    return;
  }
  if (!m_context.audience().is_local(event.owner_id)) {
    return;
  }
  if (m_context.level != nullptr && m_context.level->is_spectator_mode) {
    return;
  }

  auto mapped = App::Core::world_feedback_tick(*world, event);
  if (!mapped.has_value()) {
    return;
  }
  App::Core::WorldFeedbackTick tick = *mapped;

  if (auto* selection_system = &Game::Session::session_for(*world).selection();
      selection_system != nullptr && tick.anchor != Engine::Core::NULL_ENTITY) {
    const auto& selected = selection_system->get_selected_units();
    tick.focused =
        selection_system->inspected_entity() == tick.anchor ||
        std::find(selected.begin(), selected.end(), tick.anchor) != selected.end();
  }
  m_feedback.push(tick);
}

void ActivityViewModel::set_focus_targets(const QVariantMap& inspect,
                                          const QVariantMap& target) {
  if (m_inspect_target == inspect && m_selection_target == target) {
    return;
  }
  m_inspect_target = inspect;
  m_selection_target = target;
  emit focus_targets_changed();
}

void ActivityViewModel::set_great_foe(const QVariantMap& foe) {
  if (m_great_foe == foe) {
    return;
  }
  m_great_foe = foe;
  emit great_foe_changed();
}

void ActivityViewModel::set_attack_target_hint(const QVariantMap& hint) {
  if (m_attack_target_hint == hint) {
    return;
  }
  m_attack_target_hint = hint;
  emit attack_target_hint_changed();
}

void ActivityViewModel::set_interaction_target_hint(const QVariantMap& hint) {
  if (m_interaction_target_hint == hint) {
    return;
  }
  m_interaction_target_hint = hint;
  emit interaction_target_hint_changed();
}

} // namespace App::ViewModels
