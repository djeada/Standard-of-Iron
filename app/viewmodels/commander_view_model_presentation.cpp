#include <algorithm>
#include <utility>

#include "app/core/client_context.h"
#include "app/viewmodels/commander_view_model.h"
#include "game/accessibility/motion_settings.h"
#include "game/commander/commander_trace_json.h"
#include "game/commander/rampage_system.h"
#include "game/core/component_gameplay.h"
#include "game/core/event_manager.h"
#include "game/core/height_over_ground.h"
#include "game/core/world.h"
#include "game/map/terrain_service.h"
#include "game/render_bridge/picking_service.h"
#include "game/session/session_context.h"
#include "game/session/simulation_clock.h"
#include "scene/camera.h"

namespace App::ViewModels {
namespace {

// While he looks through his pack the field slows to a crawl: the panel covers
// the fight, and a choice of weapons should not cost him his life.
constexpr float k_pack_open_time_scale = 0.15F;

} // namespace

auto CommanderViewModel::film_trace_sample() const -> QJsonObject {
  const auto frame_lock = m_host.lock_frame();
  const auto* session = m_context.world != nullptr
                            ? Game::Session::SessionContext::for_world(*m_context.world)
                            : nullptr;
  if (session == nullptr) {
    return {};
  }
  QJsonObject sample{
      {QStringLiteral("tick"), static_cast<qint64>(session->clock().tick())},
      {QStringLiteral("seed"), QString::number(session->rng_seed(), 16)},
      {QStringLiteral("active"), active()}};
  const auto& trace = m_control.presentation_trace();
  if (active() && trace.valid) {
    const auto& terrain = session->terrain();
    const auto& pos = trace.motor.position;
    sample.insert(QStringLiteral("height_over_ground"),
                  Engine::Core::height_over_ground(m_context.world->registry(),
                                                   m_controlled_commander_id));
    sample.insert(QStringLiteral("commander"),
                  Game::Commander::commander_trace_json(trace));
    sample.insert(QStringLiteral("on_bridge"), terrain.is_on_bridge(pos.x(), pos.z()));
    sample.insert(QStringLiteral("ford_depth"),
                  terrain.ford_water_depth_at(pos.x(), pos.z()));
  }
  return sample;
}

void CommanderViewModel::update_camera_presentation(float dt) {
  if (!active() || m_context.world == nullptr ||
      m_context.commander_camera == nullptr) {
    return;
  }
  if (m_film_has_camera) {
    // He still has to be shown where he is, so his own camera runs unseen.
    Render::GL::Camera unseen = *m_context.commander_camera;
    m_control.update_camera_presentation(
        *m_context.world, m_controlled_commander_id, unseen, dt);
    return;
  }
  if (m_finale.active()) {
    update_finale_camera(dt);
    return;
  }
  advance_finishing_blow(dt);
  m_control.update_camera_presentation(
      *m_context.world, m_controlled_commander_id, *m_context.commander_camera, dt);
  if (m_entry_dive.active()) {
    m_entry_dive.advance(dt);
    show_entry_dive();
  }
}

void CommanderViewModel::update_finale_camera(float dt) {
  m_finale.advance(dt);
  if (m_finale.kind() == App::Core::CommanderFinale::Kind::Fallen) {
    if (auto const scene = Game::Commander::scene_of_the_rampage(
            *m_context.world, m_finale.pose().target)) {
      constexpr float k_away = 4.8F;
      constexpr float k_eye_above = 1.3F;
      constexpr float k_look_above = 0.6F;
      m_finale.look_over_to(
          {.eye = scene->place - scene->up_the_stands * k_away +
                  QVector3D(0.0F, k_eye_above, 0.0F),
           .target = scene->place + QVector3D(0.0F, k_look_above, 0.0F)},
          dt);
    }
  }
  auto pose = m_finale.pose();

  constexpr float k_ground_clearance = 0.9F;
  pose.eye.setY(std::max(
      pose.eye.y(),
      Game::Systems::PickingService::surface_height_at(pose.eye.x(), pose.eye.z()) +
          k_ground_clearance));
  m_context.commander_camera->look_at(
      pose.eye, pose.target, QVector3D(0.0F, 1.0F, 0.0F));
  if (m_finale.take_hand_back()) {
    QMetaObject::invokeMethod(
        this, [this]() { finish_finale(); }, Qt::QueuedConnection);
  }
}

void CommanderViewModel::advance_finishing_blow(float dt) {
  if (follows_replay() || m_entry_dive.active()) {
    m_finishing_blow.reset();
  } else {
    m_finishing_blow.follow(
        *m_context.world, m_controlled_commander_id, *m_context.commander_camera, dt);
  }
  m_control.set_finishing_blow(m_finishing_blow.shot());
}

void CommanderViewModel::show_entry_dive() {
  auto* camera = m_context.commander_camera;
  if (camera == nullptr || !m_entry_dive.active()) {
    return;
  }
  auto const shown = m_entry_dive.blend({.eye = camera->get_position(),
                                         .target = camera->get_target(),
                                         .fov = camera->get_fov()});
  camera->look_at(shown.eye, shown.target, QVector3D(0.0F, 1.0F, 0.0F));
  camera->set_perspective(
      shown.fov, camera->get_aspect(), camera->get_near(), camera->get_far());
}

auto CommanderViewModel::finale() const -> QString {
  switch (m_finale.kind()) {
  case App::Core::CommanderFinale::Kind::Fallen:
    return QStringLiteral("fallen");
  case App::Core::CommanderFinale::Kind::Victory:
    return QStringLiteral("victory");
  case App::Core::CommanderFinale::Kind::Defeat:
    return QStringLiteral("defeat");
  case App::Core::CommanderFinale::Kind::None:
    break;
  }
  return {};
}

void CommanderViewModel::announce_finale_change() {
  QMetaObject::invokeMethod(
      this, [this]() { emit finale_changed(); }, Qt::QueuedConnection);
}

auto CommanderViewModel::begin_finale(App::Core::CommanderFinale::Kind kind) -> bool {
  const auto frame_lock = m_host.lock_frame();
  auto* camera = m_context.commander_camera;
  if (!active() || camera == nullptr || m_context.world == nullptr ||
      kind == App::Core::CommanderFinale::Kind::None ||
      Game::Accessibility::MotionSettings::reduced_motion()) {
    return false;
  }
  if (m_finale.active()) {
    return true;
  }
  auto const* transform = m_context.world->try_get<Engine::Core::TransformComponent>(
      m_controlled_commander_id);
  QVector3D ground = camera->get_target();
  float scale = 1.0F;
  if (transform != nullptr) {
    ground = QVector3D(transform->position.x,
                       Game::Systems::PickingService::surface_height_at(
                           transform->position.x, transform->position.z),
                       transform->position.z);
    scale = transform->scale.y;
  }
  release_held_actions();
  m_finale.begin(kind, ground, scale, camera->get_position(), camera->get_target());
  m_finale_body_live = kind != App::Core::CommanderFinale::Kind::Fallen;
  announce_finale_change();
  return true;
}

void CommanderViewModel::clear_finale() {
  if (!m_finale.active()) {
    return;
  }
  m_finale.end();
  m_finale_body_live = false;
  announce_finale_change();
}

void CommanderViewModel::conclude_for_outcome(const QString& victory_state) {
  const auto frame_lock = m_host.lock_frame();
  if (!active() || follows_replay() || m_finale.active()) {
    return;
  }
  using Kind = App::Core::CommanderFinale::Kind;
  Kind kind = Kind::None;
  if (victory_state == QLatin1String("victory")) {
    kind = Kind::Victory;
  } else if (victory_state == QLatin1String("defeat")) {
    auto const* unit = m_context.world != nullptr
                           ? m_context.world->try_get<Engine::Core::UnitComponent>(
                                 m_controlled_commander_id)
                           : nullptr;
    kind = unit != nullptr && unit->health > 0 ? Kind::Defeat : Kind::Fallen;
  }
  if (!begin_finale(kind)) {
    leave_commander_mode();
  }
}

void CommanderViewModel::controlled_commander_fell() {
  const auto frame_lock = m_host.lock_frame();
  if (!active()) {
    return;
  }
  if (follows_replay() || !begin_finale(App::Core::CommanderFinale::Kind::Fallen)) {
    leave_commander_mode();
  }
}

void CommanderViewModel::finish_finale() {
  const auto frame_lock = m_host.lock_frame();
  if (!m_finale.active()) {
    return;
  }
  if (active()) {
    leave_commander_mode();
  } else {
    clear_finale();
  }
}

auto CommanderViewModel::time_effect_scale() const -> float {
  if (finale_active()) {
    return m_finale.time_scale();
  }
  if (!active()) {
    return 1.0F;
  }
  return equipment_bag_open() ? k_pack_open_time_scale : m_finishing_blow.time_scale();
}

auto CommanderViewModel::should_render_selected_entity(Engine::Core::EntityID id) const
    -> bool {
  return !active() || id != m_controlled_commander_id;
}

auto CommanderViewModel::presented_pose() const
    -> std::optional<App::Core::PresentedCommanderPose> {
  if (!active() || m_controlled_commander_id == 0 || m_finale.active() ||
      !m_control.presentation_pose_valid()) {
    return std::nullopt;
  }
  const auto& pose = m_control.presentation_pose();
  return App::Core::PresentedCommanderPose{
      .entity_id = m_controlled_commander_id,
      .position = QVector3D(pose.position.x, pose.position.y, pose.position.z),
      .yaw = pose.yaw,
      .mount_yaw = pose.mount_yaw,
      .lift = pose.lift};
}

auto CommanderViewModel::status() const -> QVariantMap {
  return m_hud.status();
}

auto CommanderViewModel::battle_marks() const -> QVariantList {
  return m_hud.battle_marks();
}

void CommanderViewModel::publish_frame() {
  if (!active()) {
    set_equipment_bag_open(false);
    m_hud.publish_army(m_context.world, m_context.local_owner_id);
    return;
  }
  m_hud.publish_commander(m_context.world,
                          m_controlled_commander_id,
                          m_control,
                          is_placing_rally(),
                          equipment_bag_open());
}

auto CommanderViewModel::classify_hit(const Engine::Core::CombatHitEvent& event) const
    -> HitRouting {
  if (m_context.world == nullptr || m_controlled_commander_id == 0) {
    return HitRouting::Rts;
  }
  if (event.attacker_id == m_controlled_commander_id) {
    return HitRouting::Commander;
  }
  const auto* commander = m_context.world->try_get<Engine::Core::TransformComponent>(
      m_controlled_commander_id);
  const auto* target =
      m_context.world->try_get<Engine::Core::TransformComponent>(event.target_id);
  if (commander == nullptr || target == nullptr) {
    return HitRouting::Suppressed;
  }
  const float dx = target->position.x - commander->position.x;
  const float dz = target->position.z - commander->position.z;
  return dx * dx + dz * dz <= k_hit_tick_radius * k_hit_tick_radius
             ? HitRouting::Commander
             : HitRouting::Suppressed;
}

} // namespace App::ViewModels
