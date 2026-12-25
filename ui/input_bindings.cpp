#include "input_bindings.h"

#include <QJSEngine>
#include <QKeySequence>
#include <QQmlEngine>
#include <QVariantMap>
#include <Qt>

#include <array>

#include "app/core/user_settings.h"

namespace UserSettings = App::Core::UserSettings;

namespace {

constexpr char kUnboundToken[] = "None";

constexpr char kAlternateSuffix[] = "|alt";

struct RenamedAction {
  const char* legacy_id;
  const char* current_id;
};

constexpr std::array<RenamedAction, 2> k_renamed_actions{
    {{"rts.camera_orbit_left", "rts.camera_tilt_down"},
     {"rts.camera_orbit_right", "rts.camera_tilt_up"}}};

constexpr int kModifierMask =
    Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier;

struct NamedModifier {
  Qt::KeyboardModifier modifier;
  const char* name;
};

constexpr std::array<NamedModifier, 4> k_modifier_names{{{Qt::ControlModifier, "Ctrl"},
                                                         {Qt::AltModifier, "Alt"},
                                                         {Qt::ShiftModifier, "Shift"},
                                                         {Qt::MetaModifier, "Meta"}}};

struct NamedButton {
  Qt::MouseButton button;
  const char* name;
};

constexpr std::array<NamedButton, 5> k_button_names{
    {{Qt::LeftButton, QT_TRANSLATE_NOOP("InputBindings", "Mouse Left")},
     {Qt::RightButton, QT_TRANSLATE_NOOP("InputBindings", "Mouse Right")},
     {Qt::MiddleButton, QT_TRANSLATE_NOOP("InputBindings", "Mouse Middle")},
     {Qt::BackButton, QT_TRANSLATE_NOOP("InputBindings", "Mouse Back")},
     {Qt::ForwardButton, QT_TRANSLATE_NOOP("InputBindings", "Mouse Forward")}}};

struct NamedBareKey {
  Qt::Key key;
  const char* name;
};

constexpr std::array<NamedBareKey, 5> k_bare_modifier_keys{{{Qt::Key_Shift, "Shift"},
                                                            {Qt::Key_Control, "Ctrl"},
                                                            {Qt::Key_Alt, "Alt"},
                                                            {Qt::Key_AltGr, "AltGr"},
                                                            {Qt::Key_Meta, "Meta"}}};

struct ShiftedDigit {
  int symbol;
  int digit;
};

constexpr std::array<ShiftedDigit, 10> k_shifted_digits{
    {{Qt::Key_Exclam, Qt::Key_1},
     {Qt::Key_At, Qt::Key_2},
     {Qt::Key_NumberSign, Qt::Key_3},
     {Qt::Key_Dollar, Qt::Key_4},
     {Qt::Key_Percent, Qt::Key_5},
     {Qt::Key_AsciiCircum, Qt::Key_6},
     {Qt::Key_Ampersand, Qt::Key_7},
     {Qt::Key_Asterisk, Qt::Key_8},
     {Qt::Key_ParenLeft, Qt::Key_9},
     {Qt::Key_ParenRight, Qt::Key_0}}};

auto modifiers_to_string(int modifiers) -> QString {
  QString text;
  for (const auto& entry : k_modifier_names) {
    if ((modifiers & entry.modifier) != 0) {
      text += QString::fromLatin1(entry.name) + QLatin1Char('+');
    }
  }
  return text;
}

auto modifiers_from_string(const QString& text) -> int {
  int modifiers = 0;
  const auto parts = text.split(QLatin1Char('+'), Qt::SkipEmptyParts);
  for (const QString& part : parts) {
    for (const auto& entry : k_modifier_names) {
      if (part.compare(QLatin1String(entry.name), Qt::CaseInsensitive) == 0) {
        modifiers |= entry.modifier;
      }
    }
  }
  return modifiers;
}

auto key_combination_to_int(const QKeySequence& sequence) -> int {
  if (sequence.count() != 1) {
    return 0;
  }
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
  return sequence[0].toCombined();
#else
  return sequence[0];
#endif
}

auto sequence_from_combined(int combined) -> QKeySequence {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
  return QKeySequence(QKeyCombination::fromCombined(combined));
#else
  return QKeySequence(combined);
#endif
}

auto make_catalog() -> QVector<InputBindings::ActionSpec> {
  using Spec = InputBindings::ActionSpec;
  const QString global = QString::fromLatin1(InputBindings::kContextGlobal);
  const QString rts = QString::fromLatin1(InputBindings::kContextRts);
  const QString commander = QString::fromLatin1(InputBindings::kContextCommander);

  const QString system = QObject::tr("System");
  const QString camera = QObject::tr("Camera");
  const QString selection = QObject::tr("Selection");
  const QString groups = QObject::tr("Control groups");
  const QString orders = QObject::tr("Orders");
  const QString movement = QObject::tr("Commander movement");
  const QString combat = QObject::tr("Commander combat");

  QVector<Spec> catalog;
  catalog.reserve(80);

  catalog.append({QStringLiteral("global.menu"),
                  global,
                  system,
                  QObject::tr("Open menu"),
                  QObject::tr("Also cancels a placement or rally in progress"),
                  QStringLiteral("Esc"),
                  false});
  catalog.append({QStringLiteral("global.toggle_control_mode"),
                  global,
                  system,
                  QObject::tr("Switch between army and commander"),
                  {},
                  QStringLiteral("Return"),
                  false});
  catalog.append({QStringLiteral("global.quicksave"),
                  global,
                  system,
                  QObject::tr("Quick save"),
                  {},
                  QStringLiteral("F5"),
                  false});
  catalog.append({QStringLiteral("global.quickload"),
                  global,
                  system,
                  QObject::tr("Quick load"),
                  {},
                  QStringLiteral("F9"),
                  false});
  catalog.append({QStringLiteral("global.chat"),
                  global,
                  system,
                  QObject::tr("Chat with the other players"),
                  QObject::tr("In a multiplayer battle, opens the message line. Enter "
                              "sends it and Esc closes it."),
                  QStringLiteral("Shift+Return"),
                  false,
                  QStringLiteral("`")});

  catalog.append({QStringLiteral("rts.pause"),
                  rts,
                  system,
                  QObject::tr("Pause"),
                  {},
                  QStringLiteral("Space"),
                  false,
                  QStringLiteral("P")});
  catalog.append({QStringLiteral("commander.pause"),
                  commander,
                  system,
                  QObject::tr("Pause"),
                  {},
                  QStringLiteral("P"),
                  false});
  catalog.append({QStringLiteral("rts.speed_up"),
                  rts,
                  system,
                  QObject::tr("Speed up the battle"),
                  QObject::tr("Steps through the speeds shown on the top bar"),
                  QStringLiteral("+"),
                  false});
  catalog.append({QStringLiteral("rts.speed_down"),
                  rts,
                  system,
                  QObject::tr("Slow down the battle"),
                  QObject::tr("Steps through the speeds shown on the top bar"),
                  QStringLiteral("-"),
                  false});
  catalog.append({QStringLiteral("rts.camera_pan_up"),
                  rts,
                  camera,
                  QObject::tr("Pan camera up"),
                  QObject::tr("Slides the view north over the battlefield. Hold Shift "
                              "to cover twice the ground per step."),
                  QStringLiteral("Up"),
                  false,
                  QStringLiteral("W")});
  catalog.append({QStringLiteral("rts.camera_pan_down"),
                  rts,
                  camera,
                  QObject::tr("Pan camera down"),
                  QObject::tr("Slides the view south. Hold Shift to move faster."),
                  QStringLiteral("Down"),
                  false,
                  QStringLiteral("S")});
  catalog.append({QStringLiteral("rts.camera_pan_left"),
                  rts,
                  camera,
                  QObject::tr("Pan camera left"),
                  QObject::tr("Slides the view west. Hold Shift to move faster."),
                  QStringLiteral("Left"),
                  false,
                  QStringLiteral("A")});
  catalog.append({QStringLiteral("rts.camera_pan_right"),
                  rts,
                  camera,
                  QObject::tr("Pan camera right"),
                  QObject::tr("Slides the view east. Hold Shift to move faster."),
                  QStringLiteral("Right"),
                  false,
                  QStringLiteral("D")});
  catalog.append({QStringLiteral("rts.camera_rotate_left"),
                  rts,
                  camera,
                  QObject::tr("Rotate camera left"),
                  QObject::tr("Swings the view anticlockwise around the point you are "
                              "looking at. Hold Shift to swing further."),
                  QStringLiteral("Q"),
                  false});
  catalog.append({QStringLiteral("rts.camera_rotate_right"),
                  rts,
                  camera,
                  QObject::tr("Rotate camera right"),
                  QObject::tr("Swings the view clockwise around the point you are "
                              "looking at. Hold Shift to swing further."),
                  QStringLiteral("E"),
                  false});
  catalog.append({QStringLiteral("rts.camera_tilt_up"),
                  rts,
                  camera,
                  QObject::tr("Tilt camera up"),
                  QObject::tr("Raises the camera towards an overhead view. Hold Shift "
                              "to tilt further."),
                  QStringLiteral("Ctrl+Up"),
                  false});
  catalog.append({QStringLiteral("rts.camera_tilt_down"),
                  rts,
                  camera,
                  QObject::tr("Tilt camera down"),
                  QObject::tr("Lowers the camera towards the horizon. Hold Shift to "
                              "tilt further."),
                  QStringLiteral("Ctrl+Down"),
                  false});
  catalog.append(
      {QStringLiteral("rts.camera_zoom_in"),
       rts,
       camera,
       QObject::tr("Zoom in"),
       QObject::tr("Moves the camera closer. The mouse wheel does the same."),
       QStringLiteral("PgUp"),
       false});
  catalog.append({QStringLiteral("rts.camera_zoom_out"),
                  rts,
                  camera,
                  QObject::tr("Zoom out"),
                  QObject::tr("Pulls the camera back. The mouse wheel does the same."),
                  QStringLiteral("PgDown"),
                  false});
  catalog.append({QStringLiteral("rts.camera_reset"),
                  rts,
                  camera,
                  QObject::tr("Reset camera"),
                  QObject::tr("Returns to your own camp at the framing the mission "
                              "opened with. The top bar has the same button."),
                  QStringLiteral("Home"),
                  false});
  catalog.append({QStringLiteral("rts.select"),
                  rts,
                  selection,
                  QObject::tr("Select unit or drag a selection box"),
                  {},
                  QStringLiteral("Mouse Left"),
                  false});
  catalog.append({QStringLiteral("rts.select_all_troops"),
                  rts,
                  selection,
                  QObject::tr("Select all troops"),
                  {},
                  QStringLiteral("X"),
                  false});
  catalog.append({QStringLiteral("rts.center_on_selection"),
                  rts,
                  selection,
                  QObject::tr("Centre the camera on the selection"),
                  QObject::tr("Jumps the view to the selected troops. Double-click a "
                              "portrait in the selection panel to jump to that unit."),
                  QStringLiteral("Tab"),
                  false});
  catalog.append({QStringLiteral("rts.select_idle_builders"),
                  rts,
                  selection,
                  QObject::tr("Select idle builders"),
                  QObject::tr("Selects every builder squad that has no job and centres "
                              "the view on them."),
                  QStringLiteral("."),
                  false});
  catalog.append({QStringLiteral("rts.cycle_production_building"),
                  rts,
                  selection,
                  QObject::tr("Cycle production buildings"),
                  QObject::tr("Selects your next Barracks, Home, Temple, Marketplace, "
                              "or Mercenary Camp so you can queue troops or trade from "
                              "anywhere. Hold Shift to centre the camera on it."),
                  QStringLiteral("F2"),
                  false});
  for (int group = 1; group <= InputBindings::kControlGroupCount; ++group) {
    catalog.append({QStringLiteral("%1%2")
                        .arg(QLatin1String(InputBindings::kControlGroupPrefix))
                        .arg(group),
                    rts,
                    groups,
                    QObject::tr("Control group %1").arg(group),
                    QObject::tr("Selects the group. Hold Ctrl to store the current "
                                "selection in it, hold Shift to add the group to the "
                                "selection, and press twice quickly to centre the "
                                "camera on it."),
                    QString::number(group),
                    false});
  }
  catalog.append({QStringLiteral("rts.command"),
                  rts,
                  orders,
                  QObject::tr("Move or attack-move to the cursor"),
                  {},
                  QStringLiteral("Mouse Right"),
                  false});
  catalog.append({QStringLiteral("rts.order_stop"),
                  rts,
                  orders,
                  QObject::tr("Stop"),
                  {},
                  QStringLiteral("Z"),
                  false});
  catalog.append({QStringLiteral("rts.order_attack"),
                  rts,
                  orders,
                  QObject::tr("Attack"),
                  {},
                  QStringLiteral("C"),
                  false});
  catalog.append({QStringLiteral("rts.order_move"),
                  rts,
                  orders,
                  QObject::tr("Move"),
                  {},
                  QStringLiteral("M"),
                  false});
  catalog.append({QStringLiteral("rts.order_patrol"),
                  rts,
                  orders,
                  QObject::tr("Patrol"),
                  {},
                  QStringLiteral("T"),
                  false});
  catalog.append({QStringLiteral("rts.order_guard"),
                  rts,
                  orders,
                  QObject::tr("Guard"),
                  {},
                  QStringLiteral("G"),
                  false});
  catalog.append({QStringLiteral("rts.order_hold"),
                  rts,
                  orders,
                  QObject::tr("Hold position"),
                  {},
                  QStringLiteral("H"),
                  false});
  catalog.append({QStringLiteral("rts.order_formation"),
                  rts,
                  orders,
                  QObject::tr("Deploy the selection in a formation"),
                  QObject::tr("Opens the formation planner for the selected troops"),
                  QStringLiteral("V"),
                  false});
  catalog.append({QStringLiteral("rts.commander_rally"),
                  rts,
                  orders,
                  QObject::tr("Place commander rally flag"),
                  QObject::tr("Takes priority over anything else on its key while a "
                              "rally can be placed"),
                  QStringLiteral("R"),
                  true});
  catalog.append({QStringLiteral("rts.build_rotate_left"),
                  rts,
                  orders,
                  QObject::tr("Rotate structure outline left"),
                  QObject::tr("Turns the structure or wall you are placing "
                              "anticlockwise. The mouse wheel does the same."),
                  QStringLiteral("["),
                  true});
  catalog.append({QStringLiteral("rts.build_rotate_right"),
                  rts,
                  orders,
                  QObject::tr("Rotate structure outline right"),
                  QObject::tr("Turns the structure or wall you are placing "
                              "clockwise. The mouse wheel does the same."),
                  QStringLiteral("]"),
                  true});
  catalog.append({QStringLiteral("rts.order_build"),
                  rts,
                  orders,
                  QObject::tr("Open builder structure list"),
                  QObject::tr("Enters construction mode for selected builders; press "
                              "1-9 or Alt+1-9 to pick a structure."),
                  QStringLiteral("B"),
                  false});
  catalog.append({QStringLiteral("rts.order_collect"),
                  rts,
                  orders,
                  QObject::tr("Collect resource"),
                  QObject::tr("Orders selected builders to gather from a clicked "
                              "resource node or farm."),
                  QStringLiteral("Y"),
                  false});
  catalog.append({QStringLiteral("rts.order_auto_gather"),
                  rts,
                  orders,
                  QObject::tr("Cycle auto gather"),
                  QObject::tr("Cycles automatic gathering priority for selected "
                              "builders across any resource, wood, stone, iron, food, "
                              "and off."),
                  QStringLiteral("N"),
                  false});
  catalog.append({QStringLiteral("rts.order_repair"),
                  rts,
                  orders,
                  QObject::tr("Repair building"),
                  QObject::tr("Orders selected builders to repair a damaged friendly "
                              "building."),
                  QStringLiteral("U"),
                  false});
  catalog.append({QStringLiteral("rts.order_dismantle"),
                  rts,
                  orders,
                  QObject::tr("Dismantle building"),
                  QObject::tr("Orders selected builders to dismantle one of your own "
                              "buildings and recover part of its cost."),
                  QStringLiteral("L"),
                  false});
  catalog.append({QStringLiteral("rts.order_join"),
                  rts,
                  orders,
                  QObject::tr("Join depleted squads"),
                  QObject::tr("Merges nearby depleted squads of the same unit type "
                              "into full-strength squads."),
                  QStringLiteral("J"),
                  false});
  catalog.append({QStringLiteral("rts.order_divide"),
                  rts,
                  orders,
                  QObject::tr("Split squad"),
                  QObject::tr("Splits the selected squad into two smaller squads."),
                  QStringLiteral("Ctrl+J"),
                  false});

  catalog.append({QStringLiteral("commander.move_forward"),
                  commander,
                  movement,
                  QObject::tr("Move forward"),
                  {},
                  QStringLiteral("W"),
                  false});
  catalog.append({QStringLiteral("commander.move_back"),
                  commander,
                  movement,
                  QObject::tr("Move back"),
                  {},
                  QStringLiteral("S"),
                  false});
  catalog.append({QStringLiteral("commander.strafe_left"),
                  commander,
                  movement,
                  QObject::tr("Strafe left"),
                  {},
                  QStringLiteral("A"),
                  false});
  catalog.append({QStringLiteral("commander.strafe_right"),
                  commander,
                  movement,
                  QObject::tr("Strafe right"),
                  {},
                  QStringLiteral("D"),
                  false});
  catalog.append({QStringLiteral("commander.turn_left"),
                  commander,
                  movement,
                  QObject::tr("Turn left"),
                  QObject::tr("While a target is locked, moves the lock to the next "
                              "enemy on the left instead."),
                  QStringLiteral("Q"),
                  false});
  catalog.append({QStringLiteral("commander.turn_right"),
                  commander,
                  movement,
                  QObject::tr("Turn right"),
                  QObject::tr("While a target is locked, moves the lock to the next "
                              "enemy on the right instead."),
                  QStringLiteral("E"),
                  false});
  catalog.append({QStringLiteral("commander.sprint"),
                  commander,
                  movement,
                  QObject::tr("Sprint"),
                  QObject::tr("Sprint to jump farther."),
                  QStringLiteral("Shift"),
                  false});
  catalog.append({QStringLiteral("commander.dodge"),
                  commander,
                  movement,
                  QObject::tr("Dodge"),
                  QObject::tr("Leaps clear of a blow, or off the wall he is climbing."),
                  QStringLiteral("V"),
                  false});

  catalog.append(
      {QStringLiteral("commander.jump"),
       commander,
       movement,
       QObject::tr("Jump"),
       QObject::tr("Climbs at a wall, vaults a low obstacle and leaps across a gap. "
                   "Hold it on the run to take them as they come."),
       QStringLiteral("Space"),
       false});
  catalog.append({QStringLiteral("commander.primary_action"),
                  commander,
                  combat,
                  QObject::tr("Attack"),
                  {},
                  QStringLiteral("Mouse Left"),
                  false});
  catalog.append({QStringLiteral("commander.heavy_action"),
                  commander,
                  combat,
                  QObject::tr("Heavy attack"),
                  QObject::tr("Branches or finishes the current commander combo"),
                  QStringLiteral("Mouse Middle"),
                  false});
  catalog.append({QStringLiteral("commander.secondary_action"),
                  commander,
                  combat,
                  QObject::tr("Block"),
                  {},
                  QStringLiteral("Mouse Right"),
                  false});
  catalog.append({QStringLiteral("commander.cycle_lock_on"),
                  commander,
                  combat,
                  QObject::tr("Lock on to a target, or release it"),
                  QObject::tr("Locks the enemy nearest the centre of the view; "
                              "press again to let go. Turn left and right step the "
                              "lock to the next enemy over."),
                  QStringLiteral("T"),
                  false});
  catalog.append({QStringLiteral("commander.equipment_bag"),
                  commander,
                  combat,
                  QObject::tr("Open the equipment bag"),
                  QObject::tr("Shows every weapon the commander carries with its "
                              "numbers; pick one to put it in his hand."),
                  QStringLiteral("Tab"),
                  false});
  catalog.append({QStringLiteral("commander.take_weapon"),
                  commander,
                  combat,
                  QObject::tr("Take up a weapon"),
                  QObject::tr("Takes the weapon lying nearest, within reach, into "
                              "the commander's pack."),
                  QStringLiteral("G"),
                  false});
  catalog.append({QStringLiteral("commander.ride"),
                  commander,
                  combat,
                  QObject::tr("Get on or off a horse or an elephant"),
                  QObject::tr("Horses stand at the stables of a city. An elephant "
                              "has to be one of your own."),
                  QStringLiteral("J"),
                  false});
  catalog.append({QStringLiteral("commander.special_action"),
                  commander,
                  combat,
                  QObject::tr("Weapon special"),
                  QObject::tr("Use while guarding to shield bash"),
                  QStringLiteral("F"),
                  false});
  catalog.append({QStringLiteral("commander.ability_vanguard_rush"),
                  commander,
                  combat,
                  QObject::tr("Vanguard rush"),
                  {},
                  QStringLiteral("1"),
                  false});
  catalog.append({QStringLiteral("commander.ability_second_wind"),
                  commander,
                  combat,
                  QObject::tr("Second wind"),
                  {},
                  QStringLiteral("2"),
                  false});
  catalog.append({QStringLiteral("commander.ability_aura"),
                  commander,
                  combat,
                  QObject::tr("Commanding aura"),
                  {},
                  QStringLiteral("3"),
                  false});
  catalog.append({QStringLiteral("commander.rally"),
                  commander,
                  combat,
                  QObject::tr("Rally nearby troops"),
                  {},
                  QStringLiteral("R"),
                  false});
  catalog.append({QStringLiteral("commander.order_follow"),
                  commander,
                  combat,
                  QObject::tr("Order nearby troops: form on me"),
                  QObject::tr("Gathers friendly fighting squads within command reach "
                              "to form up around the commander."),
                  QStringLiteral("Z"),
                  false});
  catalog.append({QStringLiteral("commander.order_charge"),
                  commander,
                  combat,
                  QObject::tr("Order nearby troops: charge"),
                  QObject::tr("Sends nearby friendly squads against your locked or "
                              "focused enemy target, or forward along your line of "
                              "sight."),
                  QStringLiteral("N"),
                  false});
  catalog.append({QStringLiteral("commander.order_hold"),
                  commander,
                  combat,
                  QObject::tr("Order nearby troops: hold ground"),
                  QObject::tr("Orders nearby friendly archers and spearmen to dig in "
                              "and other nearby squads to guard their ground."),
                  QStringLiteral("H"),
                  false});
  catalog.append({QStringLiteral("commander.order_advance"),
                  commander,
                  combat,
                  QObject::tr("Order nearby troops: free engage"),
                  QObject::tr("Releases hold or guard stances on nearby friendly "
                              "squads and advances them forward to engage."),
                  QStringLiteral("B"),
                  false});
  catalog.append({QStringLiteral("commander.toggle_weapon"),
                  commander,
                  combat,
                  QObject::tr("Switch between melee weapon and bow"),
                  {},
                  QStringLiteral("X"),
                  false});
  catalog.append(
      {QStringLiteral("commander.next_watch_target"),
       commander,
       camera,
       QObject::tr("Cycle watch targets"),
       QObject::tr("Point the compass at another shrine or post on the night watch."),
       QStringLiteral("O"),
       false});
  catalog.append({QStringLiteral("commander.toggle_camera_mode"),
                  commander,
                  camera,
                  QObject::tr("Toggle close and chase camera"),
                  {},
                  QStringLiteral("C"),
                  false});

  return catalog;
}

} // namespace

