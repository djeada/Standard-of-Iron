import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 2.15
import QtQuick.Window 2.15
import StandardOfIron.Core 1.0 as Core
import StandardOfIron.Design 1.0 as Design

Item {
    id: hud

    property bool game_is_paused: false
    property bool speed_locked: false
    readonly property real current_speed: (typeof game !== 'undefined' && game && game.time_scale > 0) ? game.time_scale : 1
    property string current_command_mode: "normal"
    // Everything stands on the wall at the foot of the screen. The commander brings a wall of
    // his own and has the map in the corner.
    readonly property Item wall: bottomPanelLoader.item
    readonly property rect map_zone: {
        if (!hud.wall)
            return field_map.visible ? Qt.rect(field_map.x, field_map.y, field_map.width, field_map.height) : Qt.rect(0, 0, 0, 0);
        const on_wall = hud.wall.map_zone;
        return Qt.rect(on_wall.x, bottomPanel.y + on_wall.y, on_wall.width, on_wall.height);
    }
    // The task whose mark on the map stands out.
    readonly property string watch_target: questLog.visible ? questLog.target.id || "" : ""
    // How much of the right edge the map in the corner takes.
    readonly property real field_map_inset: field_map.visible ? hud.width - field_map.x : 0
    // What stands over the left end of the bottom panel has to clear the map there.
    readonly property int bottom_left_margin: hud.wall ? Math.round(hud.map_zone.x + hud.map_zone.width) + Design.Metrics.space12 : Design.Metrics.hudZoneMargin

    // Where the mouse is over the field.
    property int bottom_panel_height: bottomPanel.height

    readonly property int bottom_reserved_height: rpgFpvOverlay.visible ? Math.max(bottomPanel.height, Math.ceil(rpgFpvOverlay.reservedBottom)) : bottomPanel.height
    readonly property real top_reserved_height: rpgFpvOverlay.visible ? rpgFpvOverlay.reservedTop : foeTablet.reach

    readonly property int left_stack_bottom: left_stack.height > 0 ? Math.round(left_stack.y + left_stack.height) : 0
    readonly property int left_stack_right: left_stack.height > 0 ? Math.round(left_stack.x + left_stack.width) : 0
    property int left_overlay_right: 0
    // What else is stacked on the bottom panel's left end, for overlays to clear.
    readonly property int bottom_left_badge_height: formationPanel.visible ? formationPanel.height + Design.Metrics.space12 : (formationStatusBadge.visible ? formationStatusBadge.height + Design.Metrics.space12 : 0)

    readonly property int right_stack_bottom: (field_map.visible ? Math.round(field_map.y + field_map.height) : 0) + Design.Metrics.space8

    readonly property bool minimap_drag_active: hud.wall ? hud.wall.map_drag_active : field_map.pressed

    readonly property bool commander_message_showing: commanderMessage.showing

    // Keep the subtitle's space through its fade, including when a rescue
    // notice arrives on the same frame as the commander's line.
    readonly property int right_message_bottom: commanderMessage.visible && (commanderMessage.showing || commanderMessage.opacity > 0) ? Math.max(hud.right_stack_bottom, Math.ceil(commanderMessage.y + commanderMessage.height)) : hud.right_stack_bottom

    readonly property int right_column_bottom: hud.appeal_docked && allyAppeals.height > 0 ? Math.round(allyAppeals.y + allyAppeals.height) : hud.right_message_bottom

    property bool overlay_active: false

    property bool objectives_visible: false
    readonly property bool skirmish: typeof game !== "undefined" && !!game && !!game.setup && game.setup.battle_skirmish === true && !game.is_spectator_mode && !hud.tutorial_active && !hud.speed_locked
    property bool skirmish_expanded: true

    readonly property bool tutorial_active: typeof game !== 'undefined' && !!game.tutorial && game.tutorial.active
    readonly property var convoy: (typeof game !== 'undefined' && game && game.mission && game.mission.convoy) ? game.mission.convoy : ({})

    readonly property var missionTarget: {
        if (hud.convoy.signal)
            return {
                "signal": true,
                "name": qsTr("Signal fire"),
                "world_x": hud.convoy.target_x,
                "world_y": hud.convoy.target_y,
                "world_z": hud.convoy.target_z,
                "progress": hud.convoy.signal_held
            };
        return questLog.has_quests && questLog.target.name ? questLog.target : null;
    }

    readonly property Item modal_panel: unitInspectPanel.visible ? unitInspectPanel : economyHelpPanel.visible ? economyHelpPanel : null
    readonly property bool modal_panel_open: modal_panel !== null

    // The centred appeal cards and the commander panel share the top of the screen. How far
    // the cards would have to move left to clear the panel, and how far they can go.
    readonly property real appeal_wanted_shift: (hud.width + allyAppeals.width) / 2 - (commanderMessage.x - Design.Metrics.space8)
    readonly property real appeal_room_to_shift: (hud.width - allyAppeals.width) / 2 - Design.Metrics.space8

    // Too narrow to slide clear: the cards join the right column under the commander panel.
    readonly property bool appeal_docked: allyAppeals.visible && commanderMessage.showing && hud.appeal_wanted_shift > hud.appeal_room_to_shift

    readonly property real appeal_clearance_shift: {
        if (hud.appeal_docked || !allyAppeals.visible || !commanderMessage.showing || allyAppeals.y + allyAppeals.height <= commanderMessage.y)
            return 0;
        return Math.max(0, hud.appeal_wanted_shift);
    }

    readonly property int center_stack_bottom: allyAppeals.visible && allyAppeals.height > 0 && !hud.appeal_docked ? Math.round(allyAppeals.y + allyAppeals.height) : 0

    readonly property Item keyboard_owner: watchEpilogue.visible ? watchEpilogue : (hudVictory.visible && !hudVictory.collapsed) ? hudVictory : hud.modal_panel

    function equipment_key(command, dx, dy) {
        return rpgFpvOverlay.visible && rpgFpvOverlay.equipment_key(command, dx, dy);
    }

    function cycle_subgroup(reverse) {
        return bottomPanelLoader.item && bottomPanelLoader.item.cycle_subgroup ? bottomPanelLoader.item.cycle_subgroup(reverse === true) : false;
    }

    function invoke_rts_command(command_id) {
        return bottomPanelLoader.item && bottomPanelLoader.item.invoke_command_by_id ? bottomPanelLoader.item.invoke_command_by_id(command_id) : false;
    }

    function trigger_production_slot(slot_index, bare_digit) {
        return bottomPanelLoader.item && bottomPanelLoader.item.trigger_production_slot ? bottomPanelLoader.item.trigger_production_slot(slot_index, bare_digit === true) : false;
    }

    function cycle_watch_target() {
        if (questLog.visible)
            questLog.cycle_target();
    }

    function toggle_objectives() {
        if (hud.skirmish)
            hud.skirmish_expanded = !hud.skirmish_expanded;
        else
            hud.objectives_visible = !hud.objectives_visible;
        if (hud.skirmish ? hud.skirmish_expanded : hud.objectives_visible)
            Design.UiSound.panelOpen();
        else
            Design.UiSound.panelClose();
    }

    function toggle_camera_legend() {
        if (hud.camera_legend_visible)
            Core.UiHints.dismiss("camera_legend");
        else
            Core.UiHints.reveal("camera_legend");
    }

    function right_stack_margin(card_height) {
        const latest = hud.height - hud.bottom_reserved_height - Design.Metrics.space8 - card_height;
        return Math.max(Design.Metrics.space8, Math.min(hud.right_stack_bottom, latest));
    }
    property int selection_tick: 0
    property bool has_production_selection: false

    property int selection_settle_polls: 0
    property bool has_movable_units: false
    property bool commander_rpg_mode: typeof game !== 'undefined' && game.commander.mode_state === "active"

    readonly property string commander_finale_kind: typeof game !== 'undefined' && game.commander.finale !== undefined ? game.commander.finale : ""
    readonly property bool commander_finale: commander_finale_kind !== ""
    // The equipment panel fills the middle of the screen; toasts wait behind it.
    readonly property bool commander_equipment_open: rpgFpvOverlay.visible && rpgFpvOverlay.equipmentOpen
    property var commander_status: ({})
    readonly property var economy: typeof game !== 'undefined' && game && game.economy ? game.economy : null
    property bool commander_rally_overlay_blocked: commander_rpg_mode && typeof game !== 'undefined' && (game.cursor_mode === "place_commander_rally" || game.cursor_mode === "place_barracks_rally")

    readonly property bool camera_legend_visible: Core.UiHints.showing["camera_legend"] === true

    function show_unit_profile(unit_type, nation, from_selection) {
        unitInspectPanel.show_availability = from_selection === true;
        unitInspectPanel.load(unit_type, nation);
        unitInspectPanel.visible = true;
    }

    signal pause_toggled
    signal speed_changed(real speed)
    signal camera_settings_requested
    signal command_mode_changed(string mode)
    signal recruit_unit(string unit_type)
    signal return_to_main_menu_requested
    signal campaign_requested
    signal retry_requested
    signal checkpoint_requested(string slot_name)
    signal hud_became_visible
    signal help_requested

    function item_covers_pointer(item, x, y) {
        if (!item || !item.visible || item.width <= 0 || item.height <= 0)
            return false;
        var local = hud.mapToItem(item, x, y);
        return local.x >= 0 && local.y >= 0 && local.x < item.width && local.y < item.height;
    }

    // A refusal is said where the order was given: over the wall if it came from the
    // interface, and by the pointer if it was given in the field, which GameView does.
    Connections {
        function onOrder_feedback(kind, accepted, message, failure) {
            const wall = bottomPanelLoader.item;
            if (!accepted && message && wall && wall.refuse && hud.blocks_world_pointer(game.global_cursor_x, game.global_cursor_y))
                wall.refuse(message);
        }

        target: typeof game !== 'undefined' ? game : null
    }

    function blocks_edge_scroll(x, y) {
        if (!hud.visible)
            return false;
        var minimapZone = hud.map_zone;
        return minimapZone.width > 0 && x >= minimapZone.x && y >= minimapZone.y && x < minimapZone.x + minimapZone.width && y < minimapZone.y + minimapZone.height;
    }

    function blocks_world_pointer(x, y) {
        if (!hud.visible)
            return false;
        if (hud.blocks_edge_scroll(x, y))
            return true;
        if (y > (hud.height - hud.bottom_panel_height)) {
            const local = hud.wall && hud.wall.blocks_pointer ? hud.mapToItem(hud.wall, x, y) : null;
            return !local || hud.wall.blocks_pointer(local.x, local.y);
        }
        var floating = [bridgeDefence.controls, cameraLegendDock, commanderMessage, questLog, convoyTracker, economyCoach, allyAppeals, skirmishCard, objectivesCard, hudVictory.strip];
        for (var i = 0; i < floating.length; ++i) {
            if (hud.item_covers_pointer(floating[i], x, y))
                return true;
        }
        return false;
    }

    function refresh_command_mode() {
        var actual_mode = "normal";
        if (has_movable_units && typeof game !== 'undefined' && game.orders.command_mode)
            actual_mode = game.orders.command_mode();
        if (current_command_mode !== actual_mode)
            current_command_mode = actual_mode;
    }

    onVisibleChanged: {
        if (!visible)
            return;
        if (!hud.commander_rpg_mode)
            Core.UiHints.show_once("camera_legend");
        hud_became_visible();
    }

    function needs_production_refresh() {
        return typeof game !== "undefined" && !!game.production && (game.production.selected_building_id() !== 0 || game.production.has_selected_type("builder") || game.production.has_selected_type("philosopher"));
    }

    function on_selection_changed() {
        selection_tick += 1;
        selection_settle_polls = 3;
        has_production_selection = hud.needs_production_refresh();
        has_movable_units = typeof game !== 'undefined' && game.orders.has_commandable_selection ? game.orders.has_commandable_selection() : false;
        refresh_command_mode();
        Core.UiHints.on_selection_changed();
    }

    Connections {
        ignoreUnknownSignals: true
        function onMatch_load_completed() {
            hud.skirmish_expanded = true;
        }

        function onSelected_units_changed() {
            hud.on_selection_changed();
        }

        target: (typeof game !== 'undefined') ? game : null
    }

    Connections {
        function onModelReset() {
            hud.on_selection_changed();
        }

        ignoreUnknownSignals: true
        target: (typeof game !== 'undefined' && game !== null) ? game.selected_units_model : null
    }

    Timer {
        id: productionRefresh

        interval: 100
        repeat: true
        running: true
        onTriggered: {
            if (selection_settle_polls > 0) {
                selection_settle_polls -= 1;
                has_production_selection = hud.needs_production_refresh();
                selection_tick += 1;
            } else if (has_production_selection) {
                selection_tick += 1;
            }
            refresh_command_mode();
        }
    }

    Timer {
        id: commanderStatusPoll

        interval: 33
        repeat: true
        running: typeof game !== 'undefined' && game.commander.mode_state === "active" && !!game.commander.status
        triggeredOnStart: true
        onTriggered: hud.commander_status = game.commander.status()
    }

    BattlefieldMarks {
        id: fieldMarks
        anchors.fill: parent
        anchors.bottomMargin: hud.bottom_reserved_height
        visible: !hud.commander_rpg_mode && !hud.overlay_active && typeof game !== "undefined" && !game.is_loading && !game.is_spectator_mode && !game.victory_state
        orders: typeof game !== "undefined" ? game.orders : null
        projector: worldProjector
    }

    // Only an item knows its window, so the timer and the connection below ask the HUD.
    QtObject {
        id: fpsMeter

        property int frames: 0
        property real fps: 0
    }

    Connections {
        target: Core.UiPreferences.showFps ? hud.Window.window : null
        function onFrameSwapped() {
            fpsMeter.frames += 1;
        }
    }

    Timer {
        id: fpsPoll

        interval: 500
        repeat: true
        running: hud.visible && Core.UiPreferences.showFps && hud.Window.window !== null
        triggeredOnStart: true
        onTriggered: {
            fpsMeter.fps = Math.round(fpsMeter.frames * (1000 / interval));
            fpsMeter.frames = 0;
            fpsReadout.text = qsTr("%1 FPS").arg(fpsMeter.fps);
        }
    }

    Text {
        id: fpsReadout

        objectName: "fpsReadout"
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.leftMargin: hud.bottom_left_margin
        anchors.bottomMargin: hud.bottom_panel_height + hud.bottom_left_badge_height + Design.Metrics.space8
        visible: Core.UiPreferences.showFps
        text: ""
        color: Design.Theme.inkMuted
        font.family: Design.Typography.family
        font.pixelSize: Design.Typography.caption
    }

    StateBook {
        id: match_facts
    }

    // The commander's map: smaller, and out of the way of the fight.
    MinimapView {
        id: field_map

        objectName: "fieldMap"
        visible: hud.commander_rpg_mode && !hud.commander_finale && hud.width >= 620
        // Leave the middle of narrow screens clear for the foe tablet.
        width: Math.round(Math.min(hud.height * 0.16, hud.width * 0.20))
        height: width
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Design.Metrics.space8
        z: 100
        accessibleName: qsTr("Minimap")
        minimap: match_facts.game_ready() ? game.minimap : null
        waveAlerts: match_facts.game_ready() && game.waves ? game.waves.alerts : []
        currentTask: hud.watch_target
        taskPins: match_facts.task_pins
    }

    Item {
        id: bottomPanel

        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right

        height: hud.wall ? hud.wall.standing_height : 0
        visible: height > 0

        Loader {
            id: bottomPanelLoader

            anchors.fill: parent
            sourceComponent: {
                if (typeof game === 'undefined')
                    return rtsBottomHudComponent;
                if (game.is_spectator_mode)
                    return spectatorBottomHudComponent;
                return hud.commander_rpg_mode ? null : rtsBottomHudComponent;
            }
        }

        Component {
            id: spectatorBottomHudComponent

            HUDBottomSpectator {
                objectName: "spectatorBottomHud"
                anchors.fill: parent
                facts: match_facts
                selection_tick: hud.selection_tick
                game_is_paused: hud.game_is_paused
                current_speed: hud.current_speed
                speed_locked: hud.speed_locked
                onPause_toggled: hud.pause_toggled()
                onSpeed_changed: function (speed) {
                    hud.speed_changed(speed);
                }
                onFollow_requested: function (owner_id) {
                    if (typeof game === 'undefined')
                        return;
                    game.selected_player_id = owner_id;
                    if (game.orders && game.orders.look_at_army)
                        game.orders.look_at_army(owner_id);
                }
            }
        }

        Component {
            id: rtsBottomHudComponent

            HUDBottom {
                anchors.fill: parent
                current_command_mode: hud.current_command_mode
                selection_tick: hud.selection_tick
                has_movable_units: hud.has_movable_units
                facts: match_facts
                game_is_paused: hud.game_is_paused
                current_speed: hud.current_speed
                speed_locked: hud.speed_locked
                objectives_visible: hud.objectives_visible
                camera_legend_visible: hud.camera_legend_visible
                watch_target: hud.watch_target
                onPause_toggled: hud.pause_toggled()
                onSpeed_changed: function (speed) {
                    hud.speed_changed(speed);
                }
                onHelp_requested: hud.help_requested()
                onEconomy_help_requested: economyHelpPanel.visible = true
                onObjectives_toggled: hud.toggle_objectives()
                onCamera_legend_toggled: hud.toggle_camera_legend()
                onCommand_mode_changed: function (m) {
                    hud.current_command_mode = m;
                    hud.command_mode_changed(m);
                }
                onRecruit_unit: function (unit_type) {
                    hud.recruit_unit(unit_type);
                }
                onUnit_profile_requested: function (unit_type, nation, from_selection) {
                    hud.show_unit_profile(unit_type, nation, from_selection);
                }
            }
        }
    }

    // What is written down for the player, one slip under the other.
    Column {
        id: left_stack

        anchors.top: parent.top
        // A long objective may extend past the left edge of the foe's shield.
        anchors.topMargin: Design.Metrics.space8 + (hud.left_stack_right + Design.Metrics.space8 > foeTablet.x ? Math.ceil(foeTablet.reach) : 0)
        anchors.left: parent.left
        anchors.leftMargin: Design.Metrics.hudZoneMargin
        z: 1
        spacing: Design.Metrics.space8

        Design.IronPanel {
            id: commanderHealth
            objectName: "commanderHealth"
            contentPadding: 0
            shieldsBackground: false
            readonly property int health: fieldMarks.commander.health || 0
            readonly property int maximum: fieldMarks.commander.maximum || 0
            readonly property real fraction: maximum > 0 ? Math.min(1, health / maximum) : 0
            visible: fieldMarks.active && maximum > 0
            width: Math.max(Design.A11y.scaled(174), commanderLife.implicitWidth + Design.Metrics.space24)
            height: commanderLife.implicitHeight + Design.Metrics.space24
            still: true
            Accessible.role: Accessible.StaticText
            accessibleName: commanderLife.text

            Text {
                id: commanderLife
                anchors.top: parent.top
                anchors.topMargin: Design.Metrics.space4
                anchors.horizontalCenter: parent.horizontalCenter
                text: qsTr("Commander  %1 / %2").arg(commanderHealth.health).arg(commanderHealth.maximum)
                color: commanderHealth.fraction < 0.3 ? Design.Theme.danger : Design.Theme.ink
                font.pixelSize: Design.Typography.body
                font.bold: true
                font.family: Design.Typography.family
            }
            Rectangle {
                anchors.top: commanderLife.bottom
                anchors.topMargin: Design.Metrics.space4
                anchors.horizontalCenter: parent.horizontalCenter
                height: Design.A11y.scaled(6)
                width: parent.width - Design.Metrics.space16
                color: Design.Theme.line
                Rectangle {
                    height: parent.height
                    width: parent.width * commanderHealth.fraction
                    color: commanderHealth.fraction < 0.3 ? Design.Theme.danger : Design.Theme.success
                }
            }
        }

        Design.IronPanel {
            id: activeObjectiveCard

            readonly property bool canFocusTarget: match_facts.missionStaged && game.mission.active_has_target

            objectName: "activeObjectiveCard"
            width: Math.min(Design.A11y.scaled(320), Math.max(Design.A11y.scaled(200), objectiveCardContent.implicitWidth + Design.Metrics.space24))
            implicitHeight: objectiveCardContent.implicitHeight + Design.Metrics.space16
            still: true

            visible: hud.commander_rpg_mode && !convoyTracker.active && !questLog.visible && match_facts.primaryObjectiveText !== "" && !hud.commander_finale

            RowLayout {
                id: objectiveCardContent

                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.leftMargin: Design.Metrics.space12
                anchors.rightMargin: Design.Metrics.space12
                spacing: Design.Metrics.space8

                Text {
                    Layout.alignment: Qt.AlignTop
                    text: Design.Icons.objective
                    color: Design.Theme.rubric
                    font.family: Design.Typography.family
                    font.pixelSize: Design.Typography.body
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Design.Metrics.space2

                    Text {
                        Layout.fillWidth: true
                        Layout.maximumWidth: Design.A11y.scaled(270)
                        text: match_facts.primaryObjectiveText
                        color: Design.Theme.ink
                        font.family: Design.Typography.family
                        font.pixelSize: Design.Typography.body
                        font.weight: Design.Typography.medium
                        wrapMode: Text.WordWrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                    }

                    Text {
                        Layout.fillWidth: true
                        Layout.maximumWidth: Design.A11y.scaled(270)
                        visible: text !== ""
                        text: match_facts.objectiveCompactText !== "" ? match_facts.objectiveCompactText : match_facts.objectiveDetailText
                        color: Design.Theme.rubric
                        font.family: Design.Typography.family
                        font.pixelSize: Design.Typography.caption
                        elide: Text.ElideRight
                    }
                }
            }

            MouseArea {
                id: objectiveCardArea

                anchors.fill: parent
                hoverEnabled: true
                cursorShape: activeObjectiveCard.canFocusTarget ? Qt.PointingHandCursor : Qt.ArrowCursor
                onClicked: {
                    if (activeObjectiveCard.canFocusTarget)
                        game.mission.focus_active_stage();
                }

                Design.IronTooltip {
                    visible: objectiveCardArea.containsMouse && text !== ""
                    text: match_facts.objective_tooltip(activeObjectiveCard.canFocusTarget)
                }
            }
        }

        ConvoyTracker {
            id: convoyTracker

            width: Math.min(implicitWidth, Math.max(Design.A11y.scaled(190), hud.width * 0.31))
            convoy: hud.convoy
            engagedPhase: (typeof game !== 'undefined' && game && game.waves) ? game.waves.current_phase : 0
            totalPhases: (typeof game !== 'undefined' && game && game.waves) ? game.waves.total_phases : 0
            visible: active && !hud.commander_finale && (typeof game === 'undefined' || game.victory_state === "")
        }

        MatchClock {
            id: matchClock

            facts: match_facts
            visible: hud.commander_rpg_mode && (match_facts.timed || match_facts.waves !== null) && !hud.commander_finale
        }

        QuestLog {
            id: questLog

            companionLine: watchField.companionLine
            directControl: hud.commander_rpg_mode
            width: Math.min(implicitWidth, Math.max(Design.A11y.scaled(190), hud.width * 0.31))

            visible: has_quests && !hud.commander_finale && (typeof game === 'undefined' || (game.victory_state === "" && !game.is_spectator_mode))
        }

        ErrandTracker {
            id: errandTracker

            width: Math.min(implicitWidth, Math.max(Design.A11y.scaled(190), hud.width * 0.2))

            errands: (typeof game !== 'undefined' && game && game.mission && game.mission.errands) || []
            visible: active && hud.commander_rpg_mode && !hud.commander_finale && (typeof game === 'undefined' || game.victory_state === "")
        }

        Design.IronPanel {
            id: skirmishCard

            property var status: ({})
            readonly property string mode: hud.skirmish ? game.setup.skirmish_mode || "elimination" : ""
            readonly property bool checkpoints: hud.skirmish && (mode === "domination" || game.setup.checkpoint_income === true)
            readonly property string task: mode === "assassination" ? qsTr("Defeat all enemy commanders. Keep an allied commander alive.") : mode === "domination" ? qsTr("Hold all neutral camps for 90 seconds or eliminate the enemy.") + " " + qsTr("Protect your commander and barracks.") : qsTr("Defeat all enemy commanders or eliminate all enemy barracks. Protect your own.")
            objectName: "skirmishObjectives"
            visible: hud.skirmish && !hud.commander_rpg_mode && !formationPanel.placing && !game.is_loading && game.victory_state === ""
            width: Math.min(Design.A11y.scaled(hud.skirmish_expanded ? 295 : 170), hud.width * 0.34)
            implicitHeight: skirmishText.implicitHeight + Design.Metrics.space16
            still: true
            accessibleName: skirmishCard.task

            Timer {
                interval: 500
                repeat: true
                triggeredOnStart: true
                running: skirmishCard.visible && skirmishCard.checkpoints && hud.skirmish_expanded
                onTriggered: {
                    const snapshot = game.setup.checkpoint_status();
                    if (!snapshot.busy)
                        skirmishCard.status = snapshot;
                }
            }

            Column {
                id: skirmishText
                anchors.centerIn: parent
                width: parent.width - Design.Metrics.space24
                spacing: Design.Metrics.space4
                Text {
                    width: parent.width
                    text: (hud.skirmish_expanded ? "− " : "+ ") + qsTr("Objectives (O)")
                    color: Design.Theme.rubric
                    font.family: Design.Typography.family
                    font.pixelSize: Design.Typography.label
                    font.weight: Design.Typography.bold
                    elide: Text.ElideRight
                }
                Text {
                    width: parent.width
                    visible: hud.skirmish_expanded
                    text: skirmishCard.task
                    wrapMode: Text.WordWrap
                    color: Design.Theme.ink
                    font.family: Design.Typography.family
                    font.pixelSize: Design.Typography.label
                }
                Text {
                    width: parent.width
                    visible: hud.skirmish_expanded && skirmishCard.checkpoints && skirmishCard.status.total > 0
                    text: {
                        const s = skirmishCard.status;
                        const progress = skirmishCard.mode === "domination" && (s.enemyControlsAll || s.held === s.total) ? (s.enemyControlsAll ? qsTr(" · Enemy hold %1/90 s") : qsTr(" · Hold %1/90 s")).arg(s.secondsHeld || 0) : "";
                        return qsTr("Camps %1/%2").arg(s.held || 0).arg(s.total || 0) + progress + (hud.skirmish && game.setup.checkpoint_income ? qsTr(" · +25 gold per camp every 30 s") : "");
                    }
                    wrapMode: Text.WordWrap
                    color: skirmishCard.status.enemyControlsAll ? Design.Theme.danger : Design.Theme.ink
                    font.family: Design.Typography.family
                    font.pixelSize: Design.Typography.caption
                }
            }
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: hud.toggle_objectives()
            }
        }

        EconomyCoach {
            id: economyCoach

            economy: hud.economy
            gate: !convoyTracker.active && !hud.commander_rpg_mode && !!hud.economy && hud.economy.coach_visible
            onHelp_requested: economyHelpPanel.visible = true
        }

        Design.IronPanel {
            id: objectivesCard

            still: true

            property var mission_objectives: null

            readonly property var mission: (typeof game !== 'undefined' && game && game.mission) ? game.mission : null
            readonly property bool staged: objectivesCard.mission !== null && objectivesCard.mission.staged
            readonly property int max_height: Math.max(Design.Metrics.space24 * 6, bottomPanel.y - left_stack.y - objectivesCard.y - Design.Metrics.space16 - (formationStatusBadge.visible ? formationStatusBadge.height + Design.Metrics.space12 : 0))
            readonly property int natural_height: objectivesHeader.implicitHeight + objectivesLayout.spacing + objectivesBody.contentHeight + objectivesCard.contentPadding * 2 + Design.Metrics.space4

            function refresh() {
                objectivesCard.mission_objectives = (typeof game !== 'undefined' && game && game.setup && game.setup.current_mission_objectives) ? game.setup.current_mission_objectives() : null;
            }

            function objective_list(key) {
                return (objectivesCard.mission_objectives && objectivesCard.mission_objectives[key]) ? objectivesCard.mission_objectives[key] : [];
            }

            function optional_objectives_with_progress() {
                var list = objectivesCard.objective_list("optional_objectives");
                var waves = (typeof game !== 'undefined' && game && game.waves) ? game.waves : null;
                var live = {};
                var tracked = objectivesCard.mission ? objectivesCard.mission.optional : [];
                for (var t = 0; t < tracked.length; ++t)
                    live[tracked[t].index] = tracked[t];
                var out = [];
                for (var i = 0; i < list.length; ++i) {
                    var entry = list[i];
                    var row = {
                        "description": entry.description,
                        "state": "optional"
                    };
                    var status = live[i];
                    if (status) {
                        if (status.detail)
                            row.detail = status.detail;
                        else if (status.required > 1)
                            row.detail = qsTr("%1 of %2").arg(status.progress).arg(status.required);
                        if (status.detail || status.required > 1)
                            row.progress = status.fraction;
                        if (status.complete)
                            row.state = "complete";
                    }
                    var wave_count = entry.wave_count !== undefined ? Number(entry.wave_count) : 0;
                    if (waves && wave_count > 0) {
                        var cleared = Math.max(0, Math.min(wave_count, waves.cleared_phases || 0));
                        row.detail = qsTr("Waves %1 of %2").arg(cleared).arg(wave_count);
                        row.progress = cleared / wave_count;
                        if (cleared >= wave_count)
                            row.state = "complete";
                    }
                    out.push(row);
                }
                return out;
            }

            width: Math.max(Design.Metrics.space24 * 10, Math.min(Design.A11y.scaled(380), Math.round(hud.width * 0.36)))
            height: Math.min(objectivesCard.max_height, objectivesCard.natural_height)
            visible: !hud.skirmish && hud.objectives_visible && !hud.commander_rpg_mode && !formationPanel.placing && !hud.tutorial_active && !(typeof game !== 'undefined' && game.is_spectator_mode)
            accessibleName: qsTr("Objectives")

            onVisibleChanged: {
                if (visible)
                    objectivesCard.refresh();
            }

            Connections {
                function onCurrent_mission_changed() {
                    objectivesCard.refresh();
                }

                ignoreUnknownSignals: true
                target: (typeof game !== 'undefined' && game && game.setup) ? game.setup : null
            }

            ColumnLayout {
                id: objectivesLayout

                anchors.fill: parent
                spacing: Design.Metrics.space8

                RowLayout {
                    id: objectivesHeader

                    Layout.fillWidth: true
                    spacing: Design.Metrics.space8

                    Text {
                        text: Design.Icons.briefing
                        color: Design.Theme.rubric
                        font.family: Design.Typography.family
                        font.pixelSize: Design.Typography.label
                    }

                    Text {
                        Layout.fillWidth: true
                        text: (objectivesCard.mission_objectives && objectivesCard.mission_objectives.title) ? objectivesCard.mission_objectives.title : qsTr("Objectives")
                        color: Design.Theme.ink
                        elide: Text.ElideRight
                        font.family: Design.Typography.displayFamily
                        font.pixelSize: Design.Typography.subheading
                        font.weight: Design.Typography.bold
                    }

                    Design.IronIconButton {
                        iconText: Design.Icons.close
                        tooltip: qsTr("Hide the objectives (O)")
                        onClicked: hud.objectives_visible = false
                    }
                }

                Design.BriefingLayout {
                    id: objectivesBody

                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    factionId: typeof game !== 'undefined' && game ? game.local_player_nation : ""
                    title: ""
                    summary: ""
                    victoryConditions: objectivesCard.objective_list("victory_conditions")
                    defeatConditions: objectivesCard.objective_list("defeat_conditions")
                    optionalObjectives: objectivesCard.optional_objectives_with_progress()
                    stages: objectivesCard.staged ? objectivesCard.mission.stages : objectivesCard.objective_list("stages")
                    stagesAreVictoryConditions: objectivesCard.staged && objectivesCard.mission.stages_mirror_victory_conditions
                    victoryMode: (objectivesCard.mission_objectives && objectivesCard.mission_objectives.victory_mode) ? objectivesCard.mission_objectives.victory_mode : "any"
                }
            }
        }
    }

    SiteNote {
        id: siteNote

        // While goods are fetched the pointer itself says what is wrong.
        placement: typeof game !== 'undefined' && hud.current_command_mode !== "collect" ? game.placement : null
        costs: hud.wall && hud.wall.site_costs || []
        pointer: typeof game !== 'undefined' ? Qt.point(game.global_cursor_x, game.global_cursor_y) : Qt.point(0, 0)
        room: Qt.rect(Design.Metrics.hudZoneMargin, Design.Metrics.hudZoneMargin, hud.width - 2 * Design.Metrics.hudZoneMargin, bottomPanel.y - 2 * Design.Metrics.hudZoneMargin)
        unit: hud.wall ? hud.wall.unit : 1
    }

    AllyAppealPanel {
        id: allyAppeals

        objectName: "allyAppealPanel"
        anchors.top: parent.top
        anchors.horizontalCenter: hud.appeal_docked ? undefined : parent.horizontalCenter
        anchors.horizontalCenterOffset: -hud.appeal_clearance_shift
        anchors.right: hud.appeal_docked ? parent.right : undefined
        anchors.rightMargin: Design.Metrics.hudZoneMargin
        anchors.topMargin: (hud.appeal_docked ? hud.right_message_bottom : foeTablet.reach) + Design.Metrics.space8

        gate: !hud.commander_rpg_mode

        Behavior on anchors.horizontalCenterOffset  {
            NumberAnimation {
                duration: Design.Motion.deliberate
                easing.type: Design.Motion.standardEasing
            }
        }
    }

    Flickable {
        id: cameraLegendDock
        objectName: "cameraLegendDock"

        anchors.top: parent.top
        anchors.topMargin: Math.max(hud.top_reserved_height, hud.left_stack_bottom) + Design.Metrics.space8
        anchors.left: parent.left
        anchors.leftMargin: Design.Metrics.hudZoneMargin

        readonly property real rightLimit: hud.width - hud.field_map_inset
        width: Math.min(cameraLegend.implicitWidth, Math.max(0, rightLimit - anchors.leftMargin - Design.Metrics.space8))
        height: Math.min(cameraLegend.implicitHeight, Math.max(0, bottomPanel.y - hud.bottom_left_badge_height - y - Design.Metrics.space12))
        contentWidth: width
        contentHeight: cameraLegend.height
        visible: cameraLegend.armed && cameraLegend.gate && height >= Design.Metrics.space24 * 3
        clip: true
        flickableDirection: Flickable.VerticalFlick
        boundsBehavior: Flickable.StopAtBounds
        interactive: contentHeight > height

        ScrollBar.vertical: Design.IronScrollBar {
        }

        WheelHandler {
            target: null
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
            onWheel: function (event) {
                var distance = event.pixelDelta.y || event.angleDelta.y * Design.Metrics.space24 / 120;
                var bottom = cameraLegendDock.contentHeight - cameraLegendDock.height;
                cameraLegendDock.contentY = Math.max(0, Math.min(bottom, cameraLegendDock.contentY - distance));
            }
        }

        CameraLegend {
            id: cameraLegend

            width: cameraLegendDock.width
            shieldsWheel: !cameraLegendDock.interactive
            gate: !hud.commander_rpg_mode && !hud.overlay_active && !hud.tutorial_active && !commanderMessage.showing && !(typeof game !== 'undefined' && game.victory_state !== "")
            onOpen_settings_requested: {
                cameraLegend.dismiss();
                hud.camera_settings_requested();
            }
        }
    }

    UnitInspectPanel {
        id: unitInspectPanel

        anchors.fill: parent
        z: 300
        visible: false
        onVisibleChanged: {
            if (visible) {
                unitInspectPanel.forceActiveFocus();
                Design.UiSound.panelOpen();
            } else {
                Design.UiSound.panelClose();
            }
        }
        onClose_requested: unitInspectPanel.visible = false
    }

    EconomyHelpPanel {
        id: economyHelpPanel

        anchors.fill: parent
        z: 300
        economy: hud.economy
        visible: false
        onVisibleChanged: {
            if (visible) {
                economyHelpPanel.forceActiveFocus();
                Design.UiSound.panelOpen();
            } else {
                Design.UiSound.panelClose();
            }
        }
        onClose_requested: economyHelpPanel.visible = false
    }

    FormationPanel {
        id: formationPanel
        objectName: "formationPanel"

        anchors.bottom: bottomPanel.top
        anchors.bottomMargin: 12
        anchors.left: parent.left
        anchors.leftMargin: hud.bottom_left_margin

        max_height: Math.max(0, bottomPanel.y - hud.left_stack_bottom - Design.Metrics.space16)
        placing: typeof game !== 'undefined' && game.placement !== undefined && game.placement.is_placing_formation
        visible: placing && !hud.commander_rpg_mode
    }

    ControlGroupStrip {
        id: controlGroupStrip

        anchors.bottom: bottomPanel.top
        anchors.bottomMargin: Design.Metrics.space8
        anchors.horizontalCenter: parent.horizontalCenter
        gate: !hud.commander_rpg_mode && !hud.overlay_active && !(typeof game !== 'undefined' && game.is_spectator_mode)
    }

    FormationStatusBadge {
        id: formationStatusBadge

        anchors.bottom: bottomPanel.top
        anchors.bottomMargin: 12
        anchors.left: parent.left
        anchors.leftMargin: hud.bottom_left_margin
        gate: has_formation && any_selected && !formationPanel.placing && !hud.commander_rpg_mode
    }

    WorldProjector {
        id: worldProjector

        anchors.fill: parent
        camera: typeof game !== 'undefined' ? game.camera : null
        topInset: hud.top_reserved_height
        bottomInset: hud.bottom_reserved_height
        active: bridgeDefence.tracking || fieldMarks.tracking || floatingNumbers.tracking || rpgFpvOverlay.visible || tutorialFocusOverlay.visible || commanderMarks.visible || missionWaymark.tracking || watchField.visible
    }

    BridgeDefence {
        id: bridgeDefence

        anchors.fill: parent
        waves: typeof game !== "undefined" && game && !game.is_spectator_mode && game.victory_state === "" ? game.waves : null
        projector: worldProjector
        topMargin: Math.max(hud.top_reserved_height, hud.center_stack_bottom)
        sideMargin: Math.max(hud.left_stack_right, hud.field_map_inset)
        canPan: !hud.commander_rpg_mode && !hud.overlay_active
        paused: hud.game_is_paused
    }

    MissionWaymark {
        id: missionWaymark

        target: hud.missionTarget
        projector: worldProjector
        active: convoyTracker.visible || questLog.visible
        leftInset: hud.left_stack_right
        rightInset: hud.field_map_inset
    }

    WatchField {
        id: watchField

        anchors.fill: parent
        projector: worldProjector
        tale: questLog.tale
        reading: commanderMessage.showing || hud.game_is_paused
        visible: questLog.visible && !hud.overlay_active && !!tale.active
        leftInset: hud.left_stack_right
        rightInset: hud.field_map_inset
    }

    RpgFpvOverlay {
        id: rpgFpvOverlay
        anchors.fill: parent
        bottomInset: bottomPanel.height
        topSideInset: {
            var leftInset = hud.left_stack_right;
            var maxInset = Math.max(leftInset, hud.field_map_inset);
            return maxInset > 0 ? maxInset + Design.Metrics.space8 : 0;
        }
        status: hud.commander_status
        missionTarget: hud.missionTarget
        commander: typeof game !== 'undefined' && game !== null ? game.commander : null
        projector: worldProjector
        plantingFlag: hud.commander_rally_overlay_blocked
        foeReach: foeTablet.reach
        visible: hud.commander_rpg_mode && !hud.commander_finale
    }

    FoeTablet {
        id: foeTablet

        objectName: "foeTablet"
        anchors.top: parent.top
        anchors.horizontalCenter: parent.horizontalCenter
        unit: Math.min(WallStyle.unit_for(hud.height), hud.width / 1290)
        foe: match_facts.game_ready() && game.victory_state === "" && !hud.overlay_active && !hud.commander_finale && !hud.commander_equipment_open ? game.activity.great_foe : null
    }

    RpgFinaleOverlay {
        id: rpgFinaleOverlay

        kind: hud.commander_finale_kind
        victoryTitle: hudVictory.victoryHeadline
        commanderName: hud.commander_status && hud.commander_status["name"] !== undefined ? String(hud.commander_status["name"]) : ""
        z: 2
    }

    TutorialFocusOverlay {
        id: tutorialFocusOverlay

        anchors.fill: parent
        projector: worldProjector
        points: (typeof game !== 'undefined' && game.tutorial && game.tutorial.active) ? game.tutorial.focus_points : []
        bottomInset: bottomPanel.height
        z: 1
        visible: !hud.commander_rpg_mode && points.length > 0
    }

    CommanderCombatMarks {
        id: commanderMarks
        anchors.fill: parent
        z: -0.5
        visible: !hud.commander_rpg_mode && !hud.commander_finale && !hud.overlay_active
        commander: typeof game !== "undefined" ? game.commander : null
        projector: worldProjector
    }

    FloatingNumbers {
        id: floatingNumbers

        anchors.fill: parent
        z: -1
        source: typeof game !== 'undefined' ? game.activity : null
        projector: worldProjector
        combatEnabled: Design.A11y.damageNumbers
        tacticsEnabled: !hud.commander_rpg_mode && !hud.commander_finale && !hud.overlay_active && (typeof game === "undefined" || game.victory_state === "")
        economyEnabled: Design.A11y.economyNumbers
        // The lens leaves the field it stood over.
        visible: !hud.commander_rally_overlay_blocked && !hud.commander_finale
    }

    CommanderMessagePanel {
        id: commanderMessage

        // Led in person, the player reads him as a subtitle under the compass.
        x: compact ? Math.round((parent.width - width) / 2) : parent.width - width - Design.Metrics.hudZoneMargin
        y: compact ? Math.ceil(rpgFpvOverlay.reservedTop) + Design.Metrics.space8 : hud.right_stack_margin(commanderMessage.height)
        maxHeight: Math.max(Design.Metrics.space24 * 6, hud.height - hud.bottom_reserved_height - hud.right_stack_bottom - Design.Metrics.space16)
        compact: hud.commander_rpg_mode
        // He waits his turn while the commander goes through his pack.
        visible: !hud.commander_equipment_open

        z: 200
    }

    WatchEpilogue {
        id: watchEpilogue

        anchors.fill: parent
        z: 300
        won: hudVictory.victoryState === "victory" && !!watchField.tale.active
        waiting: hudVictory.performanceActive
        sonAlive: watchField.sonAlive
    }

    HUDVictory {
        id: hudVictory

        storyHeld: watchEpilogue.pending

        anchors.fill: parent
        strip_top_margin: Design.Metrics.space8
        onReturn_to_main_menu_requested: {
            hud.return_to_main_menu_requested();
        }
        onCampaign_requested: {
            hud.campaign_requested();
        }
        onRetry_requested: {
            hud.retry_requested();
        }
        onCheckpoint_requested: function (slot_name) {
            hud.checkpoint_requested(slot_name);
        }

        Connections {
            function onHud_became_visible() {
                if (typeof game !== 'undefined' && game.victory_state === "")
                    hudVictory.force_hide();
            }

            target: hud
        }
    }
}
