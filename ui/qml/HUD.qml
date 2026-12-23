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
    property int top_panel_height: topPanel.height
    property int bottom_panel_height: bottomPanel.height

    readonly property int bottom_reserved_height: rpgFpvOverlay.visible ? Math.max(bottomPanel.height, Math.ceil(rpgFpvOverlay.reservedBottom)) : bottomPanel.height
    readonly property real top_reserved_height: rpgFpvOverlay.visible ? rpgFpvOverlay.reservedTop : Math.max(topPanel.height, hudTop.barHeight)

    readonly property int left_stack_bottom: questLog.visible ? questLog.y + questLog.height : (convoyTracker.visible ? convoyTracker.y + convoyTracker.height : (waveTracker.visible ? waveTracker.y + waveTracker.height : topPanel.height))
    property int left_overlay_right: 0
    // What else is stacked on the bottom panel's left end, for overlays to clear.
    readonly property int bottom_left_badge_height: formationPanel.visible ? formationPanel.height + Design.Metrics.space12 : (formationStatusBadge.visible ? formationStatusBadge.height + Design.Metrics.space12 : 0)

    readonly property int right_stack_bottom: hudTop.minimapZone.height > 0 ? Math.round(hudTop.minimapZone.y + hudTop.minimapZone.height + Design.Metrics.space8) : topPanel.height + Design.Metrics.space8

    readonly property bool minimap_drag_active: hudTop.minimapDragActive

    readonly property bool commander_message_showing: commanderMessage.showing

    readonly property int right_message_bottom: commanderMessage.showing ? Math.round(commanderMessage.y + commanderMessage.height) : hud.right_stack_bottom

    readonly property int right_column_bottom: hud.appeal_docked && allyAppeals.height > 0 ? Math.round(allyAppeals.y + allyAppeals.height) : hud.right_message_bottom

    property bool overlay_active: false

    property bool objectives_visible: false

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

    readonly property bool modal_panel_open: unitInspectPanel.visible || economyHelpPanel.visible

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

    readonly property int center_stack_bottom: allyAppeals.visible && allyAppeals.height > 0 && !hud.appeal_docked ? Math.round(allyAppeals.y + allyAppeals.height) : topPanel.height

    readonly property Item keyboard_owner: (hudVictory.visible && !hudVictory.collapsed) ? hudVictory : null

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
        hud.objectives_visible = !hud.objectives_visible;
        if (hud.objectives_visible)
            Design.UiSound.panelOpen();
        else
            Design.UiSound.panelClose();
    }

    function right_stack_margin(card_height) {
        var preferred = hud.right_stack_bottom - topPanel.height;
        var latest = hud.height - topPanel.height - hud.bottom_reserved_height - Design.Metrics.space8 - card_height;
        return Math.max(Design.Metrics.space8, Math.min(preferred, latest));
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
    signal hud_became_visible
    signal help_requested

    function item_covers_pointer(item, x, y) {
        if (!item || !item.visible || item.width <= 0 || item.height <= 0)
            return false;
        var local = hud.mapToItem(item, x, y);
        return local.x >= 0 && local.y >= 0 && local.x < item.width && local.y < item.height;
    }

    function blocks_edge_scroll(x, y) {
        if (!hud.visible)
            return false;
        var minimapZone = hudTop.minimapZone;
        return minimapZone.width > 0 && x >= minimapZone.x && y >= minimapZone.y && x < minimapZone.x + minimapZone.width && y < minimapZone.y + minimapZone.height;
    }

    function blocks_world_pointer(x, y) {
        if (!hud.visible)
            return false;
        if (y < hud.top_panel_height)
            return true;
        if (y > (hud.height - hud.bottom_panel_height)) {
            var bottomHud = bottomPanelLoader.item;
            if (bottomHud && bottomHud.blocks_pointer) {
                var local = hud.mapToItem(bottomHud, x, y);
                return bottomHud.blocks_pointer(local.x, local.y);
            }
            return true;
        }
        if (hud.blocks_edge_scroll(x, y))
            return true;
        var floating = [cameraLegendDock, commanderMessage, questLog, convoyTracker, waveTracker, economyCoach, allyAppeals, objectivesCard, placementHintBar, hudVictory.strip];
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
        anchors.leftMargin: Design.Metrics.hudZoneMargin
        anchors.bottomMargin: hud.bottom_panel_height + hud.bottom_left_badge_height + Design.Metrics.space8
        visible: Core.UiPreferences.showFps
        text: ""
        color: Design.Theme.textSecondary
        font.family: "monospace"
        font.pixelSize: Design.Typography.caption
    }

    Item {
        id: topPanel

        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: hudTop.directControl ? hudTop.barHeight + Design.Metrics.space8 : Math.max(hudTop.barHeight, parent.height * 0.08)
        opacity: hud.commander_finale ? 0.0 : 1.0
        enabled: !hud.commander_finale

        Behavior on opacity  {
            NumberAnimation {
                duration: Design.Motion.reducedMotion ? 0 : Design.Motion.normal
            }
        }

        HUDTop {
            id: hudTop

            anchors.fill: parent
            game_is_paused: hud.game_is_paused
            current_speed: hud.current_speed
            speed_locked: hud.speed_locked
            commander_rpg_mode: hud.commander_rpg_mode
            directControl: hud.commander_rpg_mode && !hud.commander_rally_overlay_blocked
            watchTarget: questLog.visible ? (questLog.target.id || "") : ""
            onPause_toggled: {
                hud.pause_toggled();
            }
            onSpeed_changed: function (s) {
                hud.speed_changed(s);
            }
            onEconomy_help_requested: economyHelpPanel.visible = true
            onHelp_requested: hud.help_requested()
            objectives_visible: hud.objectives_visible
            onObjectives_toggled: hud.toggle_objectives()
            camera_legend_visible: hud.camera_legend_visible
            onCamera_legend_toggled: {
                if (hud.camera_legend_visible)
                    Core.UiHints.dismiss("camera_legend");
                else
                    Core.UiHints.reveal("camera_legend");
            }
        }
    }

    Item {
        id: bottomPanel

        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right

        readonly property int baseHeight: Design.Metrics.bottomBarHeight(parent.height, hud.commander_rpg_mode)
        readonly property int extraHeight: (!hud.commander_rpg_mode && bottomPanelLoader.item && bottomPanelLoader.item.extra_height !== undefined) ? bottomPanelLoader.item.extra_height : 0

        height: {
            if (hud.commander_rpg_mode && !hud.commander_rally_overlay_blocked)
                return 0;
            if (bottomPanelLoader.item && bottomPanelLoader.item.idle_height > 0)
                return bottomPanelLoader.item.idle_height;
            return Math.round(Design.Metrics.grownBottomBarHeight(parent.height, baseHeight, extraHeight));
        }
        visible: height > 0
        clip: true

        Design.IronStill {
            anchors.fill: parent

            Loader {
                id: bottomPanelLoader
                anchors.fill: parent
                sourceComponent: {
                    if (typeof game === 'undefined')
                        return rtsBottomHudComponent;
                    if (game.is_spectator_mode)
                        return spectatorBottomHudComponent;
                    return game.commander.mode_state === "active" ? commanderBottomHudComponent : rtsBottomHudComponent;
                }
            }
        }

        Component {
            id: spectatorBottomHudComponent

            HUDBottomSpectator {
                objectName: "spectatorBottomHud"
                anchors.fill: parent
                selection_tick: hud.selection_tick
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

        Component {
            id: commanderBottomHudComponent

            HUDBottomCommander {
                anchors.fill: parent
                external_status: hud.commander_status
            }
        }
    }

    Design.IronPanel {
        id: activeObjectiveCard

        readonly property bool canFocusTarget: hudTop.missionStaged && game.mission.active_has_target

        objectName: "activeObjectiveCard"
        anchors.top: topPanel.bottom
        anchors.left: parent.left
        anchors.topMargin: Design.Metrics.space8
        anchors.leftMargin: Design.Metrics.hudZoneMargin
        width: Math.min(Design.A11y.scaled(320), Math.max(Design.A11y.scaled(200), objectiveCardContent.implicitWidth + Design.Metrics.space24))
        implicitHeight: objectiveCardContent.implicitHeight + Design.Metrics.space16
        raised: true
        still: true

        visible: !convoyTracker.active && !hudTop.objectiveShownInline && !questLog.visible && hudTop.primaryObjectiveText !== "" && !hud.commander_finale && !(typeof game !== 'undefined' && game.is_spectator_mode)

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
                color: Design.Theme.accent
                font.family: Design.Typography.family
                font.pixelSize: Design.Typography.body
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: Design.Metrics.space2

                Text {
                    Layout.fillWidth: true
                    Layout.maximumWidth: Design.A11y.scaled(270)
                    text: hudTop.primaryObjectiveText
                    color: Design.Theme.textPrimary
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
                    text: hudTop.objectiveCompactText !== "" ? hudTop.objectiveCompactText : hudTop.objectiveDetailText
                    color: Design.Theme.accent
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
                text: hudTop.objective_tooltip(activeObjectiveCard.canFocusTarget)
            }
        }
    }

    ConvoyTracker {
        id: convoyTracker

        anchors.top: topPanel.bottom
        anchors.topMargin: Math.max(0, hudTop.barHeight - topPanel.height) + Design.Metrics.space8
        anchors.left: parent.left
        anchors.leftMargin: Design.Metrics.hudZoneMargin
        width: Math.min(implicitWidth, Math.max(Design.A11y.scaled(190), hud.width * 0.31))
        convoy: hud.convoy
        engagedPhase: (typeof game !== 'undefined' && game && game.waves) ? game.waves.current_phase : 0
        totalPhases: (typeof game !== 'undefined' && game && game.waves) ? game.waves.total_phases : 0
        visible: active && !hud.commander_finale && (typeof game === 'undefined' || game.victory_state === "")
    }

    WaveTracker {
        id: waveTracker

        anchors.top: topPanel.bottom
        anchors.left: parent.left
        anchors.topMargin: Design.Metrics.space8 + (activeObjectiveCard.visible ? activeObjectiveCard.height + Design.Metrics.space8 : 0)
        anchors.leftMargin: Design.Metrics.hudZoneMargin

        visible: has_waves && !convoyTracker.active && !hud.commander_finale && !(typeof game !== 'undefined' && game.tutorial && game.tutorial.holds_mission_clock)
    }

    MissionDeadline {
        id: missionDeadline

        anchors.top: topPanel.bottom
        anchors.left: parent.left
        anchors.leftMargin: Design.Metrics.hudZoneMargin
        anchors.topMargin: Design.Metrics.space8 + (activeObjectiveCard.visible ? activeObjectiveCard.height + Design.Metrics.space8 : 0) + (waveTracker.visible ? waveTracker.height + Design.Metrics.space8 : 0)

        visible: has_deadline && !hud.commander_finale
    }

    QuestLog {
        id: questLog

        directControl: hud.commander_rpg_mode
        width: Math.min(implicitWidth, Math.max(Design.A11y.scaled(190), hud.width * 0.31))

        anchors.top: topPanel.bottom
        anchors.left: parent.left
        anchors.leftMargin: Design.Metrics.hudZoneMargin
        anchors.topMargin: Design.Metrics.space8 + (activeObjectiveCard.visible ? activeObjectiveCard.height + Design.Metrics.space8 : 0) + (waveTracker.visible ? waveTracker.height + Design.Metrics.space8 : 0) + (missionDeadline.visible ? missionDeadline.height + Design.Metrics.space8 : 0)

        visible: has_quests && !hud.commander_finale && (typeof game === 'undefined' || (game.victory_state === "" && !game.is_spectator_mode))
    }

    ErrandTracker {
        id: errandTracker

        anchors.top: topPanel.bottom
        anchors.left: parent.left
        anchors.leftMargin: Design.Metrics.hudZoneMargin
        anchors.topMargin: Design.Metrics.space8 + (activeObjectiveCard.visible ? activeObjectiveCard.height + Design.Metrics.space8 : 0) + (waveTracker.visible ? waveTracker.height + Design.Metrics.space8 : 0) + (missionDeadline.visible ? missionDeadline.height + Design.Metrics.space8 : 0)
        width: Math.min(implicitWidth, Math.max(Design.A11y.scaled(190), hud.width * 0.2))

        errands: (typeof game !== 'undefined' && game && game.mission && game.mission.errands) || []
        visible: active && hud.commander_rpg_mode && !hud.commander_finale && (typeof game === 'undefined' || game.victory_state === "")
    }

    EconomyCoach {
        id: economyCoach

        anchors.top: topPanel.bottom
        anchors.left: parent.left
        anchors.leftMargin: Design.Metrics.hudZoneMargin
        anchors.topMargin: Design.Metrics.space8 + (activeObjectiveCard.visible ? activeObjectiveCard.height + Design.Metrics.space8 : 0) + (waveTracker.visible ? waveTracker.height + Design.Metrics.space8 : 0) + (missionDeadline.visible ? missionDeadline.height + Design.Metrics.space8 : 0) + (questLog.visible ? questLog.height + Design.Metrics.space8 : 0)

        economy: hud.economy
        gate: !convoyTracker.active && !hud.commander_rpg_mode && !!hud.economy && hud.economy.coach_visible
        onHelp_requested: economyHelpPanel.visible = true
    }

    PlacementHintBar {
        id: placementHintBar

        readonly property int leftClearance: Math.max(Design.Metrics.hudZoneMargin, hud.left_overlay_right)
        readonly property int availableCenterWidth: Math.max(0, hud.width - leftClearance - Design.Metrics.hudZoneMargin)

        anchors.bottom: bottomPanel.top
        anchors.bottomMargin: Design.Metrics.space12
        x: Math.round(leftClearance + Math.max(0, (availableCenterWidth - width) / 2))

        placement: typeof game !== 'undefined' ? game.placement : null
        maximumWidth: Math.min(Design.Metrics.space24 * 30, availableCenterWidth)
    }

    AllyAppealPanel {
        id: allyAppeals

        objectName: "allyAppealPanel"
        anchors.top: topPanel.bottom
        anchors.horizontalCenter: hud.appeal_docked ? undefined : parent.horizontalCenter
        anchors.horizontalCenterOffset: -hud.appeal_clearance_shift
        anchors.right: hud.appeal_docked ? parent.right : undefined
        anchors.rightMargin: Design.Metrics.hudZoneMargin
        anchors.topMargin: hud.appeal_docked ? Math.max(Design.Metrics.space8, hud.right_message_bottom - topPanel.height + Design.Metrics.space8) : Design.Metrics.space8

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
        anchors.topMargin: Math.max(hud.top_reserved_height, hud.left_stack_bottom, activeObjectiveCard.visible ? activeObjectiveCard.y + activeObjectiveCard.height : 0, missionDeadline.visible ? missionDeadline.y + missionDeadline.height : 0, economyCoach.visible ? economyCoach.y + economyCoach.height : 0) + Design.Metrics.space8
        anchors.left: parent.left
        anchors.leftMargin: Design.Metrics.hudZoneMargin

        readonly property real rightLimit: hudTop.minimapZone.width > 0 ? hudTop.minimapZone.x : hud.width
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
        anchors.leftMargin: 16

        max_height: Math.max(0, bottomPanel.y - (waveTracker.y + waveTracker.height) - Design.Metrics.space16)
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
        anchors.leftMargin: 16
        gate: has_formation && any_selected && !formationPanel.placing && !hud.commander_rpg_mode
    }

    Design.IronPanel {
        id: objectivesCard

        still: true

        property var mission_objectives: null

        readonly property var mission: (typeof game !== 'undefined' && game && game.mission) ? game.mission : null
        readonly property bool staged: objectivesCard.mission !== null && objectivesCard.mission.staged
        readonly property int max_height: Math.max(Design.Metrics.space24 * 6, bottomPanel.y - objectivesCard.y - Design.Metrics.space16 - (formationStatusBadge.visible ? formationStatusBadge.height + Design.Metrics.space12 : 0))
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

        anchors.top: topPanel.bottom
        anchors.left: parent.left
        anchors.leftMargin: Design.Metrics.hudZoneMargin
        anchors.topMargin: Design.Metrics.space8 + (convoyTracker.visible ? convoyTracker.height + Design.Metrics.space8 : 0) + (activeObjectiveCard.visible ? activeObjectiveCard.height + Design.Metrics.space8 : 0) + (waveTracker.visible ? waveTracker.height + Design.Metrics.space8 : 0) + (missionDeadline.visible ? missionDeadline.height + Design.Metrics.space8 : 0) + (questLog.visible ? questLog.height + Design.Metrics.space8 : 0) + (economyCoach.visible ? economyCoach.height + Design.Metrics.space8 : 0)
        width: Math.max(Design.Metrics.space24 * 10, Math.min(Design.A11y.scaled(380), Math.round(hud.width * 0.36)))
        height: Math.min(objectivesCard.max_height, objectivesCard.natural_height)
        visible: hud.objectives_visible && !hud.commander_rpg_mode && !formationPanel.placing && !hud.tutorial_active && !(typeof game !== 'undefined' && game.is_spectator_mode)
        raised: true
        z: 50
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
                    color: Design.Theme.accent
                    font.family: Design.Typography.family
                    font.pixelSize: Design.Typography.label
                }

                Text {
                    Layout.fillWidth: true
                    text: (objectivesCard.mission_objectives && objectivesCard.mission_objectives.title) ? objectivesCard.mission_objectives.title : qsTr("Objectives")
                    color: Design.Theme.textPrimary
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

    WorldProjector {
        id: worldProjector

        anchors.fill: parent
        camera: typeof game !== 'undefined' ? game.camera : null
        topInset: rpgFpvOverlay.visible ? hud.top_reserved_height : topPanel.height
        bottomInset: hud.bottom_reserved_height
        active: floatingNumbers.visible || rpgFpvOverlay.visible || tutorialFocusOverlay.visible || commanderMarks.visible || missionWaymark.tracking
    }

    MissionWaymark {
        id: missionWaymark

        target: hud.missionTarget
        projector: worldProjector
        active: convoyTracker.visible || questLog.visible
        leftInset: convoyTracker.visible ? convoyTracker.x + convoyTracker.width : questLog.x + questLog.width
        rightInset: hudTop.minimapZone.width > 0 ? hud.width - hudTop.minimapZone.x : 0
    }

    RpgFpvOverlay {
        id: rpgFpvOverlay
        anchors.fill: parent
        bottomInset: bottomPanel.height
        topInset: hudTop.directControl && topWidth >= scaled(180) ? 0 : Math.max(topPanel.height, hudTop.barHeight)
        topSideInset: {
            var leftInset = questLog.visible ? questLog.x + questLog.width : (convoyTracker.visible ? convoyTracker.x + convoyTracker.width : (activeObjectiveCard.visible ? activeObjectiveCard.x + activeObjectiveCard.width : 0));
            var minimapInset = hudTop.minimapZone.width > 0 ? hud.width - hudTop.minimapZone.x : 0;
            var maxInset = Math.max(leftInset, minimapInset, hudTop.directControl ? hudTop.barRight : 0);
            return maxInset > 0 ? maxInset + Design.Metrics.space8 : 0;
        }
        status: hud.commander_status
        missionTarget: hud.missionTarget
        commander: typeof game !== 'undefined' && game !== null ? game.commander : null
        projector: worldProjector
        visible: hud.commander_rpg_mode && !hud.commander_rally_overlay_blocked && !hud.commander_finale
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
        topInset: topPanel.height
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
        economyEnabled: Design.A11y.economyNumbers
        visible: !hud.commander_rally_overlay_blocked
    }

    CommanderMessagePanel {
        id: commanderMessage

        // Led in person, the player reads him as a subtitle under the compass.
        x: compact ? Math.round((parent.width - width) / 2) : parent.width - width - Design.Metrics.hudZoneMargin
        y: compact ? Math.ceil(rpgFpvOverlay.reservedTop) + Design.Metrics.space8 : topPanel.height + hud.right_stack_margin(commanderMessage.height)
        maxHeight: Math.max(Design.Metrics.space24 * 6, hud.height - hud.bottom_reserved_height - hud.right_stack_bottom - Design.Metrics.space16)
        compact: hud.commander_rpg_mode
        // He waits his turn while the commander goes through his pack.
        visible: !hud.commander_equipment_open

        z: 200
    }

    HUDVictory {
        id: hudVictory

        anchors.fill: parent
        strip_top_margin: topPanel.height + Design.Metrics.space8
        onReturn_to_main_menu_requested: {
            hud.return_to_main_menu_requested();
        }
        onCampaign_requested: {
            hud.campaign_requested();
        }
        onRetry_requested: {
            hud.retry_requested();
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