InputBindings* InputBindings::m_instance = nullptr;

InputBindings::InputBindings(QObject* parent)
    : QObject(parent) {
  // Connected before anything else can be, so every listener to the signal
  // already sees the new revision.
  connect(this, &InputBindings::bindings_changed, this, [this]() { ++m_revision; });
  load_stored_bindings();
}

void InputBindings::load_stored_bindings() {
  for (const auto& renamed : k_renamed_actions) {
    const QString legacy = QString::fromLatin1(renamed.legacy_id);
    const QString current = QString::fromLatin1(renamed.current_id);
    const QString carried = UserSettings::load_input_binding(legacy);
    if (carried.isEmpty()) {
      continue;
    }
    if (UserSettings::load_input_binding(current).isEmpty()) {
      UserSettings::save_input_binding(current, carried);
    }
    UserSettings::save_input_binding(legacy, QString());
  }

  for (const ActionSpec& spec : catalog()) {
    for (int slot = 0; slot < kSlotCount; ++slot) {
      const QString key = storage_key(spec.id, slot);
      const QString stored = UserSettings::load_input_binding(key);
      if (stored.isEmpty()) {
        continue;
      }
      if (stored == QLatin1String(kUnboundToken)) {
        m_overrides.insert(key, QString());
        continue;
      }
      const Chord chord = parse(stored);
      if (!chord.is_valid()) {
        qWarning() << "Ignoring unreadable saved binding for" << key << stored;
        continue;
      }
      m_overrides.insert(key, format(chord));
    }
  }
}

