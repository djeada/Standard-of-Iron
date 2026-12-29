#include <QByteArray>

#include "input_bindings.h"

namespace {

// The id is also the persistent settings key. Its prefix gives the context
// used both to dispatch the shortcut and to check it for conflicts.
auto make_catalog() -> QVector<InputBindings::ActionSpec> {
  QVector<InputBindings::ActionSpec> catalog;
  const auto add = [&](const QString& id,
                       const QString& category,
                       const char* primary,
                       const QString& name,
                       const QString& description = {},
                       const char* alternate = "",
                       bool contextual = false) {
    catalog.append({id,
                    id.section(QLatin1Char('.'), 0, 0),
                    category,
                    name,
                    description,
                    QString::fromLatin1(primary),
                    contextual,
                    QString::fromLatin1(alternate)});
  };

  const QString system = QObject::tr("System");
  add(QStringLiteral("global.menu"),
      system,
      "Esc",
      QObject::tr("Open menu"),
      QObject::tr("Also cancels a placement or rally in progress"));
  add(QStringLiteral("global.toggle_control_mode"),
      system,
      "Return",
      QObject::tr("Switch between army and commander"));
  add(QStringLiteral("global.quicksave"), system, "F5", QObject::tr("Quick save"));
  add(QStringLiteral("global.quickload"), system, "F9", QObject::tr("Quick load"));
  add(QStringLiteral("global.chat"),
      system,
      "Shift+Return",
      QObject::tr("Chat with the other players"),
      QObject::tr("In a multiplayer battle, opens the message line. Enter sends "
                  "it and Esc closes it."),
      "`");
  add(QStringLiteral("rts.pause"), system, "Space", QObject::tr("Pause"), {}, "P");
  add(QStringLiteral("commander.pause"), system, "P", QObject::tr("Pause"));
  add(QStringLiteral("rts.speed_up"),
      system,
      "+",
      QObject::tr("Speed up the battle"),
      QObject::tr("Steps through the speeds, from half up to quadruple"));
  add(QStringLiteral("rts.speed_down"),
      system,
      "-",
      QObject::tr("Slow down the battle"),
      QObject::tr("Steps through the speeds, from half up to quadruple"));

  const QString camera = QObject::tr("Camera");
  add(QStringLiteral("rts.camera_pan_up"),
      camera,
      "Up",
      QObject::tr("Pan camera up"),
      QObject::tr("Slides the view north over the battlefield. Hold Shift to "
                  "cover twice the ground per step."),
      "W");
  add(QStringLiteral("rts.camera_pan_down"),
      camera,
      "Down",
      QObject::tr("Pan camera down"),
      QObject::tr("Slides the view south. Hold Shift to move faster."),
      "S");
  add(QStringLiteral("rts.camera_pan_left"),
      camera,
      "Left",
      QObject::tr("Pan camera left"),
      QObject::tr("Slides the view west. Hold Shift to move faster."),
      "A");
  add(QStringLiteral("rts.camera_pan_right"),
      camera,
      "Right",
      QObject::tr("Pan camera right"),
      QObject::tr("Slides the view east. Hold Shift to move faster."),
      "D");
  add(QStringLiteral("rts.camera_rotate_left"),
      camera,
      "Q",
      QObject::tr("Rotate camera left"),
      QObject::tr("Swings the view anticlockwise around the point you are "
                  "looking at. Hold Shift to swing further."));
  add(QStringLiteral("rts.camera_rotate_right"),
      camera,
      "E",
      QObject::tr("Rotate camera right"),
      QObject::tr("Swings the view clockwise around the point you are looking "
                  "at. Hold Shift to swing further."));
  add(QStringLiteral("rts.camera_tilt_up"),
      camera,
      "Ctrl+Up",
      QObject::tr("Tilt camera up"),
      QObject::tr("Raises the camera towards an overhead view. Hold Shift to "
                  "tilt further."));
  add(QStringLiteral("rts.camera_tilt_down"),
      camera,
      "Ctrl+Down",
      QObject::tr("Tilt camera down"),
      QObject::tr(
          "Lowers the camera towards the horizon. Hold Shift to tilt further."));
  add(QStringLiteral("rts.camera_zoom_in"),
      camera,
      "PgUp",
      QObject::tr("Zoom in"),
      QObject::tr("Moves the camera closer. The mouse wheel does the same."));
  add(QStringLiteral("rts.camera_zoom_out"),
      camera,
      "PgDown",
      QObject::tr("Zoom out"),
      QObject::tr("Pulls the camera back. The mouse wheel does the same."));
  add(QStringLiteral("rts.camera_reset"),
      camera,
      "Home",
      QObject::tr("Reset camera"),
      QObject::tr("Returns to your own camp at the framing the mission opened "
                  "with."));

  const QString selection = QObject::tr("Selection");
  add(QStringLiteral("rts.select"),
      selection,
      "Mouse Left",
      QObject::tr("Select unit or drag a selection box"));
  add(QStringLiteral("rts.select_all_troops"),
      selection,
      "X",
      QObject::tr("Select all troops"));
  add(QStringLiteral("rts.select_army"),
      selection,
      "Shift+X",
      QObject::tr("Select all troops except the commander"));
  add(QStringLiteral("rts.center_on_selection"),
      selection,
      "Tab",
      QObject::tr("Centre the camera on the selection"),
      QObject::tr("Jumps the view to the selected troops. Double-click a "
                  "portrait in the selection panel to jump to that unit."));
  add(QStringLiteral("rts.select_idle_builders"),
      selection,
      ".",
      QObject::tr("Select idle builders"),
      QObject::tr("Selects every builder squad that has no job and centres the "
                  "view on them."));
  add(QStringLiteral("rts.cycle_production_building"),
      selection,
      "F2",
      QObject::tr("Cycle production buildings"),
      QObject::tr("Selects your next Barracks, Home, Temple, Marketplace, or "
                  "Mercenary Camp so you can queue troops or trade from "
                  "anywhere. Hold Shift to centre the camera on it."));

  const QString groups = QObject::tr("Control groups");
  for (int group = 1; group <= InputBindings::kControlGroupCount; ++group) {
    const auto number = QByteArray::number(group);
    add(QLatin1String(InputBindings::kControlGroupPrefix) + QString::fromLatin1(number),
        groups,
        number.constData(),
        QObject::tr("Control group %1").arg(group),
        QObject::tr("Selects the group. Hold Ctrl to store the current selection "
                    "in it, hold Shift to add the group to the selection, and "
                    "press twice quickly to centre the camera on it."));
  }

  const QString orders = QObject::tr("Orders");
  add(QStringLiteral("rts.command"),
      orders,
      "Mouse Right",
      QObject::tr("Move or attack-move to the cursor"));
  add(QStringLiteral("rts.order_stop"), orders, "Z", QObject::tr("Stop"));
  add(QStringLiteral("rts.order_attack"), orders, "C", QObject::tr("Attack"));
  add(QStringLiteral("rts.order_move"), orders, "M", QObject::tr("Move"));
  add(QStringLiteral("rts.order_patrol"), orders, "T", QObject::tr("Patrol"));
  add(QStringLiteral("rts.order_guard"), orders, "G", QObject::tr("Guard"));
  add(QStringLiteral("rts.order_hold"), orders, "H", QObject::tr("Hold position"));
  add(QStringLiteral("rts.order_formation"),
      orders,
      "V",
      QObject::tr("Deploy the selection in a formation"),
      QObject::tr("Opens the formation planner for the selected troops"));
  add(QStringLiteral("rts.commander_rally"),
      orders,
      "R",
      QObject::tr("Place commander rally flag"),
      QObject::tr("Takes priority over anything else on its key while a rally "
                  "can be placed"),
      "",
      true);
  add(QStringLiteral("rts.build_rotate_left"),
      orders,
      "[",
      QObject::tr("Rotate structure outline left"),
      QObject::tr("Turns the structure or wall you are placing anticlockwise. "
                  "The mouse wheel does the same."),
      "",
      true);
  add(QStringLiteral("rts.build_rotate_right"),
      orders,
      "]",
      QObject::tr("Rotate structure outline right"),
      QObject::tr("Turns the structure or wall you are placing clockwise. The "
                  "mouse wheel does the same."),
      "",
      true);
  add(QStringLiteral("rts.order_build"),
      orders,
      "B",
      QObject::tr("Open builder structure list"),
      QObject::tr("Enters construction mode for selected builders; press 1-9 or "
                  "Alt+1-9 to pick a structure."));
  add(QStringLiteral("rts.order_collect"),
      orders,
      "Y",
      QObject::tr("Collect resource"),
      QObject::tr("Orders selected builders to gather from a clicked resource "
                  "node or farm."));
  add(QStringLiteral("rts.order_auto_gather"),
      orders,
      "N",
      QObject::tr("Cycle auto gather"),
      QObject::tr("Cycles automatic gathering priority for selected builders "
                  "across any resource, wood, stone, iron, food, and off."));
  add(QStringLiteral("rts.order_repair"),
      orders,
      "U",
      QObject::tr("Repair building"),
      QObject::tr("Orders selected builders to repair a damaged friendly building."));
  add(QStringLiteral("rts.order_dismantle"),
      orders,
      "L",
      QObject::tr("Dismantle building"),
      QObject::tr("Orders selected builders to dismantle one of your own "
                  "buildings and recover part of its cost."));
  add(QStringLiteral("rts.order_join"),
      orders,
      "J",
      QObject::tr("Join depleted squads"),
      QObject::tr("Merges nearby depleted squads of the same unit type into "
                  "full-strength squads."));
  add(QStringLiteral("rts.order_divide"),
      orders,
      "Ctrl+J",
      QObject::tr("Split squad"),
      QObject::tr("Splits the selected squad into two smaller squads."));

  const QString movement = QObject::tr("Commander movement");
  add(QStringLiteral("commander.move_forward"),
      movement,
      "W",
      QObject::tr("Move forward"));
  add(QStringLiteral("commander.move_back"), movement, "S", QObject::tr("Move back"));
  add(QStringLiteral("commander.strafe_left"),
      movement,
      "A",
      QObject::tr("Strafe left"));
  add(QStringLiteral("commander.strafe_right"),
      movement,
      "D",
      QObject::tr("Strafe right"));
  add(QStringLiteral("commander.turn_left"),
      movement,
      "Q",
      QObject::tr("Turn left"),
      QObject::tr("While a target is locked, moves the lock to the next enemy on "
                  "the left instead."));
  add(QStringLiteral("commander.turn_right"),
      movement,
      "E",
      QObject::tr("Turn right"),
      QObject::tr("While a target is locked, moves the lock to the next enemy on "
                  "the right instead."));
  add(QStringLiteral("commander.sprint"),
      movement,
      "Shift",
      QObject::tr("Sprint"),
      QObject::tr("Sprint to jump farther."));
  add(QStringLiteral("commander.dodge"),
      movement,
      "V",
      QObject::tr("Dodge"),
      QObject::tr("Leaps clear of a blow, or off the wall he is climbing."));
  add(QStringLiteral("commander.jump"),
      movement,
      "Space",
      QObject::tr("Jump"),
      QObject::tr("Climbs at a wall, vaults a low obstacle and leaps across a "
                  "gap. Hold it on the run to take them as they come."));

  const QString combat = QObject::tr("Commander combat");
  add(QStringLiteral("commander.primary_action"),
      combat,
      "Mouse Left",
      QObject::tr("Attack"));
  add(QStringLiteral("commander.heavy_action"),
      combat,
      "Mouse Middle",
      QObject::tr("Heavy attack"),
      QObject::tr("Branches or finishes the current commander combo"));
  add(QStringLiteral("commander.secondary_action"),
      combat,
      "Mouse Right",
      QObject::tr("Block"));
  add(QStringLiteral("commander.cycle_lock_on"),
      combat,
      "T",
      QObject::tr("Lock on to a target, or release it"),
      QObject::tr("Locks the enemy nearest the centre of the view; press again "
                  "to let go. Turn left and right step the lock to the next "
                  "enemy over."));
  add(QStringLiteral("commander.equipment_bag"),
      combat,
      "Tab",
      QObject::tr("Open the equipment bag"),
      QObject::tr("Shows every weapon the commander carries with its numbers; "
                  "pick one to put it in his hand."));
  add(QStringLiteral("commander.take_weapon"),
      combat,
      "G",
      QObject::tr("Take up a weapon"),
      QObject::tr("Takes the weapon lying nearest, within reach, into the "
                  "commander's pack."));
  add(QStringLiteral("commander.ride"),
      combat,
      "J",
      QObject::tr("Get on or off a horse or an elephant"),
      QObject::tr("Horses stand at the stables of a city. An elephant has to be "
                  "one of your own."));
  add(QStringLiteral("commander.special_action"),
      combat,
      "F",
      QObject::tr("Weapon special"),
      QObject::tr("Use while guarding to shield bash"));
  add(QStringLiteral("commander.ability_vanguard_rush"),
      combat,
      "1",
      QObject::tr("Vanguard rush"));
  add(QStringLiteral("commander.ability_second_wind"),
      combat,
      "2",
      QObject::tr("Second wind"));
  add(QStringLiteral("commander.ability_aura"),
      combat,
      "3",
      QObject::tr("Commanding aura"));
  add(QStringLiteral("commander.rally"),
      combat,
      "R",
      QObject::tr("Rally nearby troops"));
  add(QStringLiteral("commander.order_follow"),
      combat,
      "Z",
      QObject::tr("Order nearby troops: form on me"),
      QObject::tr("Gathers friendly fighting squads within command reach to form "
                  "up around the commander."));
  add(QStringLiteral("commander.order_charge"),
      combat,
      "N",
      QObject::tr("Order nearby troops: charge"),
      QObject::tr("Sends nearby friendly squads against your locked or focused "
                  "enemy target, or forward along your line of sight."));
  add(QStringLiteral("commander.order_hold"),
      combat,
      "H",
      QObject::tr("Order nearby troops: hold ground"),
      QObject::tr("Orders nearby friendly archers and spearmen to dig in and "
                  "other nearby squads to guard their ground."));
  add(QStringLiteral("commander.order_advance"),
      combat,
      "B",
      QObject::tr("Order nearby troops: free engage"),
      QObject::tr("Releases hold or guard stances on nearby friendly squads and "
                  "advances them forward to engage."));
  add(QStringLiteral("commander.toggle_weapon"),
      combat,
      "X",
      QObject::tr("Switch between melee weapon and bow"));

  add(QStringLiteral("commander.next_watch_target"),
      camera,
      "O",
      QObject::tr("Cycle watch targets"),
      QObject::tr("Point the compass at another shrine or post on the night watch."));
  add(QStringLiteral("commander.toggle_camera_mode"),
      camera,
      "C",
      QObject::tr("Toggle close and chase camera"));
  return catalog;
}

} // namespace

auto InputBindings::catalog() -> const QVector<ActionSpec>& {
  static const QVector<ActionSpec> k_catalog = make_catalog();
  return k_catalog;
}
