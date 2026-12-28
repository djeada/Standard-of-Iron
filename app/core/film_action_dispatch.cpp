#include "film_action_dispatch.h"

#include <QDebug>
#include <QLatin1String>
#include <QMetaObject>
#include <QQuickItem>
#include <QQuickWindow>
#include <QStringList>
#include <QVariantMap>
#include <Qt>

#include "app/core/benchmark_action_fixture.h"
#include "app/core/game_engine.h"
#include "app/viewmodels/activity_view_model.h"
#include "app/viewmodels/camera_view_model.h"
#include "app/viewmodels/commander_view_model.h"
#include "app/viewmodels/orders_view_model.h"
#include "app/viewmodels/placement_view_model.h"
#include "app/viewmodels/production_view_model.h"
#include "game/render_bridge/picking_service.h"

namespace App::Core {

namespace {

// The key of the weapon that came into the pack last, for a fixture that
// cannot know the keys a match mints.
auto newest_pack_weapon(App::ViewModels::CommanderViewModel& commander) -> QString {
  const QVariantMap equipment =
      commander.status().value(QStringLiteral("equipment")).toMap();
  QString key;
  int newest = -1;
  for (const QVariant& entry : equipment.value(QStringLiteral("bag")).toList()) {
    const QVariantMap item = entry.toMap();
    const int serial = item.value(QStringLiteral("serial")).toInt();
    if (serial > newest) {
      newest = serial;
      key = item.value(QStringLiteral("key")).toString();
    }
  }
  return key;
}

auto number_list(const QString& argument) -> QList<float> {
  QList<float> values;
  for (const QString& part : argument.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
    bool ok = false;
    const float value = part.trimmed().toFloat(&ok);
    if (ok) {
      values.push_back(value);
    }
  }
  return values;
}

auto commander_key(const QString& name) -> int {
  const QString key = name.trimmed().toLower();
  if (key == QLatin1String("w")) {
    return Qt::Key_W;
  }
  if (key == QLatin1String("a")) {
    return Qt::Key_A;
  }
  if (key == QLatin1String("s")) {
    return Qt::Key_S;
  }
  if (key == QLatin1String("d")) {
    return Qt::Key_D;
  }
  if (key == QLatin1String("q")) {
    return Qt::Key_Q;
  }
  if (key == QLatin1String("e")) {
    return Qt::Key_E;
  }
  if (key == QLatin1String("shift")) {
    return Qt::Key_Shift;
  }
  if (key == QLatin1String("space")) {
    return Qt::Key_Space;
  }
  if (key == QLatin1String("alt")) {
    return Qt::Key_Alt;
  }

  return 0;
}

auto base_name(const BenchmarkAction& action) -> QString {
  QString name = action.action;
  if (name == QLatin1String("select_area_world")) {

    name.chop(6);
  } else if (name.endsWith(QLatin1String("_world"))) {
    name.chop(6);
  }
  return name;
}

void hide_everything_over_the_field(QQuickWindow& window) {
  const auto* hud = window.findChild<QQuickItem*>(QStringLiteral("gameHud"));
  if (hud == nullptr || hud->parentItem() == nullptr) {
    qWarning() << "SOI_FILM: hide_hud found no HUD to hide";
    return;
  }
  for (auto* layer : hud->parentItem()->childItems()) {
    if (!QString::fromLatin1(layer->metaObject()->className())
             .startsWith(QLatin1String("GameView"))) {
      layer->setOpacity(0.0);
    }
  }
  // What the pointer says about an order hangs inside the view, not over it.
  if (const auto* chip = window.findChild<QQuickItem*>(QStringLiteral("cursorChip"));
      chip != nullptr && chip->parentItem() != nullptr) {
    chip->parentItem()->setOpacity(0.0);
  }
}

auto ground_y(float x, float z) -> float {
  return Game::Systems::PickingService::surface_height_at(x, z);
}

} // namespace

auto resolve_action_pointer(GameEngine* engine,
                            QQuickWindow* window,
                            const BenchmarkAction& action) -> std::optional<QPointF> {
  if (engine == nullptr || window == nullptr) {
    return std::nullopt;
  }
  static const QStringList k_pointer_actions = {QStringLiteral("select_at"),
                                                QStringLiteral("deselect"),
                                                QStringLiteral("move_to"),
                                                QStringLiteral("attack_at"),
                                                QStringLiteral("guard_at"),
                                                QStringLiteral("patrol_at"),
                                                QStringLiteral("hover_at"),
                                                QStringLiteral("set_rally"),
                                                QStringLiteral("formation_begin"),
                                                QStringLiteral("formation_drag"),
                                                QStringLiteral("build_start"),
                                                QStringLiteral("build_hover"),
                                                QStringLiteral("build_place"),
                                                QStringLiteral("commander_rally_at"),
                                                QStringLiteral("cursor_to"),
                                                QStringLiteral("select_area")};
  if (!k_pointer_actions.contains(base_name(action))) {
    return std::nullopt;
  }
  if (base_name(action) == QLatin1String("select_area")) {

    auto* camera =
        qobject_cast<App::ViewModels::CameraViewModel*>(engine->camera_view_model());
    const QList<float> corners = number_list(action.argument);
    if (camera == nullptr || corners.size() < 4) {
      return std::nullopt;
    }
    const QVariantMap far =
        camera->project_world(corners[2], ground_y(corners[2], corners[3]), corners[3]);
    if (!far.value(QStringLiteral("valid")).toBool()) {
      return std::nullopt;
    }
    return QPointF(far.value(QStringLiteral("x")).toReal(),
                   far.value(QStringLiteral("y")).toReal());
  }
  if (!action.action.endsWith(QLatin1String("_world"))) {
    return QPointF(action.x * window->width(), action.y * window->height());
  }
  auto* camera =
      qobject_cast<App::ViewModels::CameraViewModel*>(engine->camera_view_model());
  const QList<float> numbers = number_list(action.argument);
  if (camera == nullptr || numbers.size() < 2) {
    return std::nullopt;
  }
  const QVariantMap projected =
      camera->project_world(numbers[0], ground_y(numbers[0], numbers[1]), numbers[1]);
  if (!projected.value(QStringLiteral("valid")).toBool()) {
    return std::nullopt;
  }
  return QPointF(projected.value(QStringLiteral("x")).toReal(),
                 projected.value(QStringLiteral("y")).toReal());
}

auto resolve_drag_origin(GameEngine* engine,
                         QQuickWindow* window,
                         const BenchmarkAction& action) -> std::optional<QPointF> {
  if (engine == nullptr || window == nullptr ||
      base_name(action) != QLatin1String("select_area")) {
    return std::nullopt;
  }
  auto* camera =
      qobject_cast<App::ViewModels::CameraViewModel*>(engine->camera_view_model());
  const QList<float> corners = number_list(action.argument);
  if (camera == nullptr || corners.size() < 4) {
    return std::nullopt;
  }
  const QVariantMap near =
      camera->project_world(corners[0], ground_y(corners[0], corners[1]), corners[1]);
  if (!near.value(QStringLiteral("valid")).toBool()) {
    return std::nullopt;
  }
  return QPointF(near.value(QStringLiteral("x")).toReal(),
                 near.value(QStringLiteral("y")).toReal());
}

auto action_is_click(const BenchmarkAction& action) -> bool {
  static const QStringList k_clicks = {QStringLiteral("select_at"),
                                       QStringLiteral("deselect"),
                                       QStringLiteral("move_to"),
                                       QStringLiteral("attack_at"),
                                       QStringLiteral("guard_at"),
                                       QStringLiteral("patrol_at"),
                                       QStringLiteral("set_rally"),
                                       QStringLiteral("formation_begin"),
                                       QStringLiteral("build_place"),
                                       QStringLiteral("commander_rally_at")};
  return k_clicks.contains(base_name(action));
}

void apply_benchmark_action(GameEngine* engine,
                            QQuickWindow* window,
                            const BenchmarkAction& action) {
  if (engine == nullptr || window == nullptr) {
    return;
  }
  auto* orders =
      qobject_cast<App::ViewModels::OrdersViewModel*>(engine->orders_view_model());
  auto* production = qobject_cast<App::ViewModels::ProductionViewModel*>(
      engine->production_view_model());
  auto* camera =
      qobject_cast<App::ViewModels::CameraViewModel*>(engine->camera_view_model());
  auto* commander = qobject_cast<App::ViewModels::CommanderViewModel*>(
      engine->commander_view_model());
  auto* placement = qobject_cast<App::ViewModels::PlacementViewModel*>(
      engine->placement_view_model());
  if (orders == nullptr) {
    return;
  }

  const qreal width = window->width();
  const qreal height = window->height();
  qreal sx = action.x * width;
  qreal sy = action.y * height;
  QString name = action.action;
  QList<float> numbers = number_list(action.argument);

  if (name.endsWith(QLatin1String("_world"))) {
    if (camera == nullptr || numbers.size() < 2) {
      return;
    }
    const QVariantMap projected =
        camera->project_world(numbers[0], ground_y(numbers[0], numbers[1]), numbers[1]);
    if (!projected.value(QStringLiteral("valid")).toBool()) {
      return;
    }
    sx = projected.value(QStringLiteral("x")).toReal();
    sy = projected.value(QStringLiteral("y")).toReal();
    name.chop(6);
    numbers = numbers.mid(2);
  }

  if (name == QLatin1String("select_all")) {
    orders->select_all_troops();
  } else if (name == QLatin1String("select_at")) {
    orders->on_click_select(sx, sy, false);
  } else if (name == QLatin1String("select_id")) {
    if (!numbers.isEmpty()) {
      orders->select_unit_by_id(static_cast<qulonglong>(numbers[0]));
    }
  } else if (name == QLatin1String("select_owned_type")) {
    orders->select_all_of_type(action.argument.trimmed());
  } else if (name == QLatin1String("select_by_type")) {

    orders->select_all_troops();
    orders->select_by_type(action.argument);
  } else if (name == QLatin1String("deselect")) {
    orders->on_map_clicked(sx, sy);
  } else if (name == QLatin1String("move_to")) {
    orders->on_right_click(sx, sy);
  } else if (name == QLatin1String("attack_at")) {
    orders->attack_at(sx, sy);
  } else if (name == QLatin1String("deliver_at")) {
    orders->deliver_civilians_at(sx, sy);
  } else if (name == QLatin1String("guard_at")) {
    orders->guard_at(sx, sy);
  } else if (name == QLatin1String("patrol_at")) {
    orders->patrol_at(sx, sy);
  } else if (name == QLatin1String("hover_at")) {
    orders->set_hover_at_screen(sx, sy);
  } else if (name == QLatin1String("stop")) {
    orders->stop();
  } else if (name == QLatin1String("hold")) {
    orders->hold();
  } else if (name == QLatin1String("run")) {
    orders->run();
  } else if (name == QLatin1String("guard")) {
    orders->guard();
  } else if (name == QLatin1String("select_area")) {
    const auto origin = resolve_drag_origin(engine, window, action);
    const auto corner = resolve_action_pointer(engine, window, action);
    if (origin.has_value() && corner.has_value()) {
      orders->on_area_selected(
          origin->x(), origin->y(), corner->x(), corner->y(), false);
    }
  } else if (name == QLatin1String("auto_gather")) {
    if (auto* activity = qobject_cast<App::ViewModels::ActivityViewModel*>(
            engine->activity_view_model())) {
      activity->set_auto_gather(true, action.argument.trimmed());
    }
  } else if (name == QLatin1String("divide_squads") ||
             name == QLatin1String("merge_squads")) {
    if (auto* activity = qobject_cast<App::ViewModels::ActivityViewModel*>(
            engine->activity_view_model())) {
      if (name == QLatin1String("divide_squads")) {
        activity->divide_selected_squads();
      } else {
        activity->merge_selected_squads();
      }
    }
  } else if (name == QLatin1String("objectives_panel")) {
    auto* hud = window->findChild<QObject*>(QStringLiteral("gameHud"));
    if (hud == nullptr) {
      hud = window->contentItem()->findChild<QObject*>(QStringLiteral("gameHud"));
    }
    if (hud == nullptr ||
        !QMetaObject::invokeMethod(hud, "toggle_objectives", Qt::DirectConnection)) {
      qWarning() << "SOI_FILM: objectives_panel found no HUD to toggle";
    }
  } else if (name == QLatin1String("cursor_to")) {

  } else if (name == QLatin1String("build_panel")) {
    orders->build();
  } else if (production != nullptr && name == QLatin1String("production_panel")) {
    (void)production->selected_state();
  } else if (production != nullptr && name == QLatin1String("recruit")) {
    production->recruit_near_selected(action.argument);
  } else if (production != nullptr && name == QLatin1String("set_rally")) {
    production->set_rally_at_screen(sx, sy);
  } else if (camera != nullptr && name == QLatin1String("camera_look_at")) {
    if (numbers.size() >= 2) {
      camera->look_at_world(numbers[0], numbers[1]);
    }

    const QVector3D target = camera->world_target();
    qInfo().noquote()
        << QStringLiteral("SOI_FILM: camera_look_at %1 -> target %2, %3 distance %4 m")
               .arg(action.argument)
               .arg(target.x(), 0, 'f', 1)
               .arg(target.z(), 0, 'f', 1)
               .arg(camera->distance(), 0, 'f', 1);
  } else if (camera != nullptr && name == QLatin1String("camera_move")) {
    if (numbers.size() >= 2) {
      camera->move(numbers[0], numbers[1]);
    }
  } else if (camera != nullptr && name == QLatin1String("camera_zoom")) {
    if (!numbers.isEmpty()) {
      camera->zoom(numbers[0]);
    }

    const QVector3D zoom_target = camera->world_target();
    qInfo().noquote() << QStringLiteral(
                             "SOI_FILM: camera_zoom %1 -> distance %2 m, target %3, %4")
                             .arg(numbers.isEmpty() ? 0.0F : numbers[0], 0, 'f', 2)
                             .arg(camera->distance(), 0, 'f', 1)
                             .arg(zoom_target.x(), 0, 'f', 1)
                             .arg(zoom_target.z(), 0, 'f', 1);
  } else if (camera != nullptr && name == QLatin1String("camera_orbit")) {
    if (numbers.size() >= 2) {
      camera->orbit(numbers[0], numbers[1]);
    }
  } else if (camera != nullptr && name == QLatin1String("camera_follow")) {
    camera->follow_selection(action.argument.trimmed().toLower() !=
                             QLatin1String("off"));
  } else if (camera != nullptr && name == QLatin1String("camera_pose")) {
    if (numbers.size() >= 7) {
      if (commander != nullptr) {
        commander->leave_camera_to_film();
      }
      camera->hold_film_pose(QVector3D(numbers[0], numbers[1], numbers[2]),
                             QVector3D(numbers[3], numbers[4], numbers[5]),
                             numbers[6]);
    }
  } else if (name == QLatin1String("hide_hud")) {
    hide_everything_over_the_field(*window);
  } else if (name == QLatin1String("spectate")) {
    engine->film_spectate();
  } else if (name == QLatin1String("roll_call")) {
    engine->film_roll_call(action.at_seconds);
  } else if (name == QLatin1String("game_speed")) {
    if (!numbers.isEmpty()) {
      engine->set_game_speed(numbers[0]);
    }
  } else if (name == QLatin1String("pause")) {
    engine->set_paused(true);
  } else if (name == QLatin1String("resume")) {
    engine->set_paused(false);
  } else if (placement != nullptr && name == QLatin1String("formation_begin")) {
    placement->on_formation_command();
    placement->on_formation_drag_begin(sx, sy);
  } else if (placement != nullptr && name == QLatin1String("formation_drag")) {
    placement->on_formation_drag_update(sx, sy);
  } else if (placement != nullptr && name == QLatin1String("formation_end")) {
    placement->on_formation_drag_end();
  } else if (placement != nullptr && name == QLatin1String("formation_confirm")) {
    placement->on_formation_confirm();
  } else if (placement != nullptr && name == QLatin1String("formation_intent")) {
    placement->set_formation_intent(action.argument);
  } else if (placement != nullptr && name == QLatin1String("build_start")) {

    placement->start_builder_construction(
        action.argument.section(QLatin1Char(','), 0, 0).trimmed());
    placement->on_construction_mouse_move(sx, sy);
  } else if (placement != nullptr && name == QLatin1String("build_hover")) {
    placement->on_construction_mouse_move(sx, sy);
  } else if (placement != nullptr && name == QLatin1String("build_place")) {
    placement->on_construction_mouse_move(sx, sy);
    placement->on_construction_pointer_pressed(sx, sy);
    placement->on_construction_pointer_released(sx, sy);
  } else if (placement != nullptr && name == QLatin1String("build_cancel")) {
    placement->on_construction_cancel();
  } else if (commander != nullptr && name == QLatin1String("commander_enter")) {
    commander->enter_mode();
  } else if (commander != nullptr && name == QLatin1String("commander_exit")) {
    commander->exit_mode();
  } else if (commander != nullptr && name == QLatin1String("commander_aura")) {
    commander->trigger_aura();
  } else if (commander != nullptr && name == QLatin1String("commander_rally_at")) {
    commander->start_flag_rally();
    commander->confirm_flag_rally(sx, sy);
  } else if (commander != nullptr && name == QLatin1String("commander_key_down")) {
    if (const int key = commander_key(action.argument); key != 0) {
      commander->key_down(key);
    }
  } else if (commander != nullptr && name == QLatin1String("commander_key_up")) {
    if (const int key = commander_key(action.argument); key != 0) {
      commander->key_up(key);
    }
  } else if (commander != nullptr && name == QLatin1String("commander_attack")) {
    commander->primary_action_down();
    commander->primary_action_up();
  } else if (commander != nullptr && name == QLatin1String("commander_attack_down")) {
    commander->primary_action_down();
  } else if (commander != nullptr && name == QLatin1String("commander_attack_up")) {
    commander->primary_action_up();
  } else if (commander != nullptr && name == QLatin1String("commander_heavy")) {
    commander->heavy_action();
  } else if (commander != nullptr && name == QLatin1String("commander_special")) {
    commander->special_action();
  } else if (commander != nullptr && name == QLatin1String("commander_vanguard")) {
    commander->vanguard_rush();
  } else if (commander != nullptr && name == QLatin1String("commander_dodge")) {
    commander->dodge();
  } else if (commander != nullptr && name == QLatin1String("commander_look")) {
    if (numbers.size() >= 2) {
      commander->mouse_move(numbers[0], numbers[1]);
    }
  } else if (commander != nullptr && name == QLatin1String("commander_aim")) {
    if (numbers.size() >= 2) {
      commander->aim_view_at_world(numbers[0], numbers[1]);
    }
  } else if (commander != nullptr && name == QLatin1String("commander_aim_enemy")) {
    static_cast<void>(commander->aim_view_at_nearest_enemy(
        numbers.empty() ? 60.0F : numbers[0], false));
  } else if (commander != nullptr &&
             name == QLatin1String("commander_aim_enemy_commander")) {
    static_cast<void>(commander->aim_view_at_nearest_enemy(
        numbers.empty() ? 400.0F : numbers[0], true));
  } else if (commander != nullptr && name == QLatin1String("commander_lock_on")) {
    commander->cycle_lock_on();
  } else if (commander != nullptr && name == QLatin1String("commander_lock_toggle")) {
    commander->toggle_lock_on();
  } else if (commander != nullptr && name == QLatin1String("commander_lock_switch")) {
    commander->switch_lock_target(!numbers.empty() && numbers[0] < 0.0F ? -1 : 1);
  } else if (commander != nullptr && name == QLatin1String("commander_guard_down")) {
    commander->secondary_action_down();
  } else if (commander != nullptr && name == QLatin1String("commander_guard_up")) {
    commander->secondary_action_up();
  } else if (commander != nullptr && name == QLatin1String("commander_jump")) {
    commander->jump();
  } else if (commander != nullptr && name == QLatin1String("commander_second_wind")) {
    commander->second_wind();
  } else if (commander != nullptr && name == QLatin1String("commander_toggle_camera")) {
    commander->toggle_camera_mode();
  } else if (commander != nullptr && name == QLatin1String("commander_toggle_weapon")) {
    commander->toggle_weapon_stance();
  } else if (commander != nullptr && name == QLatin1String("commander_rally")) {
    commander->trigger_rally();
  } else if (commander != nullptr && name == QLatin1String("commander_take_weapon")) {
    commander->take_weapon();
  } else if (commander != nullptr && name == QLatin1String("commander_ride")) {
    commander->ride();
  } else if (commander != nullptr && name == QLatin1String("commander_aim_drop")) {
    const QVariantMap nearby = commander->status()
                                   .value(QStringLiteral("equipment"))
                                   .toMap()
                                   .value(QStringLiteral("nearby"))
                                   .toMap();
    if (nearby.contains(QStringLiteral("x"))) {
      commander->aim_view_at_world(nearby.value(QStringLiteral("x")).toFloat(),
                                   nearby.value(QStringLiteral("z")).toFloat());
    }
  } else if (commander != nullptr && name == QLatin1String("commander_equipment_bag")) {
    commander->toggle_equipment_bag();
  } else if (commander != nullptr && name == QLatin1String("commander_equip")) {
    commander->equip_item(action.argument.isEmpty() ? newest_pack_weapon(*commander)
                                                    : action.argument);
  } else if (commander != nullptr && name == QLatin1String("commander_buy")) {
    commander->buy_weapon(action.argument);
  } else if (commander != nullptr && name == QLatin1String("commander_drop")) {
    commander->drop_item(action.argument.isEmpty() ? newest_pack_weapon(*commander)
                                                   : action.argument);
  }
}

} // namespace App::Core