auto InputBindings::instance() -> InputBindings* {
  if (m_instance == nullptr) {
    m_instance = new InputBindings();
  }
  return m_instance;
}

auto InputBindings::create(QQmlEngine* engine,
                           QJSEngine* scriptEngine) -> InputBindings* {
  Q_UNUSED(engine)
  Q_UNUSED(scriptEngine)
  auto* bindings = instance();
  QQmlEngine::setObjectOwnership(bindings, QQmlEngine::CppOwnership);
  return bindings;
}

auto InputBindings::catalog() -> const QVector<ActionSpec>& {
  static const QVector<ActionSpec> k_catalog = make_catalog();
  return k_catalog;
}

auto InputBindings::spec_for(const QString& action_id) const -> const ActionSpec* {
  for (const ActionSpec& spec : catalog()) {
    if (spec.id == action_id) {
      return &spec;
    }
  }
  return nullptr;
}

auto InputBindings::is_slot(int slot) -> bool {
  return slot >= 0 && slot < kSlotCount;
}

auto InputBindings::storage_key(const QString& action_id, int slot) -> QString {
  return slot == Alternate ? action_id + QLatin1String(kAlternateSuffix) : action_id;
}

auto InputBindings::default_in(const ActionSpec& spec, int slot) -> QString {
  return slot == Alternate ? spec.default_alternate : spec.default_shortcut;
}

