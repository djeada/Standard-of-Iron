#include <QQuickWindow>

#include <cmath>
#include <optional>
#include <vector>

#include "app/commander/commander_battle_orders.h"
#include "app/core/client_context.h"
#include "app/viewmodels/commander_view_model.h"
#include "game/command/command.h"
#include "game/command/command_queue.h"
#include "game/commander/commander_heading.h"
#include "game/commander/wagon_hail.h"
#include "game/core/component_combat.h"
#include "game/core/component_commander.h"
#include "game/core/component_gameplay.h"
#include "game/core/world.h"
#include "game/session/selection_service.h"
#include "game/session/session_context.h"
#include "game/systems/combat_system/target_rules.h"
#include "game/systems/rpg_combat_system/rpg_bow_aim.h"
#include "game/systems/rpg_combat_system/rpg_targeting.h"

namespace App::ViewModels {
namespace {

auto selected_commander(Engine::Core::World& world,
                        int owner) -> Engine::Core::Entity* {
  const auto& selection = Game::Session::session_for(world).selection();
  for (const auto id : selection.get_selected_units()) {
    const auto* unit = world.try_get<Engine::Core::UnitComponent>(id);
    if (unit != nullptr && unit->owner_id == owner && unit->health > 0 &&
        world.try_get<Engine::Core::CommanderComponent>(id) != nullptr) {
      return world.get_entity(id);
    }
  }
  return nullptr;
}

auto nearest_enemy(Engine::Core::World& world,
                   Engine::Core::EntityID commander,
                   int owner,
                   float max_range,
                   bool commanders_only) -> std::optional<QVector3D> {
  const auto* transform = world.try_get<Engine::Core::TransformComponent>(commander);
  if (transform == nullptr) {
    return std::nullopt;
  }

  std::vector<Engine::Core::EntityID> nearby;
  world.spatial_index().refresh(world);
  world.spatial_index().for_each_in_radius(
      transform->position.x,
      transform->position.z,
      max_range + Game::Systems::RpgCombat::k_formation_reach,
      [&nearby, commander](const Engine::Core::WorldSpatialIndex::Entry& entry) {
        if (entry.id != commander) {
          nearby.push_back(entry.id);
        }
      });

  auto& owners = Game::Session::session_for(world).owners();
  float best_sq = max_range * max_range;
  std::optional<QVector3D> best;
  for (Engine::Core::EntityID const candidate_id : nearby) {
    auto* candidate = world.get_entity(candidate_id);
    if (candidate == nullptr ||
        (commanders_only &&
         world.try_get<Engine::Core::CommanderComponent>(candidate_id) == nullptr)) {
      continue;
    }
    if (Game::Systems::Combat::evaluate_target(
            owners,
            owner,
            candidate,
            {.intent = Game::Systems::Combat::EngagementIntent::AutoAcquired,
             .allow_buildings = false}) != Game::Systems::Combat::TargetRefusal::None) {
      continue;
    }
    for (auto const& soldier :
         Game::Systems::RpgCombat::live_soldier_targets(*candidate)) {
      const float dx = soldier.position.x() - transform->position.x;
      const float dz = soldier.position.z() - transform->position.z;
      const float distance_sq = (dx * dx) + (dz * dz);
      if (distance_sq < best_sq) {
        best_sq = distance_sq;
        best = soldier.position;
      }
    }
  }
  return best;
}

auto holding_bow(const Engine::Core::Entity& commander) -> bool {
  const auto* aim = commander.get_component<Engine::Core::RpgCommanderAimComponent>();
  const auto stance = aim && aim->stance_resolved
                          ? aim->stance
                          : Game::Systems::RpgCombat::default_weapon_stance(commander);
  return stance == Engine::Core::FpvWeaponStance::Bow;
}

} // namespace

// Releases must still reach the controller when a panel owns the keyboard.
// Movement and abilities require direct control, but only movement is blocked
// while choosing equipment.
template <typename Apply>
void CommanderViewModel::dispatch_input(InputPolicy policy, Apply apply) {
  const auto frame_lock = m_host.lock_frame();
  if (ignores_player_input()) {
    return;
  }
  if ((policy == InputPolicy::Press || policy == InputPolicy::Movement) &&
      equipment_bag_open()) {
    return;
  }
  if (!active() &&
      (policy == InputPolicy::Movement || policy == InputPolicy::Ability)) {
    return;
  }
  apply(m_control);
}

void CommanderViewModel::key_down(int key, int) {
  dispatch_input(InputPolicy::Press, [key](auto& control) { control.key_down(key); });
}

void CommanderViewModel::key_up(int key, int) {
  dispatch_input(InputPolicy::Release, [key](auto& control) { control.key_up(key); });
}

void CommanderViewModel::release_held_actions() {
  (void)queue_action(Game::Command::CommanderAction::ReleaseInput);
  m_control.release_all_input();
}

void CommanderViewModel::release_input() {
  const auto frame_lock = m_host.lock_frame();
  if (!ignores_player_input()) {
    release_held_actions();
  }
}

void CommanderViewModel::primary_action_down() {
  dispatch_input(InputPolicy::Press,
                 [](auto& control) { control.primary_action_down(); });
}

void CommanderViewModel::primary_action_up() {
  dispatch_input(InputPolicy::Release,
                 [](auto& control) { control.primary_action_up(); });
}

void CommanderViewModel::heavy_action() {
  dispatch_input(InputPolicy::Press,
                 [](auto& control) { control.request_heavy_action(); });
}

void CommanderViewModel::secondary_action_down() {
  dispatch_input(InputPolicy::Press,
                 [](auto& control) { control.secondary_action_down(); });
}

void CommanderViewModel::secondary_action_up() {
  dispatch_input(InputPolicy::Release,
                 [](auto& control) { control.secondary_action_up(); });
}

void CommanderViewModel::mouse_move(qreal dx, qreal dy) {
  dispatch_input(InputPolicy::Press,
                 [=](auto& control) { control.mouse_move(dx, dy); });
}

void CommanderViewModel::mouse_look_at(qreal sx,
                                       qreal sy,
                                       qreal center_sx,
                                       qreal center_sy) {
  dispatch_input(InputPolicy::Press, [&](auto& control) {
    control.mouse_look_at(sx, sy, center_sx, center_sy, m_context.window);
  });
}

void CommanderViewModel::aim_view_at_world(float x, float z) {
  const auto frame_lock = m_host.lock_frame();
  if (ignores_player_input() || !active() || m_context.world == nullptr) {
    return;
  }
  auto const* transform = m_context.world->try_get<Engine::Core::TransformComponent>(
      m_controlled_commander_id);
  if (transform == nullptr) {
    return;
  }
  const float dx = x - transform->position.x;
  const float dz = z - transform->position.z;
  if ((dx * dx) + (dz * dz) < 1.0e-4F) {
    return;
  }
  m_control.set_view_yaw(std::atan2(dx, dz) * Game::Commander::k_radians_to_degrees);
}

auto CommanderViewModel::aim_view_at_nearest_enemy(float max_range,
                                                   bool commanders_only) -> bool {
  const auto frame_lock = m_host.lock_frame();
  if (ignores_player_input() || !active() || m_context.world == nullptr) {
    return false;
  }
  const auto best = nearest_enemy(*m_context.world,
                                  m_controlled_commander_id,
                                  m_context.local_owner_id,
                                  max_range,
                                  commanders_only);
  if (!best.has_value()) {
    return false;
  }
  aim_view_at_world(best->x(), best->z());
  return true;
}

void CommanderViewModel::center_mouse(qreal center_sx, qreal center_sy) {
  const auto frame_lock = m_host.lock_frame();
  if (ignores_player_input()) {
    return;
  }
  m_pointer_center = QPointF(center_sx, center_sy);
  if (m_control.pointer_captured()) {
    m_control.center_mouse(center_sx, center_sy, m_context.window);
  } else {
    reconcile_pointer();
  }
}

void CommanderViewModel::release_pointer() {
  const auto frame_lock = m_host.lock_frame();
  m_pointer_center.reset();
  m_control.release_pointer();
}

void CommanderViewModel::trigger_aura() {
  const auto frame_lock = m_host.lock_frame();
  if (ignores_player_input()) {
    return;
  }
  auto* world = m_context.world;
  if (world == nullptr) {
    return;
  }
  const int owner = m_context.local_owner_id;

  auto* commander_entity =
      active() ? controlled_commander_entity() : selected_commander(*world, owner);
  if (commander_entity == nullptr) {
    return;
  }
  if (active()) {
    auto const* commander_data =
        world->try_get<Engine::Core::CommanderComponent>(commander_entity->get_id());
    if (commander_data == nullptr || !commander_data->can_activate_aura_ability()) {
      m_control.note_refusal("commander.ability_aura");
      return;
    }
  }
  Game::Command::submit(*world,
                        Game::Command::Source::LocalPlayer,
                        owner,
                        Game::Command::UseCommanderAbility{
                            .commander = commander_entity->get_id(),
                            .ability = Game::Command::CommanderAbility::Aura});
}

void CommanderViewModel::trigger_rally() {
  const auto frame_lock = m_host.lock_frame();
  if (ignores_player_input() || !active()) {
    return;
  }
  auto* commander = controlled_commander_entity();
  if (commander == nullptr ||
      !App::Core::RallyPlacement::rally_at_feet(
          *m_context.world, *commander, m_context.local_owner_id)) {
    m_control.note_refusal("commander.rally");
    return;
  }
  (void)queue_action(Game::Command::CommanderAction::ReleaseForRally);
  release_for_rally();
}

void CommanderViewModel::dodge() {
  dispatch_input(InputPolicy::Movement, [](auto& control) { control.request_dodge(); });
}

void CommanderViewModel::jump() {
  dispatch_input(InputPolicy::Movement, [](auto& control) { control.request_jump(); });
}

// A logged action is applied by the simulation. Preview worlds without a
// command log use the same local controller immediately.
template <typename Apply>
void CommanderViewModel::dispatch_view_action(Game::Command::CommanderAction action,
                                              Apply apply) {
  const auto frame_lock = m_host.lock_frame();
  if (ignores_player_input() || !active() || m_context.world == nullptr ||
      queue_action(action)) {
    return;
  }
  apply(
      m_control, *m_context.world, m_controlled_commander_id, m_context.local_owner_id);
}

void CommanderViewModel::cycle_lock_on() {
  dispatch_view_action(Game::Command::CommanderAction::CycleLockOn,
                       [](auto& control, auto& world, auto id, int owner) {
                         control.cycle_lock_on_target(world, id, owner);
                       });
}

void CommanderViewModel::toggle_lock_on() {
  dispatch_view_action(Game::Command::CommanderAction::ToggleLockOn,
                       [](auto& control, auto& world, auto id, int owner) {
                         control.toggle_lock_on_target(world, id, owner);
                       });
}

void CommanderViewModel::switch_lock_target(int direction) {
  if (direction == 0) {
    return;
  }
  using Game::Command::CommanderAction;
  const auto action = direction < 0 ? CommanderAction::SwitchLockLeft
                                    : CommanderAction::SwitchLockRight;
  dispatch_view_action(action,
                       [direction](auto& control, auto& world, auto id, int owner) {
                         control.switch_lock_on_target(world, id, owner, direction);
                       });
}

auto CommanderViewModel::lock_active() const -> bool {
  const auto frame_lock = m_host.lock_frame();
  return active() && m_control.locked_target_id() != 0;
}

void CommanderViewModel::special_action() {
  dispatch_input(InputPolicy::Ability, [](auto& control) { control.special_action(); });
}

void CommanderViewModel::vanguard_rush() {
  dispatch_input(InputPolicy::Ability,
                 [](auto& control) { control.request_vanguard_rush(); });
}

void CommanderViewModel::second_wind() {
  dispatch_input(InputPolicy::Ability,
                 [](auto& control) { control.request_second_wind(); });
}

auto CommanderViewModel::battle_order(const QString& order) -> int {
  const auto kind = App::Commander::parse_battle_order(order);
  if (!kind.has_value()) {
    return 0;
  }
  const auto frame_lock = m_host.lock_frame();
  auto* world = m_context.world;
  auto* commander = active() ? controlled_commander_entity() : nullptr;
  if (ignores_player_input() || world == nullptr || commander == nullptr) {
    return 0;
  }
  const auto result = App::Commander::issue_battle_order(*world,
                                                         *commander,
                                                         m_context.local_owner_id,
                                                         *kind,
                                                         m_control.view_yaw(),
                                                         m_control.locked_target_id());
  if (result.squads == 0) {
    m_control.note_refusal("commander.battle_order");
  }
  return result.squads;
}

auto CommanderViewModel::hail_wagons(const QString& pace) -> bool {
  const auto frame_lock = m_host.lock_frame();
  if (ignores_player_input()) {
    return false;
  }
  auto* world = m_context.world;
  const auto* commander = active() ? controlled_commander_entity() : nullptr;
  return world != nullptr && commander != nullptr &&
         Game::Commander::drivers_can_hear(*world, *commander) &&
         queue_action(Game::Command::CommanderAction::HailWagons, pace);
}

void CommanderViewModel::toggle_camera_mode() {
  dispatch_view_action(Game::Command::CommanderAction::ToggleCameraMode,
                       [](auto& control, auto& world, auto id, int owner) {
                         control.toggle_close_camera_mode(world, id, owner);
                       });
}

void CommanderViewModel::toggle_weapon_stance() {
  dispatch_view_action(Game::Command::CommanderAction::ToggleWeaponStance,
                       [](auto& control, auto& world, auto id, int owner) {
                         control.toggle_weapon_stance(world, id, owner);
                       });
}

void CommanderViewModel::toggle_equipment_bag() {
  if (ignores_player_input() || !active()) {
    set_equipment_bag_open(false);
    return;
  }
  set_equipment_bag_open(!equipment_bag_open());
}

void CommanderViewModel::close_equipment_bag() {
  set_equipment_bag_open(false);
}

void CommanderViewModel::set_equipment_bag_open(bool open) {
  if (m_equipment_bag_open.exchange(open, std::memory_order_acq_rel) == open) {
    return;
  }
  if (open) {
    // The open panel owns the keyboard and the cursor: a key held when it
    // opened must not keep him walking, nor the mouse keep turning him.
    const auto frame_lock = m_host.lock_frame();
    release_held_actions();
    reconcile_pointer();
  } else {
    // Closing the pack is having seen what is in it. The cursor comes back on
    // the next frame (reconcile_pointer), without waiting for the frame lock.
    m_hud.mark_equipment_seen();
  }
  emit equipment_open_changed();
}

void CommanderViewModel::reconcile_pointer() {
  const bool should_capture =
      m_pointer_center && active() && !ignores_player_input() && !equipment_bag_open();
  if (should_capture == m_control.pointer_captured()) {
    return;
  }
  if (should_capture) {
    m_control.center_mouse(
        m_pointer_center->x(), m_pointer_center->y(), m_context.window);
  } else {
    m_control.release_pointer();
  }
}

void CommanderViewModel::queue_panel_action(Game::Command::CommanderAction action,
                                            const QString& id) {
  const auto frame_lock = m_host.lock_frame();
  if (active() && equipment_bag_open() && !ignores_player_input() && !id.isEmpty()) {
    (void)queue_action(action, id);
  }
}

void CommanderViewModel::equip_item(const QString& key) {
  queue_panel_action(Game::Command::CommanderAction::EquipItem, key);
}

void CommanderViewModel::drop_item(const QString& key) {
  queue_panel_action(Game::Command::CommanderAction::DropItem, key);
}

void CommanderViewModel::learn_skill(const QString& id) {
  queue_panel_action(Game::Command::CommanderAction::LearnSkill, id);
}

void CommanderViewModel::buy_weapon(const QString& id) {
  queue_panel_action(Game::Command::CommanderAction::BuyWeapon, id);
}

void CommanderViewModel::queue_world_action(Game::Command::CommanderAction action) {
  const auto frame_lock = m_host.lock_frame();
  if (active() && !ignores_player_input()) {
    (void)queue_action(action);
  }
}

void CommanderViewModel::take_weapon() {
  queue_world_action(Game::Command::CommanderAction::TakeItem);
}

void CommanderViewModel::ride() {
  queue_world_action(Game::Command::CommanderAction::Ride);
}

auto CommanderViewModel::equipment_bag_open() const -> bool {
  return m_equipment_bag_open.load(std::memory_order_acquire);
}

void CommanderViewModel::select_weapon(bool long_range) {
  set_equipment_bag_open(false);
  const auto frame_lock = m_host.lock_frame();
  if (ignores_player_input() || !active()) {
    return;
  }
  const auto* commander = controlled_commander_entity();
  if (commander != nullptr && holding_bow(*commander) != long_range) {
    toggle_weapon_stance();
  }
}

auto CommanderViewModel::is_placing_rally() const -> bool {
  return m_rally.placing_flag();
}

void CommanderViewModel::start_flag_rally() {
  const auto frame_lock = m_host.lock_frame();
  if (ignores_player_input()) {
    return;
  }
  const auto* commander =
      active() ? controlled_commander_entity() : find_local_commander();
  if (active() && m_context.world != nullptr && commander == nullptr) {
    exit_mode();
    return;
  }
  if (commander == nullptr || !App::Core::RallyPlacement::can_start(*commander)) {
    if (active()) {
      m_control.note_refusal("commander.rally");
    }
    return;
  }
  if (active()) {
    m_control.release_for_rally();
  }
  m_rally.begin_flag();
}

void CommanderViewModel::confirm_flag_rally(qreal sx, qreal sy) {
  const auto frame_lock = m_host.lock_frame();
  if (ignores_player_input()) {
    return;
  }
  auto* commander = active() ? controlled_commander_entity() : find_local_commander();
  using Result = App::Core::RallyPlacement::FlagResult;
  const auto result = m_rally.confirm_flag(commander, {sx, sy});
  if (result == Result::NoChange) {
    return;
  }
  if (result == Result::Submitted && active()) {
    (void)queue_action(Game::Command::CommanderAction::ReleaseForRally);
    m_control.release_for_rally();
  }
  m_rally.cancel_flag();
}

void CommanderViewModel::cancel_flag_rally() {
  const auto frame_lock = m_host.lock_frame();
  if (!ignores_player_input()) {
    m_rally.cancel_flag();
  }
}

void CommanderViewModel::begin_barracks_rally() {
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  m_rally.begin_barracks();
}

void CommanderViewModel::confirm_barracks_rally(qreal sx, qreal sy) {
  const auto frame_lock = m_host.lock_frame();
  m_rally.confirm_barracks({sx, sy});
}

void CommanderViewModel::cancel_barracks_rally() {
  const auto frame_lock = m_host.lock_frame();
  m_rally.cancel_barracks();
}

void CommanderViewModel::seed_barracks_rally_preview_from_selection() {
  m_rally.seed_from_selection();
}

void CommanderViewModel::update_rally_preview_at(qreal sx, qreal sy) {
  m_rally.update_preview({sx, sy});
}

} // namespace App::ViewModels
