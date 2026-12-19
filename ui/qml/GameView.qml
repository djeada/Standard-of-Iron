import QtQuick 2.15
import QtQuick.Controls 2.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0
import StandardOfIron.Views 1.0

Item {
    id: game_view

    property bool is_paused: false
    readonly property bool commander_pointer_owned: commanderLayer.pointer_owned
    readonly property bool renderer_ready: renderArea.rendererReady
    property real game_speed: 1
    property real saved_rts_speed: 0
    property string cursor_mode: "normal"
    property bool is_placing_formation: false
    property bool is_placing_construction: false
    property bool construction_preview_active: typeof game !== 'undefined' && game.placement.construction_preview_active
    property bool construction_preview_valid: typeof game !== 'undefined' && game.placement.construction_preview_valid
    property string construction_preview_reason: typeof game !== 'undefined' ? game.placement.construction_preview_reason : ""
    property var pressed_keys: ({})
    property var pan_axis: ({})
    property int last_recalled_group: 0
    property real last_recalled_at: 0
    property int group_notice_id: 0

    readonly property bool camera_pan_active: renderArea.key_pan_count > 0 || renderArea.mouse_pan_active
    readonly property bool replay_active: typeof game !== "undefined" && game.setup.replay.active
    readonly property bool replay_free_camera: replay_active && !game.setup.replay.following_view && !game.is_loading
    readonly property bool command_input_suspended: replay_active || (typeof mainWindow !== 'undefined' && mainWindow.simulation_suspended) || (typeof game !== 'undefined' && game.victory_state !== "")

    onReplay_free_cameraChanged: reset_rts_pan_keys()

    onConstruction_preview_activeChanged: {
        if (cursorLayer)
            cursorLayer.refresh_construction_glyphs();
    }

    onConstruction_preview_validChanged: {
        if (cursorLayer)
            cursorLayer.refresh_construction_glyphs();
    }

    onIs_placing_constructionChanged: {
        if (cursorLayer)
            cursorLayer.refresh_construction_glyphs();
    }

    readonly property bool chat_available: typeof game !== "undefined" && !!game.setup.multiplayer && game.setup.multiplayer.state.phase === "playing"

    signal chat_requested
    signal map_clicked(real x, real y)
    signal unit_selected(int unitId)
    signal area_selected(real x1, real y1, real x2, real y2)

    function set_paused(paused) {
        is_paused = paused;
        if (typeof game !== 'undefined' && game.set_paused)
            game.set_paused(paused);
    }

    function set_game_speed(speed) {
        game_speed = speed;
        if (typeof game !== 'undefined' && game.set_game_speed)
            game.set_game_speed(speed);
    }

    function issue_command(command) {
    }

    function action_enabled(actionId) {
        if (typeof game === 'undefined' || !game.orders.action_states)
            return false;
        var states = game.orders.action_states();
        var state = states ? states[actionId] : null;
        return state && state.enabled === true;
    }

    function input_context() {
        return is_commander_mode() ? "commander" : "rts";
    }

    function begin_pan_action(actionId, e) {
        if (e.isAutoRepeat || pan_axis[actionId])
            return;
        pan_axis[actionId] = true;
        pressed_keys[e.key] = actionId;
        renderArea.key_pan_count += 1;
    }

    function end_pan_action(actionId) {
        if (!pan_axis[actionId])
            return;
        delete pan_axis[actionId];
        renderArea.key_pan_count = Math.max(0, renderArea.key_pan_count - 1);
        if (!any_pan_held()) {
            if (keyPanTimer.running)
                keyPanTimer.stop();
        }
    }

    function any_pan_held() {
        for (var held in pan_axis) {
            if (pan_axis[held])
                return true;
        }
        return false;
    }

    function ensure_pan_timer_running() {
        if (!keyPanTimer.running)
            keyPanTimer.start();
    }

    function is_commander_mode() {
        return !replay_active && typeof game !== 'undefined' && game.commander.mode_state === "active";
    }

    function is_commander_rally_placement() {
        return cursor_mode === "place_commander_rally";
    }

    function is_barracks_rally_placement() {
        return cursor_mode === "place_barracks_rally";
    }

    function is_rally_placement() {
        return is_commander_rally_placement() || is_barracks_rally_placement();
    }

    function cancel_rally_placement() {
        if (typeof game === 'undefined')
            return;
        if (is_commander_rally_placement()) {
            if (game.commander.cancel_flag_rally)
                game.commander.cancel_flag_rally();
        } else if (is_barracks_rally_placement()) {
            if (game.commander.cancel_barracks_rally)
                game.commander.cancel_barracks_rally();
        }
    }

    function reset_rts_pan_keys() {
        pressed_keys = ({});
        pan_axis = ({});
        if (keyPanTimer.running)
            keyPanTimer.stop();
        if (typeof renderArea !== 'undefined')
            renderArea.key_pan_count = 0;
    }

    function select_formation_intent_slot(slot_index) {
        if (typeof game === 'undefined' || !game.placement.set_formation_intent)
            return;
        var intents = game.placement.formation_intents;
        if (slot_index < 0 || slot_index >= intents.length)
            return;
        var intent_id = intents[slot_index];
        if (game.placement.formation_intent_unavailable_reason && game.placement.formation_intent_unavailable_reason(intent_id).length > 0)
            return;
        game.placement.set_formation_intent(intent_id);
    }

    function perform_control_group(group, event) {
        if (event.isAutoRepeat)
            return true;
        if (!game.orders.assign_control_group || !game.orders.recall_control_group)
            return false;
        if ((event.modifiers & Qt.ControlModifier) !== 0) {
            var count = game.orders.assign_control_group(group);
            last_recalled_group = 0;
            if (group_notice_id > 0)
                Design.Notifications.dismiss(group_notice_id);
            group_notice_id = Design.Notifications.ambient(count > 0 ? qsTr("Group %1 holds %n unit(s)", "", count).arg(group) : qsTr("Group %1 cleared").arg(group));
            return true;
        }
        var additive = (event.modifiers & Qt.ShiftModifier) !== 0;
        var now = Date.now();
        var double_tap = !additive && last_recalled_group === group && now - last_recalled_at <= Qt.styleHints.mouseDoubleClickInterval;
        if (!game.orders.recall_control_group(group, additive)) {
            last_recalled_group = 0;
            return true;
        }
        if (double_tap) {
            last_recalled_group = 0;
            if (game.camera.center_on_selection)
                game.camera.center_on_selection();
            return true;
        }
        last_recalled_group = additive ? 0 : group;
        last_recalled_at = now;
        return true;
    }

    function perform_global_action(actionId, event) {
        if (event.isAutoRepeat)
            return true;
        switch (actionId) {
        case "global.toggle_control_mode":
            reset_rts_pan_keys();
            if (game.commander.toggle_mode)
                game.commander.toggle_mode();
            return true;
        case "global.menu":
            if (typeof mainWindow === 'undefined')
                return false;
            return mainWindow.request_menu_toggle();
        case "global.quicksave":
            if (game.saves.quicksave)
                game.saves.quicksave();
            return true;
        case "global.quickload":
            if (typeof mainWindow === 'undefined')
                return false;
            return mainWindow.request_quickload();
        case "global.chat":
            if (!chat_available)
                return false;
            // The releases of held keys will go to the message line.
            reset_rts_pan_keys();
            chat_requested();
            return true;
        }
        return false;
    }

    function perform_rts_action(actionId, event) {
        var shiftHeld = (event.modifiers & Qt.ShiftModifier) !== 0;
        var yawStep = shiftHeld ? 8 : 4;
        var inputStep = shiftHeld ? 2 : 1;
        var zoomStep = shiftHeld ? 2 : 1;
        switch (actionId) {
        case "rts.pause":
            if (typeof mainWindow === 'undefined')
                return false;
            if (!event.isAutoRepeat)
                mainWindow.game_paused = !mainWindow.game_paused;
            return true;
        case "rts.order_stop":
            if (!game.has_units_selected)
                return false;
            if (game.orders.stop)
                game.orders.stop();
            return true;
        case "rts.order_attack":
            if (!game.has_units_selected || !action_enabled("attack"))
                return false;
            game.cursor_mode = "attack";
            return true;
        case "rts.order_move":
            if (!game.has_units_selected)
                return false;
            game.cursor_mode = "normal";
            return true;
        case "rts.order_patrol":
            if (!game.has_units_selected || !action_enabled("patrol"))
                return false;
            game.cursor_mode = "patrol";
            return true;
        case "rts.order_guard":
            if (!game.has_units_selected || !action_enabled("guard"))
                return false;
            game.cursor_mode = "guard";
            return true;
        case "rts.order_hold":
            if (!game.has_units_selected || !game.orders.hold)
                return false;
            game.orders.hold();
            return true;
        case "rts.order_formation":
            if (!game.has_units_selected || !game.placement.on_formation_command)
                return false;
            game.placement.on_formation_command();
            return true;
        case "rts.order_build":
            return !event.isAutoRepeat && typeof hud !== 'undefined' && hud.visible && hud.invoke_rts_command ? hud.invoke_rts_command("build") : false;
        case "rts.order_collect":
            return !event.isAutoRepeat && typeof hud !== 'undefined' && hud.visible && hud.invoke_rts_command ? hud.invoke_rts_command("collect") : false;
        case "rts.order_auto_gather":
            return !event.isAutoRepeat && typeof hud !== 'undefined' && hud.visible && hud.invoke_rts_command ? hud.invoke_rts_command("auto_gather") : false;
        case "rts.order_repair":
            return !event.isAutoRepeat && typeof hud !== 'undefined' && hud.visible && hud.invoke_rts_command ? hud.invoke_rts_command("repair") : false;
        case "rts.order_dismantle":
            return !event.isAutoRepeat && typeof hud !== 'undefined' && hud.visible && hud.invoke_rts_command ? hud.invoke_rts_command("dismantle") : false;
        case "rts.order_join":
            return !event.isAutoRepeat && typeof hud !== 'undefined' && hud.visible && hud.invoke_rts_command ? hud.invoke_rts_command("join") : false;
        case "rts.order_divide":
            return !event.isAutoRepeat && typeof hud !== 'undefined' && hud.visible && hud.invoke_rts_command ? hud.invoke_rts_command("divide") : false;
        case "rts.cycle_production_building":
            if (event.isAutoRepeat || !game.orders || !game.orders.cycle_production_building)
                return false;
            if (game.orders.cycle_production_building("") > 0) {
                if (shiftHeld && game.camera && game.camera.center_on_selection)
                    game.camera.center_on_selection();
            } else {
                Design.Notifications.ambient(qsTr("No production buildings available"));
            }
            return true;
        case "rts.camera_pan_up":
            begin_pan_action(actionId, event);
            game.camera.move(0, inputStep);
            ensure_pan_timer_running();
            return true;
        case "rts.camera_pan_down":
            begin_pan_action(actionId, event);
            game.camera.move(0, -inputStep);
            ensure_pan_timer_running();
            return true;
        case "rts.camera_pan_left":
            begin_pan_action(actionId, event);
            game.camera.move(-inputStep, 0);
            ensure_pan_timer_running();
            return true;
        case "rts.camera_pan_right":
            begin_pan_action(actionId, event);
            game.camera.move(inputStep, 0);
            ensure_pan_timer_running();
            return true;
        case "rts.camera_rotate_left":
            game.camera.yaw(-yawStep);
            return true;
        case "rts.camera_rotate_right":
            game.camera.yaw(yawStep);
            return true;
        case "rts.camera_tilt_up":
            game.camera.tilt(1, shiftHeld);
            return true;
        case "rts.camera_tilt_down":
            game.camera.tilt(-1, shiftHeld);
            return true;
        case "rts.camera_zoom_in":
            game.camera.zoom(zoomStep);
            return true;
        case "rts.camera_zoom_out":
            game.camera.zoom(-zoomStep);
            return true;
        case "rts.camera_reset":
            if (!game.camera.reset)
                return false;
            game.camera.reset();
            return true;
        case "rts.commander_rally":
            if (!action_enabled("rally") || !game.commander.start_flag_rally)
                return false;
            game.commander.start_flag_rally();
            return true;
        case "rts.select_all_troops":
            if (!game.orders.select_all_troops)
                return false;
            game.orders.select_all_troops();
            return true;
        case "rts.select_idle_builders":
            if (event.isAutoRepeat || !game.orders.select_idle_builders)
                return false;
            if (game.orders.select_idle_builders() > 0) {
                if (game.camera.center_on_selection)
                    game.camera.center_on_selection();
            } else {
                Design.Notifications.ambient(qsTr("No idle builders"));
            }
            return true;
        case "rts.center_on_selection":
            if (!event.isAutoRepeat && game.has_units_selected && game.camera.center_on_selection)
                game.camera.center_on_selection();
            return true;
        case "rts.build_rotate_left":
        case "rts.build_rotate_right":
            if (!game.placement.construction_preview_rotatable || !game.placement.construction_preview_rotatable())
                return false;
            game.placement.on_construction_scroll(actionId === "rts.build_rotate_left" ? -1 : 1);
            return true;
        }
        var group = InputBindings.control_group_of(actionId);
        if (group > 0)
            return perform_control_group(group, event);
        return false;
    }

    function perform_commander_action(actionId, event) {
        if (actionId === "commander.pause")
            return perform_rts_action("rts.pause", event);
        return commanderLayer.perform_action(actionId, event);
    }

    function dispatch_key_action(actionId, event) {
        if (replay_active) {
            if (actionId === "global.menu")
                return perform_global_action(actionId, event);
            if (actionId === "rts.pause" || (replay_free_camera && actionId.indexOf("rts.camera_") === 0))
                return perform_rts_action(actionId, event);
            return false;
        }
        if (actionId.indexOf("global.") === 0)
            return perform_global_action(actionId, event);
        if (is_commander_mode())
            return perform_commander_action(actionId, event);
        return perform_rts_action(actionId, event);
    }

    objectName: "GameView"
    focus: true
    Keys.onPressed: function (event) {
        if (typeof game === 'undefined' || (typeof mainWindow !== 'undefined' && mainWindow.overlay_active))
            return;
        if (!replay_active && is_commander_mode() && commanderLayer.handle_bag_key(event)) {
            event.accepted = true;
            return;
        }
        var digit_key = InputBindings.digit_row_key(event.key, event.nativeScanCode);
        if (!replay_active && game.placement.is_placing_formation && digit_key >= Qt.Key_0 && digit_key <= Qt.Key_9) {
            game_view.select_formation_intent_slot(digit_key === Qt.Key_0 ? 9 : digit_key - Qt.Key_1);
            event.accepted = true;
            return;
        }
        if (!replay_active && !is_commander_mode() && !event.isAutoRepeat && digit_key >= Qt.Key_1 && digit_key <= Qt.Key_9 && typeof hud !== 'undefined' && hud.visible && hud.trigger_production_slot) {
            var altHeld = (event.modifiers & Qt.AltModifier) !== 0;
            var bareBuildDigit = event.modifiers === Qt.NoModifier && hud.current_command_mode === "build";
            if ((altHeld || bareBuildDigit) && hud.trigger_production_slot(digit_key - Qt.Key_1, bareBuildDigit)) {
                event.accepted = true;
                return;
            }
        }
        if ((event.key === Qt.Key_Backtab || (event.key === Qt.Key_Tab && (event.modifiers & Qt.ShiftModifier) !== 0)) && !event.isAutoRepeat && !replay_active && !is_commander_mode() && typeof hud !== 'undefined' && hud.visible && hud.cycle_subgroup) {
            if (hud.cycle_subgroup(false)) {
                event.accepted = true;
                return;
            }
        }
        if (event.key === Qt.Key_O && event.modifiers === Qt.NoModifier && !event.isAutoRepeat && !is_commander_mode() && typeof hud !== 'undefined' && hud.visible && InputBindings.actions_for_key(event.key, event.modifiers, input_context()).length === 0) {
            hud.toggle_objectives();
            event.accepted = true;
            return;
        }
        var candidates = InputBindings.actions_for_key(event.key, event.modifiers, input_context());
        if (candidates.length === 0 && digit_key !== event.key)
            candidates = InputBindings.actions_for_key(digit_key, event.modifiers, input_context());
        var grave_key = InputBindings.grave_row_key(event.key, event.nativeScanCode);
        if (candidates.length === 0 && grave_key !== event.key)
            candidates = InputBindings.actions_for_key(grave_key, event.modifiers, input_context());
        // Outside a shared match, Shift+Return stays whatever Return is.
        if (!chat_available && candidates.indexOf("global.chat") >= 0)
            candidates = InputBindings.actions_for_key(event.key, event.modifiers & ~Qt.ShiftModifier, input_context());
        for (var i = 0; i < candidates.length; ++i) {
            if (dispatch_key_action(candidates[i], event)) {
                event.accepted = true;
                return;
            }
        }
    }
    Keys.onReleased: function (event) {
        if (typeof game === 'undefined')
            return;
        if (commanderLayer.handle_key_released(event)) {
            event.accepted = true;
            return;
        }
        var actionId = pressed_keys[event.key];
        if (actionId === undefined)
            return;
        if (!event.isAutoRepeat) {
            delete pressed_keys[event.key];
            end_pan_action(actionId);
        }
        event.accepted = true;
    }

    GLView {
        id: renderArea

        property int key_pan_count: 0
        property bool mouse_pan_active: false

        anchors.fill: parent
        engine: game
        focus: false
        Component.onCompleted: {
            if (typeof game !== 'undefined' && game.cursor_mode)
                game_view.cursor_mode = game.cursor_mode;
            if (typeof game !== 'undefined')
                game_view.forceActiveFocus();
        }

        Connections {
            function onCursor_mode_changed() {
                if (typeof game !== 'undefined' && game.cursor_mode)
                    game_view.cursor_mode = game.cursor_mode;
            }

            function onControl_mode_changed() {
                if (typeof game === 'undefined' || game_view.replay_active)
                    return;
                if (game.commander.mode_state === "active") {
                    mouseArea.is_selecting = false;
                    selectionBox.visible = false;
                    if (game_view.cursor_mode === "place_barracks_rally" && game.commander.cancel_barracks_rally)
                        game.commander.cancel_barracks_rally();
                    if (game.time_scale > 1.0 && game.set_game_speed) {
                        game_view.saved_rts_speed = game.time_scale;
                        game.set_game_speed(1.0);
                    }
                } else {
                    renderArea.mouse_pan_active = false;
                    if (game_view.saved_rts_speed > 1.0 && game.time_scale === 1.0 && game.set_game_speed)
                        game.set_game_speed(game_view.saved_rts_speed);
                    game_view.saved_rts_speed = 0;
                }
                if (typeof mainWindow === 'undefined' || !mainWindow.overlay_active)
                    game_view.forceActiveFocus();
            }

            target: game
        }

        Connections {
            function onPlacing_formation_changed() {
                if (typeof game !== 'undefined') {
                    game_view.is_placing_formation = game.placement.is_placing_formation;
                    if (!game.placement.is_placing_formation)
                        mouseArea.is_selecting = false;
                }
            }

            function onPlacing_construction_changed() {
                if (typeof game !== 'undefined')
                    game_view.is_placing_construction = game.placement.is_placing_construction;
            }

            target: typeof game !== 'undefined' ? game.placement : null
        }

        MouseArea {
            id: mouseArea

            property bool is_selecting: false
            property bool middle_orbit: false
            property real start_x: 0
            property real start_y: 0
            anchors.fill: parent
            acceptedButtons: game_view.replay_active ? Qt.MiddleButton : Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
            hoverEnabled: true
            propagateComposedEvents: true
            preventStealing: true
            cursorShape: cursorLayer.replacesPointer ? Qt.BlankCursor : Qt.ArrowCursor
            enabled: game_view.visible && typeof game !== 'undefined' && (game_view.replay_active ? game_view.replay_free_camera : (game.commander.mode_state !== "active" || game_view.is_rally_placement()))
            onEntered: {
                if (!game_view.replay_active && typeof game !== 'undefined' && game.orders.set_hover_at_screen)
                    game.orders.set_hover_at_screen(0, 0);
            }
            onExited: {
                cursorLayer.clear_order_feedback();
                if (!game_view.replay_active && typeof game !== 'undefined' && game.orders.set_hover_at_screen)
                    game.orders.set_hover_at_screen(-1, -1);
            }
            onPositionChanged: function (mouse) {
                if (game_view.replay_active && !(mouse.buttons & Qt.MiddleButton))
                    return;
                if ((mouse.buttons & Qt.MiddleButton) && typeof game !== 'undefined') {
                    if (mouseArea.middle_orbit)
                        game.camera.orbit_drag_update(mouse.x, mouse.y);
                    else
                        game.camera.drag_pan_update(mouse.x, mouse.y);
                    return;
                }
                if (is_selecting) {
                    var endX = mouse.x;
                    var endY = mouse.y;
                    selectionBox.x = Math.min(start_x, endX);
                    selectionBox.y = Math.min(start_y, endY);
                    selectionBox.width = Math.abs(endX - start_x);
                    selectionBox.height = Math.abs(endY - start_y);
                } else {
                    if (!game_view.replay_active && typeof game !== 'undefined' && game.orders.set_hover_at_screen)
                        game.orders.set_hover_at_screen(mouse.x, mouse.y);
                    if ((mouse.buttons & Qt.RightButton) && typeof game !== 'undefined' && game.orders.on_right_move) {
                        if (!game_view.is_rally_placement())
                            game.orders.on_right_move(mouse.x, mouse.y);
                    } else if (game_view.is_placing_formation) {
                        if (typeof game !== 'undefined' && game.placement.is_dragging_formation && game.placement.is_dragging_formation())
                            game.placement.on_formation_drag_update(mouse.x, mouse.y);
                        else if (typeof game !== 'undefined' && game.placement.on_formation_mouse_move)
                            game.placement.on_formation_mouse_move(mouse.x, mouse.y);
                    }
                    if (game_view.is_placing_construction) {
                        if (typeof game !== 'undefined' && game.placement.on_construction_mouse_move)
                            game.placement.on_construction_mouse_move(mouse.x, mouse.y);
                    }
                }
            }
            onWheel: function (w) {
                var dy = (w.angleDelta ? w.angleDelta.y / 120 : w.delta / 120);
                if (!game_view.replay_active && typeof game !== 'undefined' && game.placement.construction_preview_rotatable && game.placement.construction_preview_rotatable()) {
                    if (game.placement.on_construction_scroll)
                        game.placement.on_construction_scroll(dy);
                    w.accepted = true;
                    return;
                }
                if (!game_view.replay_active && typeof game !== 'undefined' && game.placement.is_placing_formation) {
                    if ((w.modifiers & Qt.ControlModifier) && game.placement.adjust_formation_depth)
                        game.placement.adjust_formation_depth(dy);
                    else if (game.placement.on_formation_scroll)
                        game.placement.on_formation_scroll(dy);
                    w.accepted = true;
                    return;
                }
                if (dy !== 0 && typeof game !== 'undefined' && game.camera.zoom_at_screen)
                    game.camera.zoom_at_screen(dy * 0.8, w.x, w.y);
                w.accepted = true;
            }
            onPressed: function (mouse) {
                game_view.forceActiveFocus();
                cursorLayer.acknowledge();
                if (mouse.button === Qt.MiddleButton) {
                    if (typeof game === 'undefined')
                        return;
                    if (is_selecting) {
                        is_selecting = false;
                        selectionBox.visible = false;
                    }
                    mouseArea.middle_orbit = (mouse.modifiers & Qt.AltModifier) !== 0;
                    if (mouseArea.middle_orbit)
                        game.camera.orbit_drag_begin(mouse.x, mouse.y);
                    else
                        game.camera.drag_pan_begin(mouse.x, mouse.y);
                    renderArea.mouse_pan_active = true;
                    return;
                }
                if (mouse.button === Qt.LeftButton) {
                    if (game_view.cursor_mode === "attack") {
                        if (typeof game !== 'undefined' && game.orders.attack_at)
                            game.orders.attack_at(mouse.x, mouse.y);
                        return;
                    }
                    if (game_view.cursor_mode === "guard") {
                        if (typeof game !== 'undefined' && game.orders.guard_at)
                            game.orders.guard_at(mouse.x, mouse.y);
                        return;
                    }
                    if (game_view.cursor_mode === "deliver") {
                        if (typeof game !== 'undefined' && game.orders.deliver_civilians_at)
                            game.orders.deliver_civilians_at(mouse.x, mouse.y);
                        return;
                    }
                    if (game_view.cursor_mode === "repair") {
                        if (typeof game !== 'undefined' && game.activity)
                            game.activity.confirm_repair_at(mouse.x, mouse.y);
                        return;
                    }
                    if (game_view.cursor_mode === "dismantle") {
                        if (typeof game !== 'undefined' && game.activity)
                            game.activity.confirm_dismantle_at(mouse.x, mouse.y);
                        return;
                    }
                    if (game_view.cursor_mode === "patrol") {
                        if (typeof game !== 'undefined' && game.orders.patrol_at)
                            game.orders.patrol_at(mouse.x, mouse.y);
                        return;
                    }
                    if (game_view.cursor_mode === "place_building") {
                        if (typeof game !== 'undefined' && game.placement.is_placing_construction && game.placement.on_construction_pointer_pressed)
                            game.placement.on_construction_pointer_pressed(mouse.x, mouse.y);
                        else if (typeof game !== 'undefined' && game.placement.place_building_at_screen)
                            game.placement.place_building_at_screen(mouse.x, mouse.y);
                        return;
                    }
                    if (game_view.cursor_mode === "place_commander_rally") {
                        if (typeof game !== 'undefined' && game.commander.confirm_flag_rally)
                            game.commander.confirm_flag_rally(mouse.x, mouse.y);
                        return;
                    }
                    if (game_view.cursor_mode === "place_barracks_rally") {
                        if (typeof game !== 'undefined' && game.commander.confirm_barracks_rally)
                            game.commander.confirm_barracks_rally(mouse.x, mouse.y);
                        return;
                    }
                    if (typeof game !== 'undefined' && game.placement.is_placing_formation) {
                        if (game.placement.on_formation_drag_begin)
                            game.placement.on_formation_drag_begin(mouse.x, mouse.y);
                        return;
                    }
                    if (typeof game !== 'undefined' && game.placement.is_placing_construction) {
                        if (game.placement.on_construction_pointer_pressed)
                            game.placement.on_construction_pointer_pressed(mouse.x, mouse.y);
                        return;
                    }
                    is_selecting = true;
                    start_x = mouse.x;
                    start_y = mouse.y;
                    selectionBox.x = start_x;
                    selectionBox.y = start_y;
                    selectionBox.width = 0;
                    selectionBox.height = 0;
                    selectionBox.visible = true;
                } else if (mouse.button === Qt.RightButton) {
                    if (game_view.is_rally_placement()) {
                        game_view.cancel_rally_placement();
                        return;
                    }
                    if (typeof game !== 'undefined' && game.placement.is_placing_formation && game.placement.on_formation_cancel) {
                        game.placement.on_formation_cancel();
                        return;
                    }
                    renderArea.mouse_pan_active = true;
                    if (typeof game !== 'undefined' && game.orders.on_right_press)
                        game.orders.on_right_press(mouse.x, mouse.y);
                }
            }
            onDoubleClicked: function (mouse) {
                if (mouse.button === Qt.RightButton) {
                    if (typeof game !== 'undefined' && game.orders.on_right_double_click)
                        game.orders.on_right_double_click(mouse.x, mouse.y);
                }
            }
            onReleased: function (mouse) {
                if (mouse.button === Qt.LeftButton && typeof game !== 'undefined' && game.placement.is_placing_formation) {
                    if (game.placement.is_dragging_formation && game.placement.is_dragging_formation())
                        game.placement.on_formation_drag_end();
                    if (game.placement.on_formation_confirm)
                        game.placement.on_formation_confirm();
                    return;
                }
                if (mouse.button === Qt.LeftButton && is_selecting) {
                    is_selecting = false;
                    selectionBox.visible = false;
                    if (selectionBox.width > 5 && selectionBox.height > 5) {
                        area_selected(selectionBox.x, selectionBox.y, selectionBox.x + selectionBox.width, selectionBox.y + selectionBox.height);
                        if (typeof game !== 'undefined' && game.orders.on_area_selected)
                            game.orders.on_area_selected(selectionBox.x, selectionBox.y, selectionBox.x + selectionBox.width, selectionBox.y + selectionBox.height, false);
                    } else {
                        map_clicked(mouse.x, mouse.y);
                        if (typeof game !== 'undefined' && game.orders.on_click_select)
                            game.orders.on_click_select(mouse.x, mouse.y, false);
                    }
                } else if (mouse.button === Qt.LeftButton && typeof game !== 'undefined' && game.placement.is_placing_construction) {
                    if (game.placement.on_construction_pointer_released)
                        game.placement.on_construction_pointer_released(mouse.x, mouse.y);
                }
                if (mouse.button === Qt.MiddleButton) {
                    if (typeof game !== 'undefined') {
                        game.camera.drag_pan_end();
                        game.camera.orbit_drag_end();
                    }
                    renderArea.mouse_pan_active = false;
                }
                if (mouse.button === Qt.RightButton) {
                    if (typeof game !== 'undefined' && game.orders.on_right_release)
                        game.orders.on_right_release(mouse.x, mouse.y);
                    renderArea.mouse_pan_active = false;
                }
            }
            onCanceled: {
                is_selecting = false;
                selectionBox.visible = false;
                if (typeof game !== 'undefined') {
                    game.camera.drag_pan_end();
                    game.camera.orbit_drag_end();
                }
                renderArea.mouse_pan_active = false;
            }
        }
    }

    CommanderInputLayer {
        id: commanderLayer

        anchors.fill: parent
        active: game_view.visible && !game_view.replay_active && typeof game !== 'undefined' && !game.is_loading && game.commander.mode_state === "active" && !game_view.is_rally_placement()
        commander: typeof game !== 'undefined' ? game.commander : null
        gameView: game_view
        mainWindowRef: mainWindow
        onInputCaptured: {
            mouseArea.is_selecting = false;
            selectionBox.visible = false;
        }
        onCycleWatchTarget: {
            if (typeof hud !== 'undefined' && hud !== null)
                hud.cycle_watch_target();
        }
        onEquipmentKey: function (command, dx, dy) {
            if (typeof hud !== 'undefined' && hud !== null)
                hud.equipment_key(command, dx, dy);
        }
    }

    PlayerFeedbackLayer {
        id: playerFeedbackLayer

        anchors.fill: parent
        visible: !game_view.replay_active
        activity: typeof game !== 'undefined' ? game.activity : null
    }

    Rectangle {
        id: selectionBox

        visible: false
        readonly property color stroke: Design.Theme.highContrast ? Design.Theme.focus : Design.Theme.accent
        border.color: stroke
        border.width: 2
        color: Qt.alpha(stroke, 0.09)

        Rectangle {
            anchors.fill: parent
            anchors.margins: -1
            color: "transparent"
            border.color: Design.Theme.backgroundDeep
        }
    }

    Item {
        id: commanderReticle

        visible: game_view.is_commander_mode() && game.commander.game_mode !== "rpg" && !game_view.is_rally_placement()
        width: 22
        height: 22
        anchors.centerIn: parent
        z: 999998

        Rectangle {
            width: 8
            height: 2
            anchors.verticalCenter: parent.verticalCenter
            anchors.right: parent.horizontalCenter
            anchors.rightMargin: 4
            color: "#F4E6C0"
        }

        Rectangle {
            width: 8
            height: 2
            anchors.verticalCenter: parent.verticalCenter
            anchors.left: parent.horizontalCenter
            anchors.leftMargin: 4
            color: "#F4E6C0"
        }

        Rectangle {
            width: 2
            height: 8
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.verticalCenter
            anchors.bottomMargin: 4
            color: "#F4E6C0"
        }

        Rectangle {
            width: 2
            height: 8
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: parent.verticalCenter
            anchors.topMargin: 4
            color: "#F4E6C0"
        }
    }

    CursorLayer {
        id: cursorLayer

        anchors.fill: parent
        visible: !game_view.command_input_suspended
        mode: game_view.cursor_mode
        rallyPlacement: game_view.is_rally_placement()
        placingConstruction: game_view.is_placing_construction
        constructionPreviewActive: game_view.construction_preview_active
        constructionPreviewValid: game_view.construction_preview_valid
        constructionPreviewReason: game_view.construction_preview_reason
        pointerX: typeof game !== 'undefined' ? game.global_cursor_x : 0
        pointerY: typeof game !== 'undefined' ? game.global_cursor_y : 0
        intentData: (typeof game !== 'undefined' && game.orders) ? game.orders.context_intent : null
        attackHint: (typeof game !== 'undefined' && game.activity) ? game.activity.attack_target_hint : null
        interactionHint: (typeof game !== 'undefined' && game.activity) ? game.activity.interaction_target_hint : null
    }

    Connections {
        function onOrder_feedback(kind, accepted, message, failure) {
            cursorLayer.report_order_feedback(kind, accepted, message);
        }

        target: typeof game !== 'undefined' ? game : null
    }

    Timer {
        id: keyPanTimer

        interval: 16
        repeat: true
        running: false
        onTriggered: {
            if (typeof game === 'undefined')
                return;
            var step = (Qt.inputModifiers & Qt.ShiftModifier) ? 2 : 1;
            var dx = 0;
            var dz = 0;
            if (game_view.pan_axis["rts.camera_pan_up"])
                dz += step;
            if (game_view.pan_axis["rts.camera_pan_down"])
                dz -= step;
            if (game_view.pan_axis["rts.camera_pan_left"])
                dx -= step;
            if (game_view.pan_axis["rts.camera_pan_right"])
                dx += step;
            if (dx !== 0 || dz !== 0)
                game.camera.move(dx, dz);
        }
    }
}