auto InputBindings::shortcut_for(const QString& action_id, int slot) const -> QString {
  if (!is_slot(slot)) {
    return {};
  }
  const auto override_it = m_overrides.constFind(storage_key(action_id, slot));
  if (override_it != m_overrides.constEnd()) {
    return override_it.value();
  }
  const ActionSpec* spec = spec_for(action_id);
  return spec != nullptr ? default_in(*spec, slot) : QString();
}

auto InputBindings::display_shortcut_for(const QString& action_id,
                                         int slot) const -> QString {
  return describe(shortcut_for(action_id, slot));
}

auto InputBindings::default_shortcut_for(const QString& action_id,
                                         int slot) const -> QString {
  const ActionSpec* spec = spec_for(action_id);
  if (spec == nullptr || !is_slot(slot)) {
    return {};
  }
  return default_in(*spec, slot);
}

auto InputBindings::chord_for(const QString& action_id, int slot) const -> Chord {
  return parse(shortcut_for(action_id, slot));
}

auto InputBindings::contexts_overlap(const QString& lhs, const QString& rhs) -> bool {
  return lhs == rhs || lhs == QLatin1String(kContextGlobal) ||
         rhs == QLatin1String(kContextGlobal);
}

auto InputBindings::conflicts_for(const QString& action_id,
                                  const QString& shortcut,
                                  int slot) const -> QStringList {
  QStringList conflicts;
  const ActionSpec* subject = spec_for(action_id);
  const Chord chord = parse(shortcut);
  if (subject == nullptr || !chord.is_valid() || !is_slot(slot)) {
    return conflicts;
  }

  for (int other_slot = 0; other_slot < kSlotCount; ++other_slot) {
    if (other_slot != slot && chord_for(action_id, other_slot) == chord) {
      conflicts.append(action_id);
      break;
    }
  }

  for (const ActionSpec& other : catalog()) {
    if (other.id == action_id) {
      continue;
    }
    if (!contexts_overlap(subject->context, other.context)) {
      continue;
    }
    for (int other_slot = 0; other_slot < kSlotCount; ++other_slot) {
      if (chord_for(other.id, other_slot) == chord) {
        conflicts.append(other.id);
        break;
      }
    }
  }
  return conflicts;
}

