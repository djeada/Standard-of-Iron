import QtQuick 2.15
import QtTest 1.15
import StandardOfIron.Core 1.0
import "../../../ui/qml"

TestCase {
    id: testCase

    name: "CommanderInputCapture"

    QtObject {
        id: windowState
        property bool active: true
        property bool simulation_suspended: false
    }

    QtObject {
        id: commanderStub
        property int down: 0
        property int up: 0
        property int lastKey: 0
        property int releasedAll: 0
        property bool equipment_open: false
        property bool locked: false
        property int switched: 0
        property int heavy: 0
        property int dodges: 0
        property int rides: 0

        function ride() {
            rides++;
        }

        function lock_active() {
            return locked;
        }

        function switch_lock_target(side) {
            switched += side;
        }

        property bool driversNear: false
        property string pace: ""

        function battle_order(order) {
            return 0;
        }

        function hail_wagons(called) {
            pace = driversNear ? called : "";
            return driversNear;
        }

        function heavy_action() {
            heavy++;
        }

        function dodge() {
            dodges++;
        }

        function secondary_action_down() {
            down++;
        }

        function secondary_action_up() {
            up++;
        }

        function primary_action_down() {
            down++;
        }

        function primary_action_up() {
            up++;
        }

        function key_down(key, modifiers) {
            lastKey = key;
            down++;
        }

        function key_up(key, modifiers) {
            lastKey = key;
            up++;
        }

        function release_input() {
            releasedAll++;
        }
    }

    CommanderInputLayer {
        id: input
        commander: commanderStub
        mainWindowRef: windowState
        active: true
    }

    function init() {
        windowState.simulation_suspended = false;
        commanderStub.down = 0;
        commanderStub.up = 0;
        commanderStub.lastKey = 0;
        commanderStub.releasedAll = 0;
        commanderStub.equipment_open = false;
        commanderStub.locked = false;
        commanderStub.switched = 0;
        commanderStub.heavy = 0;
        commanderStub.dodges = 0;
    }

    function cleanup() {
        input.release_actions();
    }

    function test_a_shout_reaches_the_wagon_drivers() {
        var press = {
            "isAutoRepeat": false
        };
        commanderStub.driversNear = true;
        input.shout_battle_order("hold", "Hold the line!", press);
        compare(commanderStub.pace, "halt");
        input.shout_battle_order("charge", "Charge!", press);
        compare(commanderStub.pace, "hurry");
        input.shout_battle_order("advance", "Advance!", press);
        compare(commanderStub.pace, "walk");
        commanderStub.driversNear = false;
        input.shout_battle_order("hold", "Hold the line!", press);
        compare(commanderStub.pace, "");
    }

    function test_one_key_gets_him_on_an_animal_and_off_it() {
        var press = {
            "isAutoRepeat": false
        };
        commanderStub.rides = 0;
        verify(input.perform_action("commander.ride", press));
        compare(commanderStub.rides, 1);
        verify(input.perform_action("commander.ride", {
                    "isAutoRepeat": true
                }));
        compare(commanderStub.rides, 1, "a key held down asks once");
    }

    function test_the_cursor_shows_while_the_bag_is_open() {
        verify(input.cursor_hidden, "the pointer turns his view");
        commanderStub.equipment_open = true;
        verify(!input.cursor_hidden, "the bag needs a pointer to click with");
        commanderStub.equipment_open = false;
        verify(input.cursor_hidden);
    }

    function test_modifier_change_does_not_swallow_release() {
        input.handle_mouse(Qt.LeftButton, Qt.NoModifier, true);
        input.handle_mouse(Qt.LeftButton, Qt.ShiftModifier, false);
        compare(commanderStub.down, 1);
        compare(commanderStub.up, 1);
    }

    function test_primary_and_alternate_share_the_same_draw() {
        var key = {
            "key": Qt.Key_Z,
            "modifiers": Qt.NoModifier,
            "isAutoRepeat": false
        };
        input.handle_mouse(Qt.LeftButton, Qt.NoModifier, true);
        verify(input.perform_action("commander.primary_action", key));
        input.handle_mouse(Qt.LeftButton, Qt.NoModifier, false);
        compare(commanderStub.down, 1);
        compare(commanderStub.up, 0);
        verify(input.handle_key_released(key));
        compare(commanderStub.up, 1);
    }

    function test_rebound_guard_and_heavy_obey_press_edges() {
        var key = {
            "key": Qt.Key_X,
            "modifiers": Qt.NoModifier,
            "isAutoRepeat": false
        };
        var repeat = Object.assign({}, key, {
                "isAutoRepeat": true
            });
        verify(input.perform_action("commander.secondary_action", key));
        verify(input.handle_key_released(repeat));
        verify(input.perform_action("commander.secondary_action", repeat));
        compare(commanderStub.down, 1);
        compare(commanderStub.up, 0);
        commanderStub.equipment_open = true;
        compare(commanderStub.up, 1);
        commanderStub.equipment_open = false;
        verify(!input.handle_key_released(key));
        verify(input.perform_action("commander.heavy_action", key));
        verify(input.perform_action("commander.heavy_action", repeat));
        compare(commanderStub.heavy, 1);
    }

    function test_rebound_jump_holds_until_the_last_release() {
        var action = "commander.jump";
        var key = {
            "key": Qt.Key_X,
            "modifiers": Qt.ShiftModifier,
            "isAutoRepeat": false
        };
        var second = Object.assign({}, key, {
                "key": Qt.Key_Space
            });
        var repeat = Object.assign({}, key, {
                "isAutoRepeat": true
            });
        verify(input.perform_action(action, key));
        compare(commanderStub.lastKey, Qt.Key_Space);
        verify(input.handle_key_released(repeat));
        verify(input.perform_action(action, repeat));
        verify(input.perform_action(action, second));
        compare(commanderStub.down, 1);
        key.modifiers = Qt.NoModifier;
        verify(input.handle_key_released(key));
        compare(commanderStub.up, 0);
        verify(input.handle_key_released(second));
        compare(commanderStub.up, 1);
        compare(commanderStub.lastKey, Qt.Key_Space);
        verify(input.perform_action(action, key));
        windowState.simulation_suspended = true;
        compare(commanderStub.releasedAll, 1);
        windowState.simulation_suspended = false;
        verify(input.perform_action(action, repeat));
        compare(commanderStub.down, 2);
        verify(!input.handle_key_released(key));
    }

    function test_side_button_can_dodge() {
        var action = "commander.dodge";
        var original = InputBindings.shortcut_for(action, 1);
        try {
            verify(InputBindings.assign(action, "Mouse Back", 1));
            input.handle_mouse(Qt.BackButton, Qt.NoModifier, true);
            input.handle_mouse(Qt.BackButton, Qt.NoModifier, false);
            compare(commanderStub.dodges, 1);
        } finally {
            if (original.length)
                InputBindings.assign(action, original, 1);
            else
                InputBindings.clear_binding(action, 1);
        }
    }

    function test_held_switch_never_turns_the_camera_after_a_target_dies() {
        var key = {
            "key": Qt.Key_Q,
            "modifiers": Qt.NoModifier,
            "isAutoRepeat": false
        };
        var repeat = Object.assign({}, key, {
                "isAutoRepeat": true
            });
        commanderStub.locked = true;
        verify(input.perform_action("commander.turn_left", key));
        verify(input.perform_action("commander.turn_left", repeat));
        compare(commanderStub.switched, -1);
        commanderStub.locked = false;
        verify(input.perform_action("commander.turn_left", repeat));
        verify(input.handle_key_released(key));
        compare(commanderStub.down, 0);
        compare(commanderStub.up, 0);
        verify(input.perform_action("commander.turn_left", key));
        compare(commanderStub.down, 1);
    }

    function test_auto_repeat_does_not_restart_or_end_movement() {
        var press = {
            "key": Qt.Key_W,
            "modifiers": Qt.NoModifier,
            "isAutoRepeat": false
        };
        var repeat = {
            "key": Qt.Key_W,
            "modifiers": Qt.NoModifier,
            "isAutoRepeat": true
        };
        verify(input.perform_action("commander.move_forward", press));
        verify(input.handle_key_released(repeat));
        verify(input.perform_action("commander.move_forward", repeat));
        compare(commanderStub.down, 1);
        compare(commanderStub.up, 0);
        verify(input.handle_key_released(press));
        compare(commanderStub.up, 1);
    }

    function test_suspend_cancels_draw_without_shooting() {
        input.handle_mouse(Qt.LeftButton, Qt.NoModifier, true);
        compare(commanderStub.down, 1);
        windowState.simulation_suspended = true;
        compare(input.pointer_owned, false);
        compare(commanderStub.releasedAll, 1);
        windowState.simulation_suspended = false;
        compare(input.pointer_owned, true);
        input.handle_mouse(Qt.LeftButton, Qt.NoModifier, false);
        compare(commanderStub.up, 0);
    }

    // The panel opened and shut again before any poll could have seen it: the
    // layer reads the commander's state, so it still learns of both changes.
    function test_quick_panel_toggle_lets_go_of_a_swing() {
        input.handle_mouse(Qt.LeftButton, Qt.NoModifier, true);
        compare(commanderStub.down, 1);
        commanderStub.equipment_open = true;
        compare(input.bag_open, true);
        compare(commanderStub.up, 1);
        commanderStub.equipment_open = false;
        compare(input.bag_open, false);
        input.handle_mouse(Qt.LeftButton, Qt.NoModifier, false);
        compare(commanderStub.up, 1);
    }

    function test_key_held_through_the_panel_walks_again_on_repeat() {
        var press = {
            "key": Qt.Key_W,
            "modifiers": Qt.NoModifier,
            "isAutoRepeat": false
        };
        var repeat = {
            "key": Qt.Key_W,
            "modifiers": Qt.NoModifier,
            "isAutoRepeat": true
        };
        verify(input.perform_action("commander.move_forward", press));
        compare(commanderStub.down, 1);
        commanderStub.equipment_open = true;
        commanderStub.equipment_open = false;
        verify(input.perform_action("commander.move_forward", repeat));
        compare(commanderStub.down, 2);
    }

    function test_page_keys_switch_equipment_tabs_without_taking_the_close_key() {
        var page = {
            "key": Qt.Key_PageDown,
            "modifiers": Qt.NoModifier,
            "isAutoRepeat": false
        };
        verify(!input.handle_bag_key(page));
        commanderStub.equipment_open = true;
        var commands = [];
        var record = function (command, dx, dy) {
            commands.push([command, dx]);
        };
        input.equipmentKey.connect(record);
        verify(input.handle_bag_key(page));
        page.key = Qt.Key_PageUp;
        verify(input.handle_bag_key(page));
        page.key = Qt.Key_Tab;
        verify(!input.handle_bag_key(page));
        input.equipmentKey.disconnect(record);
        compare(commands, [["tab", 1], ["tab", -1]]);
    }

    function test_rebound_bag_key_never_discards_the_selected_item() {
        var action = "commander.equipment_bag";
        var original = InputBindings.shortcut_for(action);
        var press = {
            "key": Qt.Key_Delete,
            "modifiers": Qt.NoModifier,
            "isAutoRepeat": false
        };
        commanderStub.equipment_open = true;
        try {
            verify(InputBindings.assign(action, "Delete", 0));
            verify(!input.handle_bag_key(press));
        } finally {
            InputBindings.assign(action, original, 0);
        }
    }
}
