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

    property var held_keys: ({})
    property var held_buttons: ({})
    readonly property real zoom_step: 0.1
    readonly property bool pointer_owned: root.active && (!root.mainWindowRef || (root.mainWindowRef.active && !root.mainWindowRef.simulation_suspended))
    // While the equipment panel is open the cursor is the player's: the view
    // stops turning and clicks go to the panel, not to the sword arm.
    property bool bag_open: false
    readonly property bool looking: pointer_owned && !bag_open

    function refresh_bag_open() {
        root.bag_open = root.commander !== null && root.commander.equipment_bag_open ? root.commander.equipment_bag_open() === true : false;
    }

    signal inputCaptured
    // The open equipment panel's keys: "navigate" with a step, "equip", "drop".
    signal equipmentKey(string command, int dx, int dy)

    // While the equipment panel is open the keyboard is the panel's: the
    // movement keys and arrows walk its selection, Enter equips, Delete
    // drops, Escape closes it. Nothing reaches the commander's body.
    function handle_bag_key(event) {
        if (!root.pointer_owned || root.commander === null || !root.commander.equipment_bag_open || !root.commander.equipment_bag_open())
            return false;
        switch (event.key) {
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
            if (root.commander.close_equipment_bag)
                root.commander.close_equipment_bag();
            root.refresh_bag_open();
            return true;
        }
        var actions = InputBindings.actions_for_key(event.key, event.modifiers, "commander");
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
        if (!root.looking || root.commander === null || !root.commander.center_mouse)
            return;
        var center = scene_center();
        root.commander.center_mouse(center.x, center.y);
    }

    function sync_pointer() {
        if (root.commander === null)
            return;
        if (root.looking)
            root.center_mouse();
        else if (root.commander.release_pointer)
            root.commander.release_pointer();
    }

    // Lets go of a held attack or guard, so opening the panel mid-swing does
    // not leave the arm raised.
    function release_held_buttons() {
        for (var button in root.held_buttons) {
            var held = root.held_buttons[button];
            if (held === "commander.primary_action" && root.commander.primary_action_up)
                root.commander.primary_action_up();
            else if (held === "commander.secondary_action" && root.commander.secondary_action_up)
                root.commander.secondary_action_up();
        }
        root.held_buttons = ({});
    }

    function release_actions() {
        if (root.commander !== null && root.commander.close_equipment_bag)
            root.commander.close_equipment_bag();
        root.bag_open = false;
        if (root.commander !== null && root.commander.release_input)
            root.commander.release_input();
        root.held_keys = ({});
        root.held_buttons = ({});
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
        if (event.isAutoRepeat)
            return true;
        if (root.commander.equipment_bag_open && root.commander.equipment_bag_open()) {
            if (actionId === "commander.ability_vanguard_rush" || actionId === "commander.ability_second_wind") {
                root.commander.select_weapon(actionId === "commander.ability_vanguard_rush");
                return true;
            }
            // Only closing the panel and taking from the ground act while it
            // is open; every other command waits until it is put away.
            if (actionId !== "commander.equipment_bag" && actionId !== "commander.take_weapon")
                return true;
        }
        if ((actionId === "commander.turn_left" || actionId === "commander.turn_right") && root.held_keys[event.key] === undefined && root.commander.lock_active && root.commander.lock_active()) {
            root.commander.switch_lock_target(actionId === "commander.turn_left" ? -1 : 1);
            return true;
        }
        if (is_locomotion(actionId)) {
            var canonical = InputBindings.canonical_key_for(actionId);
            if (canonical !== 0 && root.commander.key_down) {
                root.held_keys[event.key] = actionId;
                root.commander.key_down(canonical, event.modifiers);
                return true;
            }
            return false;
        }
        switch (actionId) {
        case "commander.dodge":
            if (root.commander.dodge)
                root.commander.dodge();
            return true;
        case "commander.jump":
            if (root.commander.jump)
                root.commander.jump();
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
                root.release_held_buttons();
                root.commander.toggle_equipment_bag();
                root.refresh_bag_open();
            }
            return true;
        case "commander.take_weapon":
            if (root.commander.take_weapon)
                root.commander.take_weapon();
            return true;
        case "commander.toggle_camera_mode":
            if (root.commander.toggle_camera_mode)
                root.commander.toggle_camera_mode();
            return true;
        }
        return false;
    }

    function handle_key_released(event) {
        var actionId = root.held_keys[event.key];
        if (actionId === undefined)
            return false;
        if (!event.isAutoRepeat) {
            delete root.held_keys[event.key];
            var canonical = InputBindings.canonical_key_for(actionId);
            if (canonical !== 0 && root.commander !== null && root.commander.key_up)
                root.commander.key_up(canonical, event.modifiers);
        }
        return true;
    }

    function handle_mouse(button, modifiers, pressed) {
        if (!root.pointer_owned || root.commander === null)
            return;
        if (!pressed) {
            var held = root.held_buttons[button];
            delete root.held_buttons[button];
            if (held === "commander.primary_action" && root.commander.primary_action_up)
                root.commander.primary_action_up();
            else if (held === "commander.secondary_action" && root.commander.secondary_action_up)
                root.commander.secondary_action_up();
            return;
        }
        var candidates = InputBindings.actions_for_mouse(button, modifiers, "commander");
        for (var i = 0; i < candidates.length; ++i) {
            switch (candidates[i]) {
            case "commander.primary_action":
                if (root.commander.primary_action_down) {
                    root.held_buttons[button] = candidates[i];
                    root.commander.primary_action_down();
                }
                return;
            case "commander.heavy_action":
                if (root.commander.heavy_action)
                    root.commander.heavy_action();
                return;
            case "commander.secondary_action":
                if (root.commander.secondary_action_down) {
                    root.held_buttons[button] = candidates[i];
                    root.commander.secondary_action_down();
                }
                return;
            }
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
    onBag_openChanged: {
        root.sync_pointer();
        if (!root.bag_open && root.pointer_owned && root.gameView)
            root.gameView.forceActiveFocus();
    }
    onWidthChanged: center_mouse()
    onHeightChanged: center_mouse()
    Component.onCompleted: {
        if (pointer_owned && root.gameView)
            root.gameView.forceActiveFocus();
    }

    // The panel can be shut from its own close button or by the game leaving
    // commander mode, so its state is read back rather than only tracked.
    Timer {
        interval: 120
        repeat: true
        running: root.pointer_owned
        onTriggered: root.refresh_bag_open()
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
        cursorShape: root.bag_open ? Qt.ArrowCursor : Qt.BlankCursor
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
            if (notches !== 0)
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
                if (root.commander.close_equipment_bag)
                    root.commander.close_equipment_bag();
                root.refresh_bag_open();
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