auto InputBindings::assign(const QString& action_id,
                           const QString& shortcut,
                           int slot) -> bool {
  if (!conflicts_for(action_id, shortcut, slot).isEmpty()) {
    return false;
  }
  const Chord chord = parse(shortcut);
  if (spec_for(action_id) == nullptr || !chord.is_valid() || !is_slot(slot)) {
    return false;
  }
  store(action_id, slot, format(chord));
  emit bindings_changed();
  return true;
}

void InputBindings::assign_overriding(const QString& action_id,
                                      const QString& shortcut,
                                      int slot) {
  const Chord chord = parse(shortcut);
  if (spec_for(action_id) == nullptr || !chord.is_valid() || !is_slot(slot)) {
    return;
  }

  for (const QString& conflicting : conflicts_for(action_id, shortcut, slot)) {
    for (int other_slot = 0; other_slot < kSlotCount; ++other_slot) {
      if (conflicting == action_id && other_slot == slot) {
        continue;
      }
      if (chord_for(conflicting, other_slot) == chord) {
        store(conflicting, other_slot, QString());
      }
    }
  }
  store(action_id, slot, format(chord));
  emit bindings_changed();
}

void InputBindings::clear_binding(const QString& action_id, int slot) {
  if (spec_for(action_id) == nullptr || !is_slot(slot)) {
    return;
  }
  store(action_id, slot, QString());
  emit bindings_changed();
}

