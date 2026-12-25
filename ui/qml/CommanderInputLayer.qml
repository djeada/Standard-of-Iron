import QtQuick 2.15
import StandardOfIron 1.0
import StandardOfIron.Core 1.0
import StandardOfIron.Design 1.0 as Design

Item {
    id: root

    property var commander: null
    property var gameView
    property var mainWindowRef
    property bool active: false

    // Map physical keys and mouse buttons to the action they began. Either
    // binding can keep a hold alive, even if the modifiers change mid-press.
    property var held_keys: ({})
    readonly property real zoom_step: 0.1
    readonly property bool pointer_owned: root.active && (!root.mainWindowRef || (root.mainWindowRef.active && !root.mainWindowRef.simulation_suspended))
    // While the equipment panel is open the cursor is the player's: clicks go
    // to the panel, not to the sword arm. The commander owns that state and
    // this only reads it, so there is no copy here to fall out of step. The
    // commander also takes the pointer away while the panel is open and gives
    // it back when it shuts; this layer only says whether it wants the pointer
    // at all (pointer_owned), never when the panel is in the way.
    readonly property bool bag_open: root.commander !== null && root.commander.equipment_open === true
    // The mouse turns his head, so there is no cursor to see. Whoever hides
    // the cursor asks this.
    readonly property bool cursor_hidden: root.pointer_owned && !root.bag_open

    signal inputCaptured
    signal cycleWatchTarget
    // The open equipment panel's keys: "tab", "navigate", "equip", "drop".
    signal equipmentKey(string command, int dx, int dy)

    // While the equipment panel is open the keyboard is the panel's: the
    // movement keys and arrows walk its selection, Enter equips, Delete
    // drops, Escape closes it. Nothing reaches the commander's body.
    function handle_bag_key(event) {
        if (!root.pointer_owned || !root.bag_open)
            return false;
        // A rebound bag or pickup key still belongs to the commander. In
        // particular, it must never buy or discard the selected weapon.
        var actions = InputBindings.actions_for_key(event.key, event.modifiers, "commander");
        if (actions.indexOf("commander.equipment_bag") >= 0 || actions.indexOf("commander.take_weapon") >= 0)
            return false;
        switch (event.key) {
        case Qt.Key_PageUp:
        case Qt.Key_PageDown:
            if (!event.isAutoRepeat)
                root.equipmentKey("tab", event.key === Qt.Key_PageUp ? -1 : 1, 0);
            return true;
        case Qt.Key_Up:
            root.equipmentKey("navigate", 0, -1);
            return true;
        case Qt.Key_Down:
            root.equipmentKey("navigate", 0, 1);
            return true;
        case Qt.Key_Left:
            root.equipmentKey("navigate", -1, 0);
            return true;
        case Qt.Key_Right:
            root.equipmentKey("navigate", 1, 0);
            return true;
        case Qt.Key_Return:
        case Qt.Key_Enter:
        case Qt.Key_Space:
            if (!event.isAutoRepeat)
                root.equipmentKey("equip", 0, 0);
            return true;
        case Qt.Key_Delete:
        case Qt.Key_Backspace:
            if (!event.isAutoRepeat)
                root.equipmentKey("drop", 0, 0);
            return true;
        case Qt.Key_Escape:
            root.commander.close_equipment_bag();
            return true;
        }
        for (var i = 0; i < actions.length; ++i) {
            switch (actions[i]) {
            case "commander.move_forward":
                root.equipmentKey("navigate", 0, -1);
                return true;
            case "commander.move_back":
                root.equipmentKey("navigate", 0, 1);
                return true;
            case "commander.strafe_left":
            case "commander.turn_left":
                root.equipmentKey("navigate", -1, 0);
                return true;
            case "commander.strafe_right":
            case "commander.turn_right":
                root.equipmentKey("navigate", 1, 0);
                return true;
            }
        }
        return false;
    }

    function scene_center() {
        return root.mapToItem(null, root.width * 0.5, root.height * 0.5);
    }

    function center_mouse() {
        if (!root.pointer_owned || root.commander === null || !root.commander.center_mouse)
            return;
        var center = scene_center();
        root.commander.center_mouse(center.x, center.y);
    }

    function sync_pointer() {
        if (root.commander === null)
            return;
        if (root.pointer_owned)
            root.center_mouse();
        else if (root.commander.release_pointer)
            root.commander.release_pointer();
    }

    function is_held(actionId) {
        for (var key in held_keys) {
            if (held_keys[key] === actionId)
                return true;
        }
        return false;
    }

    function begin_hold(actionId, event) {
        var alreadyDown = is_held(actionId);
        held_keys[event.key] = actionId;
        if (alreadyDown)
            return true;
        if (actionId === "commander.primary_action") {
            if (commander.primary_action_down)
                commander.primary_action_down();
        } else if (actionId === "commander.secondary_action") {
            if (commander.secondary_action_down)
                commander.secondary_action_down();
        } else {
            var canonical = InputBindings.canonical_key_for(actionId);
            if (canonical !== 0 && commander.key_down)
                commander.key_down(canonical, event.modifiers);
        }
        return true;
    }

    function release_actions() {
        if (root.commander !== null && root.commander.close_equipment_bag)
            root.commander.close_equipment_bag();
        if (root.commander !== null && root.commander.release_input)
            root.commander.release_input();
        root.held_keys = ({});
    }

    function is_locomotion(actionId) {
        switch (actionId) {
        case "commander.move_forward":
        case "commander.move_back":
        case "commander.strafe_left":
        case "commander.strafe_right":
        case "commander.turn_left":
        case "commander.turn_right":
        case "commander.sprint":
            return true;
        }
        return false;
    }

    function perform_action(actionId, event) {
        if (!root.pointer_owned || root.commander === null)
            return false;
        // A repeat of a movement key nobody is tracking is a key still held
        // from before the panel took the keyboard: it walks him again rather
        // than waiting for a release and a fresh press.
        if (root.held_keys[event.key] !== undefined || (event.isAutoRepeat && !is_locomotion(actionId)))
            return true;
        if (root.bag_open) {
            if (actionId === "commander.ability_vanguard_rush" || actionId === "commander.ability_second_wind") {
                root.commander.select_weapon(actionId === "commander.ability_vanguard_rush");
                return true;
            }
            // Only closing the panel and taking from the ground act while it
            // is open; every other command waits until it is put away.
            if (actionId !== "commander.equipment_bag" && actionId !== "commander.take_weapon")
                return true;
        }
        if ((actionId === "commander.turn_left" || actionId === "commander.turn_right") && root.commander.lock_active && root.commander.lock_active()) {
            // Consume repeats through key-up, even if the lock is lost.
            root.held_keys[event.key] = "";
            if (!event.isAutoRepeat)
                root.commander.switch_lock_target(actionId === "commander.turn_left" ? -1 : 1);
            return true;
        }
        if (is_locomotion(actionId) || actionId === "commander.primary_action" || actionId === "commander.secondary_action")
            return begin_hold(actionId, event);
        switch (actionId) {
        case "commander.heavy_action":
            if (root.commander.heavy_action)
                root.commander.heavy_action();
            return true;
        case "commander.dodge":
            if (root.commander.dodge)
                root.commander.dodge();
            return true;
        case "commander.jump":
            return begin_hold(actionId, event);
        case "commander.next_watch_target":
            root.cycleWatchTarget();
            return true;
        case "commander.cycle_lock_on":
            if (root.commander.toggle_lock_on)
                root.commander.toggle_lock_on();
            return true;
        case "commander.ability_vanguard_rush":
            if (root.commander.vanguard_rush)
                root.commander.vanguard_rush();
            return true;
        case "commander.ability_second_wind":
            if (root.commander.second_wind)
                root.commander.second_wind();
            return true;
        case "commander.ability_aura":
            if (root.commander.trigger_aura)
                root.commander.trigger_aura();
            return true;
        case "commander.special_action":
            if (root.commander.special_action)
                root.commander.special_action();
            return true;
        case "commander.rally":
            if (root.commander.trigger_rally)
                root.commander.trigger_rally();
            return true;
        case "commander.toggle_weapon":
            if (root.commander.status) {
                var st = root.commander.status();
                if (st && st.can_switch_weapon === false) {
                    Design.UiSound.warning();
                    Design.Notifications.ambient(qsTr("No secondary weapon carried"));
                    return true;
                }
            }
            if (root.commander.toggle_weapon_stance)
                root.commander.toggle_weapon_stance();
            return true;
        case "commander.equipment_bag":
            if (root.commander.toggle_equipment_bag) {
                root.commander.toggle_equipment_bag();
            }
            return true;
        case "commander.take_weapon":
            if (root.commander.take_weapon)
                root.commander.take_weapon();
            return true;
        case "commander.ride":
            if (root.commander.ride)
                root.commander.ride();
            return true;
        case "commander.toggle_camera_mode":
            if (root.commander.toggle_camera_mode)
                root.commander.toggle_camera_mode();
            return true;
        case "commander.order_follow":
            return root.shout_battle_order("follow", qsTr("Form on me!"), event);
        case "commander.order_charge":
            return root.shout_battle_order("charge", qsTr("Charge!"), event);
        case "commander.order_hold":
            return root.shout_battle_order("hold", qsTr("Hold the line!"), event);
        case "commander.order_advance":
            return root.shout_battle_order("advance", qsTr("Advance and engage!"), event);
        }
        return false;
    }

    function shout_battle_order(order, shout, event) {
        if (event.isAutoRepeat || !root.commander.battle_order)
            return true;
        var squads = root.commander.battle_order(order);
        // The drivers of a convoy know the same shouts.
        var pace = order === "hold" ? "halt" : order === "charge" ? "hurry" : "walk";
        var drivers = !!root.commander.hail_wagons && root.commander.hail_wagons(pace);
        if (squads === 0 && drivers) {
            Design.UiSound.activate();
            Design.Notifications.ambient(qsTr("%1 The drivers answer.").arg(shout));
        } else if (squads > 0) {
            Design.UiSound.activate();
            Design.Notifications.ambient(squads === 1 ? qsTr("%1 One squad answers.").arg(shout) : qsTr("%1 %2 squads answer.").arg(shout).arg(squads));
        } else {
            Design.UiSound.warning();
            Design.Notifications.ambient(qsTr("No squads within earshot"));
        }
        return true;
    }

    function handle_key_released(event) {
        var actionId = root.held_keys[event.key];
        if (actionId === undefined)
            return false;
        if (event.isAutoRepeat)
            return true;
        delete root.held_keys[event.key];
        if (!actionId || !commander || is_held(actionId))
            return true;
        if (actionId === "commander.primary_action") {
            if (commander.primary_action_up)
                commander.primary_action_up();
        } else if (actionId === "commander.secondary_action") {
            if (commander.secondary_action_up)
                commander.secondary_action_up();
        } else {
            var canonical = InputBindings.canonical_key_for(actionId);
            if (canonical !== 0 && commander.key_up)
                commander.key_up(canonical, event.modifiers);
        }
        return true;
    }

    function handle_mouse(button, modifiers, pressed) {
        if (!root.pointer_owned || root.commander === null)
            return;
        var event = {
            "key": "mouse." + button,
            "modifiers": modifiers,
            "isAutoRepeat": false
        };
        if (!pressed) {
            root.handle_key_released(event);
            return;
        }
        var candidates = InputBindings.actions_for_mouse(button, modifiers, "commander");
        for (var i = 0; i < candidates.length; ++i) {
            var handled = root.gameView && root.gameView.dispatch_key_action ? root.gameView.dispatch_key_action(candidates[i], event) : root.perform_action(candidates[i], event);
            if (handled)
                return;
        }
    }

    enabled: pointer_owned
    visible: pointer_owned
    z: 20
    onPointer_ownedChanged: {
        if (!pointer_owned) {
            root.release_actions();
        } else {
            if (root.gameView)
                root.gameView.forceActiveFocus();
            root.inputCaptured();
        }
        root.sync_pointer();
    }
    // Every change of the panel, from any source, passes through here: a held
    // swing is let go when it opens, and the game view takes the keyboard back
    // when it shuts.
    onBag_openChanged: {
        if (root.bag_open) {
            var keys = Object.keys(root.held_keys);
            for (var i = 0; i < keys.length; ++i)
                root.handle_key_released({
                        "key": keys[i],
                        "modifiers": Qt.NoModifier,
                        "isAutoRepeat": false
                    });
        } else if (root.pointer_owned && root.gameView)
            root.gameView.forceActiveFocus();
    }
    onWidthChanged: center_mouse()
    onHeightChanged: center_mouse()
    Component.onCompleted: {
        if (pointer_owned && root.gameView)
            root.gameView.forceActiveFocus();
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton | Qt.BackButton | Qt.ForwardButton
        cursorShape: root.cursor_hidden ? Qt.BlankCursor : Qt.ArrowCursor
        hoverEnabled: true
        preventStealing: true
        onEntered: {
            root.inputCaptured();
            root.center_mouse();
        }
        onPositionChanged: function (mouse) {
            root.inputCaptured();
            mouse.accepted = true;
        }
        onWheel: function (w) {
            var notches = w.angleDelta.y / 120;
            if (!root.bag_open && notches !== 0)
                UiPreferences.commanderCameraDistance = UiPreferences.commanderCameraDistance - notches * root.zoom_step;
            w.accepted = true;
        }
        onPressed: function (mouse) {
            if (typeof root.gameView !== 'undefined')
                root.gameView.forceActiveFocus();
            root.inputCaptured();
            mouse.accepted = true;
            if (root.bag_open) {
                // A click beside the open panel puts it away.
                root.commander.close_equipment_bag();
                return;
            }
            root.handle_mouse(mouse.button, mouse.modifiers, true);
        }
        onReleased: function (mouse) {
            if (root.bag_open)
                return;
            root.handle_mouse(mouse.button, mouse.modifiers, false);
            mouse.accepted = true;
        }
        onCanceled: root.release_actions()
    }
}