void InputBindings::reset_action(const QString& action_id) {
  if (spec_for(action_id) == nullptr) {
    return;
  }
  int removed = 0;
  for (int slot = 0; slot < kSlotCount; ++slot) {
    const QString key = storage_key(action_id, slot);
    if (m_overrides.remove(key) == 0) {
      continue;
    }
    UserSettings::save_input_binding(key, QString());
    ++removed;
  }
  if (removed == 0) {
    return;
  }
  emit bindings_changed();
}

void InputBindings::reload_from_settings() {
  m_overrides.clear();
  load_stored_bindings();
  emit bindings_changed();
}

void InputBindings::reset_to_defaults() {
  if (m_overrides.isEmpty()) {
    return;
  }
  m_overrides.clear();
  UserSettings::clear_input_bindings();
  emit bindings_changed();
}

void InputBindings::store(const QString& action_id, int slot, const QString& shortcut) {
  const ActionSpec* spec = spec_for(action_id);
  if (spec == nullptr || !is_slot(slot)) {
    return;
  }
  const QString key = storage_key(action_id, slot);

  if (shortcut == default_in(*spec, slot)) {
    m_overrides.remove(key);
    UserSettings::save_input_binding(key, QString());
    return;
  }

  m_overrides.insert(key, shortcut);
  UserSettings::save_input_binding(
      key, shortcut.isEmpty() ? QString::fromLatin1(kUnboundToken) : shortcut);
}

auto InputBindings::actions() const -> QVariantList {
  QVariantList list;
  list.reserve(catalog().size());
  for (const ActionSpec& spec : catalog()) {
    const QString shortcut = shortcut_for(spec.id, Primary);
    const QString alternate = shortcut_for(spec.id, Alternate);
    QVariantMap entry;
    entry[QStringLiteral("id")] = spec.id;
    entry[QStringLiteral("context")] = spec.context;
    entry[QStringLiteral("category")] = spec.category;
    entry[QStringLiteral("name")] = spec.name;
    entry[QStringLiteral("description")] = spec.description;
    entry[QStringLiteral("shortcut")] = shortcut;
    entry[QStringLiteral("displayShortcut")] = describe(shortcut);
    entry[QStringLiteral("defaultShortcut")] = spec.default_shortcut;
    entry[QStringLiteral("unbound")] = shortcut.isEmpty();
    entry[QStringLiteral("conflicts")] = conflicts_for(spec.id, shortcut, Primary);
    entry[QStringLiteral("alternate")] = alternate;
    entry[QStringLiteral("displayAlternate")] = describe(alternate);
    entry[QStringLiteral("defaultAlternate")] = spec.default_alternate;
    entry[QStringLiteral("alternateUnbound")] = alternate.isEmpty();
    entry[QStringLiteral("alternateConflicts")] =
        conflicts_for(spec.id, alternate, Alternate);
    entry[QStringLiteral("isDefault")] =
        shortcut == spec.default_shortcut && alternate == spec.default_alternate;
    list.append(entry);
  }
  return list;
}

auto InputBindings::has_conflicts() const -> bool {
  for (const ActionSpec& spec : catalog()) {
    for (int slot = 0; slot < kSlotCount; ++slot) {
      if (!conflicts_for(spec.id, shortcut_for(spec.id, slot), slot).isEmpty()) {
        return true;
      }
    }
  }
  return false;
}

auto InputBindings::is_default() const -> bool {
  return m_overrides.isEmpty();
}

auto InputBindings::actions_for_key(int key,
                                    int modifiers,
                                    const QString& context) const -> QStringList {
  QStringList exact;
  QStringList unmodified;
  const int masked = modifiers & kModifierMask;

  for (const ActionSpec& spec : catalog()) {
    if (!contexts_overlap(spec.context, context)) {
      continue;
    }
    for (int slot = 0; slot < kSlotCount; ++slot) {
      const Chord chord = chord_for(spec.id, slot);
      if (chord.key == 0 || chord.key != key) {
        continue;
      }
      QStringList& bucket = chord.modifiers == masked ? exact : unmodified;
      if (chord.modifiers != masked && chord.modifiers != 0) {
        continue;
      }
      if (bucket.contains(spec.id)) {
        continue;
      }
      if (spec.contextual) {
        bucket.prepend(spec.id);
      } else {
        bucket.append(spec.id);
      }
    }
  }

  if (!exact.isEmpty()) {
    return exact;
  }
  return unmodified;
}

auto InputBindings::actions_for_mouse(int button,
                                      int modifiers,
                                      const QString& context) const -> QStringList {
  QStringList exact;
  QStringList unmodified;
  const int masked = modifiers & kModifierMask;

  for (const ActionSpec& spec : catalog()) {
    if (!contexts_overlap(spec.context, context)) {
      continue;
    }
    for (int slot = 0; slot < kSlotCount; ++slot) {
      const Chord chord = chord_for(spec.id, slot);
      if (chord.mouse_button == 0 || chord.mouse_button != button) {
        continue;
      }
      QStringList& bucket = chord.modifiers == masked ? exact : unmodified;
      if (chord.modifiers != masked && chord.modifiers != 0) {
        continue;
      }
      if (bucket.contains(spec.id)) {
        continue;
      }
      if (spec.contextual) {
        bucket.prepend(spec.id);
      } else {
        bucket.append(spec.id);
      }
    }
  }

  if (!exact.isEmpty()) {
    return exact;
  }
  return unmodified;
}

auto InputBindings::canonical_key_for(const QString& action_id) const -> int {
  const ActionSpec* spec = spec_for(action_id);
  if (spec == nullptr) {
    return 0;
  }
  return parse(spec->default_shortcut).key;
}

auto InputBindings::control_group_of(const QString& action_id) -> int {
  const QLatin1String prefix(kControlGroupPrefix);
  if (!action_id.startsWith(prefix)) {
    return 0;
  }
  bool ok = false;
  const int group = action_id.mid(prefix.size()).toInt(&ok);
  return ok && group >= 1 && group <= kControlGroupCount ? group : 0;
}

auto InputBindings::digit_row_key(int key, quint32 native_scan_code) -> int {
  if (key >= Qt::Key_0 && key <= Qt::Key_9) {
    return key;
  }
#if defined(Q_OS_WIN)
  constexpr quint32 k_first_digit_scan_code = 2;
#elif defined(Q_OS_MACOS)
  constexpr quint32 k_first_digit_scan_code = 0;
#else
  constexpr quint32 k_first_digit_scan_code = 10;
#endif
  if (k_first_digit_scan_code != 0 && native_scan_code >= k_first_digit_scan_code &&
      native_scan_code < k_first_digit_scan_code + 10) {
    const auto offset = static_cast<int>(native_scan_code - k_first_digit_scan_code);
    return offset == 9 ? Qt::Key_0 : Qt::Key_1 + offset;
  }
  for (const auto& entry : k_shifted_digits) {
    if (entry.symbol == key) {
      return entry.digit;
    }
  }
  return key;
}

auto InputBindings::grave_row_key(int key, quint32 native_scan_code) -> int {
#if defined(Q_OS_WIN)
  constexpr quint32 k_grave_scan_code = 41;
#elif defined(Q_OS_MACOS)
  constexpr quint32 k_grave_scan_code = 0;
#else
  constexpr quint32 k_grave_scan_code = 49;
#endif
  const bool grave_position =
      k_grave_scan_code != 0 && native_scan_code == k_grave_scan_code;
  return grave_position || key == Qt::Key_AsciiTilde ? Qt::Key_QuoteLeft : key;
}

auto InputBindings::is_modifier_key(int key) -> bool {
  for (const auto& entry : k_bare_modifier_keys) {
    if (key == entry.key) {
      return true;
    }
  }
  return false;
}

auto InputBindings::encode_key(int key, int modifiers) -> QString {
  if (key == 0) {
    return {};
  }
  Chord chord;
  chord.key = key;

  chord.modifiers = is_modifier_key(key) ? 0 : (modifiers & kModifierMask);
  return format(chord);
}

auto InputBindings::encode_mouse(int button, int modifiers) -> QString {
  if (button == 0) {
    return {};
  }
  Chord chord;
  chord.mouse_button = button;
  chord.modifiers = modifiers & kModifierMask;
  return format(chord);
}

auto InputBindings::format(const Chord& chord) -> QString {
  if (!chord.is_valid()) {
    return {};
  }

  if (chord.mouse_button != 0) {
    for (const auto& entry : k_button_names) {
      if (chord.mouse_button == static_cast<int>(entry.button)) {
        return modifiers_to_string(chord.modifiers) + QString::fromLatin1(entry.name);
      }
    }
    return {};
  }

  for (const auto& entry : k_bare_modifier_keys) {
    if (chord.key == entry.key) {
      return QString::fromLatin1(entry.name);
    }
  }

  const QString text = sequence_from_combined(chord.key | chord.modifiers)
                           .toString(QKeySequence::PortableText);
  return text;
}

auto InputBindings::parse(const QString& shortcut) -> Chord {
  Chord chord;
  const QString text = shortcut.trimmed();
  if (text.isEmpty() ||
      text.compare(QLatin1String(kUnboundToken), Qt::CaseInsensitive) == 0) {
    return chord;
  }

  const int mouse_index = text.indexOf(QLatin1String("Mouse"), 0, Qt::CaseInsensitive);
  if (mouse_index >= 0) {
    const QString button_text = text.mid(mouse_index).trimmed();
    for (const auto& entry : k_button_names) {
      if (button_text.compare(QLatin1String(entry.name), Qt::CaseInsensitive) == 0) {
        chord.mouse_button = entry.button;
        chord.modifiers = modifiers_from_string(text.left(mouse_index));
        return chord;
      }
    }
    return {};
  }

  for (const auto& entry : k_bare_modifier_keys) {
    if (text.compare(QLatin1String(entry.name), Qt::CaseInsensitive) == 0) {
      chord.key = entry.key;
      return chord;
    }
  }

  const int combined = key_combination_to_int(
      QKeySequence::fromString(text, QKeySequence::PortableText));
  if (combined == 0) {
    return {};
  }
  chord.key = combined & ~kModifierMask;
  chord.modifiers = combined & kModifierMask;
  if (chord.key == 0 || chord.key == Qt::Key_unknown) {
    return {};
  }
  return chord;
}

auto InputBindings::describe(const QString& shortcut) -> QString {
  const Chord chord = parse(shortcut);
  if (!chord.is_valid()) {
    return tr("Unbound");
  }
  if (chord.mouse_button != 0) {
    for (const auto& entry : k_button_names) {
      if (chord.mouse_button == static_cast<int>(entry.button)) {
        return modifiers_to_string(chord.modifiers) + tr(entry.name);
      }
    }
    return shortcut;
  }
  for (const auto& entry : k_bare_modifier_keys) {
    if (chord.key == entry.key) {
      return shortcut;
    }
  }
  return sequence_from_combined(chord.key | chord.modifiers)
      .toString(QKeySequence::NativeText);
}
