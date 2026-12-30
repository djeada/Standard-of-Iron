import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Window 2.15
import StandardOfIron 1.0
import StandardOfIron.Core 1.0 as Core
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0

ApplicationWindow {
    id: mainWindow

    // Every control inherits the interface face from here, and every plain
    // tooltip the parchment and ink the design tooltips are written on.
    font.family: Design.Typography.family
    palette.toolTipBase: Design.Theme.parchment
    palette.toolTipText: Design.Theme.ink

    property alias game_view: gameViewItem
    property bool menu_visible: true
    property bool game_started: false
    readonly property int watchSecond: {
        const watch = game_started && typeof game !== "undefined" && game.mission ? game.mission.watch : null;
        return watch && watch.elapsed !== undefined ? watch.elapsed : -1;
    }
    onWatchSecondChanged: Design.Notifications.expireWatch(watchSecond)
    readonly property bool watching_replay: typeof game !== "undefined" && game.setup.replay.active
    readonly property var network_session: typeof game !== "undefined" ? game.setup.multiplayer : null
    readonly property string network_phase: network_session ? network_session.state.phase : "idle"
    property bool game_paused: false
    readonly property bool edge_scroll_disabled: gameViewItem.camera_pan_active || !mainWindow.active || mainWindow.overlay_active || hud.commander_rpg_mode || hud.minimap_drag_active || match_chat.open

    property bool suppress_modals: false

    readonly property bool overlay_active: mainWindow.menu_visible || mapSelect.visible || missions_screen.visible || campaign_screen.visible || save_game_panel.visible || load_game_panel.visible || replay_library.visible || mods_panel.visible || multiplayer_screen.visible || settingsPanel.visible || objectivesPanel.visible || help_panel.visible || commander_preview.visible || abandon_battle_dialog.visible || quickload_dialog.visible || error_dialog.visible
    readonly property bool simulation_suspended: mainWindow.game_started && (mainWindow.game_paused || mainWindow.overlay_active || hud.modal_panel_open)

    property bool capture_view_ready: false
    property bool capture_view_settled: false
    property bool capture_tutorial_requested: false

    property var pending_launch: null

    Component {
        id: sharedTooltipBackground

        Design.IronParchment {
        }
    }

    Component {
        id: sharedTooltipText

        Text {
            color: Design.Theme.ink
            font.family: Design.Typography.family
            font.pixelSize: Design.Typography.caption
            wrapMode: Text.WordWrap
        }
    }

    Item {
        id: sharedTooltipAnchor
    }

    function theme_shared_tooltip() {
        var tip = sharedTooltipAnchor.ToolTip.toolTip;
        if (!tip)
            return;
        tip.delay = Design.Metrics.tooltipDelay;
        tip.timeout = 8000;
        tip.padding = Design.Metrics.space8;
        var host = (tip.contentItem && tip.contentItem.parent) ? tip.contentItem.parent : sharedTooltipAnchor;
        tip.background = sharedTooltipBackground.createObject(host);
        var body = sharedTooltipText.createObject(host, {
                "text": Qt.binding(function () {
                        return tip.text;
                    }),
                "width": Qt.binding(function () {
                        return tip.availableWidth;
                    })
            });
        body.parent = null;
        tip.contentItem = body;
        tip.implicitWidth = Qt.binding(function () {
                return Math.min(body.implicitWidth + tip.leftPadding + tip.rightPadding, Design.Metrics.tooltipWidth);
            });
        tip.implicitHeight = Qt.binding(function () {
                return body.contentHeight + tip.topPadding + tip.bottomPadding;
            });
    }

    function keyboard_focus_target() {
        if (mainWindow.menu_visible)
            return mainMenu;
        var overlays = [commander_preview, load_game_panel, replay_library, mods_panel, multiplayer_screen, save_game_panel, settingsPanel, objectivesPanel, help_panel, mapSelect, campaign_screen, missions_screen];
        for (var i = 0; i < overlays.length; ++i) {
            if (overlays[i].visible)
                return overlays[i];
        }
        if (hud.visible && hud.keyboard_owner)
            return hud.keyboard_owner;
        if (mainWindow.game_started)
            return gameViewItem;
        return null;
    }

    function item_accepts_text(item) {
        return item !== null && item !== undefined && typeof item.cursorPosition !== 'undefined' && typeof item.selectAll === 'function';
    }

    function item_within(item, ancestor) {
        var probe = item;
        while (probe) {
            if (probe === ancestor)
                return true;
            probe = probe.parent;
        }
        return false;
    }

    function keyboard_focus_needs_restore(item, target) {
        if (!target || item === target)
            return false;
        if (!item)
            return true;
        if (mainWindow.item_accepts_text(item))
            return false;
        if (target === gameViewItem)
            return mainWindow.item_within(item, hud) || mainWindow.item_within(item, tutorial_overlay) || !mainWindow.item_within(item, gameViewItem);
        return !mainWindow.item_within(item, target);
    }

    onActiveFocusItemChanged: {
        if (!mainWindow.keyboard_focus_needs_restore(mainWindow.activeFocusItem, mainWindow.keyboard_focus_target()))
            return;
        Qt.callLater(function () {
                var target = mainWindow.keyboard_focus_target();
                if (mainWindow.keyboard_focus_needs_restore(mainWindow.activeFocusItem, target))
                    target.forceActiveFocus();
            });
    }

    function confirm_leaving_battle(launch, restarting) {
        var battle_decided = typeof game !== 'undefined' && game.victory_state !== "";
        if (!mainWindow.game_started || battle_decided) {
            launch();
            return;
        }
        mainWindow.pending_launch = launch;
        abandon_battle_dialog.restarting = restarting === true;
        abandon_battle_dialog.open();
    }

    function show_view(name) {
        if (name === "multiplayer" && mainMenu.mods_active)
            name = "mods";
        if (name === "mods" && mainWindow.game_started)
            return;
        mainWindow.suppress_modals = true;
        if (typeof game !== 'undefined' && game.clear_error)
            game.clear_error();
        error_dialog.close();
        mainWindow.menu_visible = (name === "menu");
        mapSelect.visible = (name === "skirmish");
        missions_screen.visible = (name === "missions");
        campaign_screen.visible = (name === "campaign");
        settingsPanel.visible = (name === "settings");
        load_game_panel.visible = (name === "load");
        replay_library.visible = (name === "replays");
        mods_panel.visible = (name === "mods");
        multiplayer_screen.visible = (name === "multiplayer");
        save_game_panel.visible = (name === "save");
        objectivesPanel.visible = (name === "briefing");
        help_panel.visible = (name === "help");
        commander_preview.visible = (name === "commander");
        if (name === "hud" || name === "rpg" || name === "tutorial") {
            mainWindow.game_started = true;
            mainWindow.menu_visible = false;
        }
        if (name === "tutorial") {
            var tutorial = (typeof game !== 'undefined') ? game.tutorial : null;
            if (tutorial && !mainWindow.capture_tutorial_requested) {
                mainWindow.capture_tutorial_requested = true;
                if (tutorial.start)
                    tutorial.start();
                help_panel.visible = false;
                mainWindow.game_paused = false;
                gameViewItem.forceActiveFocus();
            }
            mainWindow.capture_view_ready = gameViewItem.renderer_ready && !!tutorial && tutorial.active && !game.is_loading && !load_screen.visible;
            mainWindow.sync_audio_context();
            return;
        }
        if (name === "rpg") {
            mainWindow.game_paused = false;
            if (typeof game !== 'undefined' && game.commander.mode_state !== "active" && game.commander.toggle_mode)
                game.commander.toggle_mode();
            mainWindow.capture_view_ready = gameViewItem.renderer_ready && typeof game !== 'undefined' && !game.is_loading && !load_screen.visible && game.commander.mode_state === "active";
        } else if (name === "hud") {
            mainWindow.capture_view_ready = gameViewItem.renderer_ready && typeof game !== 'undefined' && !game.is_loading && !load_screen.visible;
        } else {
            mainWindow.capture_view_ready = gameViewItem.renderer_ready;
        }
        mainWindow.sync_audio_context();
    }

    function start_tutorial() {
        if (typeof game === 'undefined' || !game.tutorial || !game.tutorial.start)
            return;
        mainWindow.confirm_leaving_battle(function () {
                game.tutorial.start();
                help_panel.visible = false;
                mainWindow.menu_visible = false;
                mainWindow.game_started = true;
                mainWindow.game_paused = false;
                gameViewItem.forceActiveFocus();
            });
    }

    function open_help(from_menu) {
        help_panel.from_menu = from_menu;
        help_panel.visible = true;
        if (from_menu)
            mainWindow.menu_visible = false;
    }

    property var continue_slot: null

    function refresh_continue_slot() {
        if (typeof game === 'undefined' || !game.saves || !game.saves.most_recent_loadable_slot) {
            mainWindow.continue_slot = null;
            return;
        }
        var slot = game.saves.most_recent_loadable_slot();
        mainWindow.continue_slot = (slot && slot.slot_name) ? slot : null;
    }

    function describe_slot(slot) {
        if (!slot)
            return "";
        var when = new Date(slot.timestamp);
        var stamp = isNaN(when.getTime()) ? "" : Qt.formatDateTime(when, "d MMM hh:mm");
        var generated = /^(autosave|quicksave)([_ -]?\d+)?$/i.test(slot.title || slot.slot_name || "");
        var place = (slot.metadata && slot.metadata.mission_title) ? slot.metadata.mission_title : (slot.map_name || "");
        var name = generated && place !== "" ? place : (slot.title || slot.slot_name);
        return stamp === "" ? name : qsTr("%1 · %2").arg(name).arg(stamp);
    }

    property bool load_ended_the_match: false

    function push_simulation_suspended() {
        gameViewItem.set_paused(mainWindow.simulation_suspended);
    }

    function start_load(slot_name) {
        if (typeof game === 'undefined' || !game.saves.load_from_slot)
            return;
        mainWindow.load_ended_the_match = false;
        game.saves.load_from_slot(slot_name);
        if (mainWindow.load_ended_the_match)
            return;
        load_game_panel.visible = false;
        mainWindow.menu_visible = false;
        mainWindow.game_started = true;
        mainWindow.game_paused = false;
        mainWindow.push_simulation_suspended();
        gameViewItem.forceActiveFocus();
    }

    function request_quickload() {
        if (typeof game === 'undefined' || !game.saves.has_save_slot)
            return false;
        if (mainMenu.networked) {
            save_progress_overlay.show_notice(qsTr("A multiplayer match cannot load a save."), true);
            return true;
        }
        if (!game.saves.has_save_slot("quicksave")) {
            save_progress_overlay.show_notice(qsTr("There is no quicksave to load."), true);
            return true;
        }
        if (!mainWindow.game_started) {
            mainWindow.start_load("quicksave");
            return true;
        }
        quickload_dialog.open();
        return true;
    }

    function return_to_main_menu() {
        mainWindow.menu_visible = true;
        mainMenu.forceActiveFocus();
    }

    function leave_decided_battle() {
        var decided = mainWindow.game_started && typeof game !== 'undefined' && game.victory_state !== "";
        if (decided && game.setup && game.setup.abandon_current_match) {
            game.setup.abandon_current_match();
            return;
        }
        mainWindow.return_to_main_menu();
    }

    function restart_current_match() {
        if (typeof game === 'undefined' || !game.setup || !game.setup.restart_current_match)
            return false;
        if (!game.setup.restart_current_match())
            return false;
        mainWindow.menu_visible = false;
        mainWindow.game_started = true;
        mainWindow.game_paused = false;
        mainWindow.push_simulation_suspended();
        gameViewItem.forceActiveFocus();
        return true;
    }

    function request_menu_toggle() {
        if (mainWindow.watching_replay) {
            game.setup.abandon_current_match();
            return true;
        }
        if (typeof game !== 'undefined' && game.placement) {
            if (game.placement.is_placing_construction && game.placement.on_construction_cancel) {
                game.placement.on_construction_cancel();
                return true;
            }
            if (game.placement.is_placing_formation && game.placement.on_formation_cancel) {
                game.placement.on_formation_cancel();
                return true;
            }
        }
        if (gameViewItem.is_rally_placement && gameViewItem.is_rally_placement()) {
            gameViewItem.cancel_rally_placement();
            return true;
        }
        if (mainWindow.menu_visible) {
            if (mainWindow.game_started)
                mainWindow.menu_visible = false;
            return true;
        }
        if (mainWindow.overlay_active)
            return false;
        // An order that still waits for its target is put away before the menu opens.
        if (typeof game !== 'undefined' && game.cursor_mode !== "normal") {
            game.cursor_mode = "normal";
            return true;
        }
        mainWindow.return_to_main_menu();
        return true;
    }

    // The lobby has agreed on a battle: hand the screen to it, as starting a
    // skirmish does.
    onNetwork_phaseChanged: {
        if (mainWindow.network_phase !== "starting" && mainWindow.network_phase !== "playing")
            return;
        if (mainWindow.game_started && !multiplayer_screen.visible)
            return;
        multiplayer_screen.visible = false;
        mainWindow.menu_visible = false;
        mainWindow.game_started = true;
        mainWindow.game_paused = false;
        gameViewItem.forceActiveFocus();
    }

    function note_objectives_opened() {
        if (typeof game !== 'undefined' && game.tutorial && game.tutorial.note_objectives_opened)
            game.tutorial.note_objectives_opened();
    }

    function sync_audio_context() {
        if (typeof game === 'undefined' || !game.set_audio_frontend_context)
            return;
        if (campaign_screen.visible) {
            game.set_audio_frontend_context("campaign");
        } else if (mainWindow.menu_visible || mapSelect.visible || missions_screen.visible || replay_library.visible || mods_panel.visible || multiplayer_screen.visible || (!mainWindow.game_started && (save_game_panel.visible || load_game_panel.visible || settingsPanel.visible || objectivesPanel.visible || help_panel.visible))) {
            game.set_audio_frontend_context("menu");
        } else {
            game.set_audio_frontend_context("battle");
        }
    }

    width: 1280
    height: 720
    readonly property string window_mode: UiPreferences.displayWindowMode
    flags: window_mode === "borderless" ? (Qt.Window | Qt.FramelessWindowHint) : Qt.Window
    visibility: {
        if (window_mode === "windowed")
            return Window.Windowed;
        if (window_mode === "borderless")
            return Window.Maximized;
        return Window.FullScreen;
    }
    visible: true
    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true
    title: qsTr("Standard of Iron - RTS game")
    color: Design.Theme.night
    Component.onCompleted: {
        mainWindow.theme_shared_tooltip();
        Design.UiSound.audioSystem = (typeof game !== 'undefined') ? game.audio_system : null;
        sync_audio_context();
        mainWindow.refresh_continue_slot();
    }

    onMenu_visibleChanged: {
        if (menu_visible) {
            Design.Notifications.clear();
            mainWindow.refresh_continue_slot();
        }
    }

    onSimulation_suspendedChanged: {
        mainWindow.push_simulation_suspended();
    }

    Design.GameShell {
        anchors.fill: parent
        z: -10

        faction: mainWindow.game_started && typeof game !== 'undefined' ? game.local_player_nation : ""
    }

    GameView {
        id: gameViewItem

        under_interface: (x, y) => hud.blocks_world_pointer(x, y)

        anchors.fill: parent
        z: 0
        focus: !mainWindow.overlay_active
        visible: game_started
        onChat_requested: match_chat.open_chat()
    }

    HUD {
        id: hud

        objectName: "gameHud"
        speed_locked: mainWindow.network_phase !== "idle"
        anchors.fill: parent
        z: 1
        visible: !mainWindow.menu_visible && game_started && !mainWindow.watching_replay
        overlay_active: mainWindow.overlay_active
        game_is_paused: mainWindow.game_paused
        onActiveFocusChanged: {
            if (activeFocus)
                gameViewItem.forceActiveFocus();
        }
        onPause_toggled: {
            mainWindow.game_paused = !mainWindow.game_paused;
            gameViewItem.forceActiveFocus();
        }
        onSpeed_changed: function (speed) {
            gameViewItem.set_game_speed(speed);
            gameViewItem.forceActiveFocus();
        }
        onCommand_mode_changed: function (mode) {
            console.log("Main: Command mode changed to:", mode);
            if (typeof game !== 'undefined') {
                console.log("Main: Setting game.cursor_mode property to", mode);
                game.cursor_mode = mode;
            } else {
                console.log("Main: game is undefined");
            }
            gameViewItem.forceActiveFocus();
        }
        onRecruit_unit: function (unit_type) {
            if (typeof game !== 'undefined' && game.production.recruit_near_selected)
                game.production.recruit_near_selected(unit_type);
            gameViewItem.forceActiveFocus();
        }
        onReturn_to_main_menu_requested: {
            mainWindow.leave_decided_battle();
        }
        onCampaign_requested: {
            mainWindow.menu_visible = false;
            campaign_screen.visible = true;
            mainWindow.sync_audio_context();
        }
        onHelp_requested: mainWindow.open_help(false)
        onCamera_settings_requested: mainWindow.show_view("settings")
        onRetry_requested: mainWindow.restart_current_match()
        onCheckpoint_requested: function (slot_name) { mainWindow.start_load(slot_name); }
        left_overlay_right: tutorial_overlay.visible ? Math.round(tutorial_overlay.x + tutorial_overlay.width + Design.Metrics.space8) : 0
    }

    ReplayControls {
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Design.Metrics.space12
        anchors.horizontalCenter: parent.horizontalCenter
        width: Math.min(parent.width - Design.Metrics.space24, 800)
        z: 11
        visible: mainWindow.game_started && mainWindow.watching_replay && !mainWindow.overlay_active && !game.is_loading
        engine: game
        replay: game.setup.replay
        paused: mainWindow.game_paused
        onPause_requested: {
            mainWindow.game_paused = !mainWindow.game_paused;
            gameViewItem.forceActiveFocus();
        }
        onSeek_requested: function (tick) {
            if (game.setup.replay.seek(tick)) {
                mainWindow.game_paused = true;
                gameViewItem.forceActiveFocus();
            }
        }
        onExit_requested: game.setup.abandon_current_match()
    }

    MouseArea {
        id: commanderCursorOverlay

        anchors.fill: parent
        z: 11
        visible: gameViewItem.commander_cursor_hidden
        enabled: visible
        acceptedButtons: Qt.NoButton
        hoverEnabled: true
        propagateComposedEvents: true
        preventStealing: false
        cursorShape: Qt.BlankCursor
    }

    TutorialOverlay {
        id: tutorial_overlay

        anchors.top: parent.top
        anchors.left: parent.left
        anchors.topMargin: hud.left_stack_bottom + Design.Metrics.space8
        anchors.leftMargin: Design.Metrics.hudZoneMargin
        max_height: Math.max(Design.Metrics.space24 * 6, hud.height - hud.bottom_panel_height - hud.bottom_left_badge_height - anchors.topMargin - Design.Metrics.space12)
        z: 10.5
        visible: active && mainWindow.game_started && !mainWindow.watching_replay && !mainWindow.overlay_active && !hud.commander_rpg_mode && !hud.modal_panel_open
        game_is_paused: mainWindow.game_paused
        onPause_requested: {
            mainWindow.game_paused = !mainWindow.game_paused;
            gameViewItem.forceActiveFocus();
        }
        onHelp_requested: mainWindow.open_help(false)
    }

    Design.NotificationHost {
        id: notification_host

        anchors.top: parent.top
        anchors.right: parent.right
        anchors.topMargin: hud.visible ? hud.right_column_bottom + Design.Metrics.space8 : Design.Metrics.space24 * 3
        anchors.rightMargin: Design.Metrics.space16
        maxHeight: hud.visible && hud.commander_rpg_mode ? Math.max(0, hud.height - hud.bottom_reserved_height - anchors.topMargin - Design.Metrics.space8) : -1
        z: 12
        visible: mainWindow.game_started && !mainWindow.watching_replay && !mainWindow.menu_visible && game.victory_state === ""

        opacity: hud.visible && (hud.commander_finale || hud.commander_equipment_open) ? 0.0 : 1.0

        Behavior on opacity  {
            NumberAnimation {
                duration: Design.Motion.normal
            }
        }
    }

    Column {
        id: pause_overlay

        objectName: "pauseBanner"
        anchors.top: parent.top
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.topMargin: Math.max(hud.center_stack_bottom, hud.top_reserved_height) + Design.Metrics.space8
        z: 10
        visible: mainWindow.game_paused && game_started && mainWindow.network_phase === "idle" && !mainWindow.watching_replay && !mainWindow.overlay_active && !hud.modal_panel_open

        Lime {
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("PAUSED")
            font.pixelSize: Design.Typography.title
        }

        Lime {
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("Press %1 to resume").arg(InputBindings.display_shortcut_for(hud.commander_rpg_mode ? "commander.pause" : "rts.pause"))
        }
    }

    LoadScreen {
        id: load_screen

        anchors.fill: parent
        z: 45
        is_loading: (typeof game !== 'undefined') ? game.is_loading : false
        progress: (typeof game !== 'undefined') ? game.loading_progress : 0
        stage_text: (typeof game !== 'undefined') ? game.loading_stage_text : qsTr("Loading...")

        Connections {
            function onIs_loading_changed() {
                if (!game.is_loading)
                    load_screen.complete_loading();
            }

            target: game
        }
    }

    MainMenu {
        id: mainMenu

        anchors.fill: parent
        z: 20
        visible: mainWindow.menu_visible
        game_started: mainWindow.game_started
        networked: mainWindow.game_started && mainWindow.network_phase !== "idle"
        mods_active: typeof mod_manager !== "undefined" && mod_manager.has_active_mods
        mods_error: typeof mod_manager !== "undefined" ? mod_manager.error : ""
        Component.onCompleted: {
            if (mainWindow.menu_visible)
                mainMenu.forceActiveFocus();
        }
        onVisibleChanged: {
            if (visible)
                mainMenu.forceActiveFocus();
            else if (mainMenu.game_started && !mainWindow.overlay_active)
                gameViewItem.forceActiveFocus();
            mainWindow.sync_audio_context();
        }
        has_continue_save: mainWindow.continue_slot !== null
        continue_label: mainWindow.describe_slot(mainWindow.continue_slot)
        can_restart: typeof game !== 'undefined' && game.setup ? game.setup.can_restart : false
        onRestart_requested: function () {
            mainWindow.confirm_leaving_battle(function () {
                    mainWindow.restart_current_match();
                }, true);
        }
        onAbandon_requested: function () {
            mainWindow.confirm_leaving_battle(function () {
                    if (typeof game !== 'undefined' && game.setup && game.setup.abandon_current_match)
                        game.setup.abandon_current_match();
                });
        }
        onResume_requested: function () {
            if (mainWindow.game_started)
                mainWindow.menu_visible = false;
        }
        onContinue_requested: function () {
            if (mainWindow.continue_slot === null)
                return;
            var slot_name = mainWindow.continue_slot.slot_name;
            mainWindow.confirm_leaving_battle(function () {
                    mainWindow.start_load(slot_name);
                });
        }
        onOpen_skirmish: function () {
            mapSelect.prefer_human_commander("", "");
            mapSelect.visible = true;
            mainWindow.menu_visible = false;
        }
        onOpen_commander: function (commander_key) {
            if (commander_key === "hannibal") {
                campaign_screen.visible = true;
            } else {
                mapSelect.prefer_human_commander("roman_republic", "roman_veteran_consul");
                mapSelect.visible = true;
            }
            mainWindow.menu_visible = false;
        }
        onOpen_missions: function () {
            missions_screen.visible = true;
            mainWindow.menu_visible = false;
        }
        onOpen_replays: function () {
            replay_library.visible = true;
            mainWindow.menu_visible = false;
        }
        onOpen_mods: function () {
            mods_panel.visible = true;
            mainWindow.menu_visible = false;
        }
        onOpen_multiplayer: function () {
            multiplayer_screen.visible = true;
            mainWindow.menu_visible = false;
        }
        onOpen_campaign: function () {
            campaign_screen.visible = true;
            mainWindow.menu_visible = false;
        }
        onOpen_tutorial: function () {
            mainMenu.tutorial_started = true;
            mainWindow.start_tutorial();
        }
        onOpen_help: function () {
            mainWindow.open_help(true);
        }
        onSave_game: function () {
            if (mainWindow.game_started) {
                save_game_panel.visible = true;
                mainWindow.menu_visible = false;
            }
        }
        onLoad_save: function () {
            load_game_panel.visible = true;
            mainWindow.menu_visible = false;
        }
        onOpen_credits: function () {
            settingsPanel.show_page(settingsPanel.credits_page);
            settingsPanel.visible = true;
            mainWindow.menu_visible = false;
        }
        onOpen_settings: function () {
            if (settingsPanel.current_page === settingsPanel.credits_page)
                settingsPanel.show_page(0);
            settingsPanel.visible = true;
            mainWindow.menu_visible = false;
        }
        onOpen_objectives: function () {
            objectivesPanel.visible = true;
            mainWindow.menu_visible = false;
            mainWindow.note_objectives_opened();
        }
        onExit_requested: function () {
            mainWindow.confirm_leaving_battle(function () {
                    if (typeof game !== 'undefined' && game.exit_game)
                        game.exit_game();
                });
        }
    }

    MultiplayerPanel {
        id: multiplayer_screen

        anchors.fill: parent
        z: 21
        visible: false
        session: mainWindow.network_session
        setup: typeof game !== "undefined" ? game.setup : null
        onVisibleChanged: {
            if (visible)
                Design.UiSound.panelOpen();
            mainWindow.sync_audio_context();
        }
        onCancelled: {
            Design.UiSound.back();
            mainWindow.return_to_main_menu();
            multiplayer_screen.visible = false;
        }
    }

    MultiplayerStatus {
        anchors.top: parent.top
        anchors.topMargin: 96
        anchors.horizontalCenter: parent.horizontalCenter
        z: 30
        session: mainWindow.network_session
        visible: lines.length > 0 && mainWindow.game_started && !mainWindow.menu_visible
        onRejoin_requested: mainWindow.network_session.rejoin()
        onLeave_requested: mainWindow.network_session.leave()
    }

    MatchChat {
        id: match_chat

        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.leftMargin: Design.Metrics.hudZoneMargin
        anchors.bottomMargin: hud.bottom_reserved_height + hud.bottom_left_badge_height + Design.Metrics.space8
        z: 30
        session: mainWindow.network_session
        in_battle: mainWindow.game_started && mainWindow.network_phase === "playing"
        shortcut_hint: InputBindings.revision >= 0 ? InputBindings.display_shortcut_for("global.chat") : ""
        visible: mainWindow.game_started && mainWindow.network_phase === "playing" && !mainWindow.overlay_active && !load_screen.visible
        onClosed: gameViewItem.forceActiveFocus()
    }

    MapSelect {
        id: mapSelect

        anchors.fill: parent
        z: 21
        visible: false
        onVisibleChanged: {
            if (visible) {
                mapSelect.forceActiveFocus();
                Design.UiSound.panelOpen();
            }
            mainWindow.sync_audio_context();
        }
        onMap_chosen: function (map_path, player_configs, options) {
            console.log("Main: onMap_chosen received", map_path, "with", player_configs.length, "player configs");
            mainWindow.confirm_leaving_battle(function () {
                    if (typeof game !== 'undefined' && game.setup.start_skirmish)
                        game.setup.start_skirmish(map_path, player_configs, options);
                    mapSelect.visible = false;
                    mainWindow.menu_visible = false;
                    mainWindow.game_started = true;
                    mainWindow.game_paused = false;
                    gameViewItem.forceActiveFocus();
                });
        }
        onObserve_requested: function (map_path) {
            if (typeof game === 'undefined' || !game.setup.start_observed_skirmish)
                return;
            mainWindow.confirm_leaving_battle(function () {
                    if (!game.setup.start_observed_skirmish(map_path, mapSelect.record_replay, mapSelect.record_replay_view))
                        return;
                    mapSelect.visible = false;
                    mainWindow.menu_visible = false;
                    mainWindow.game_started = true;
                    mainWindow.game_paused = false;
                    gameViewItem.forceActiveFocus();
                });
        }
        onCancelled: function () {
            Design.UiSound.back();
            mainWindow.return_to_main_menu();
            mapSelect.visible = false;
        }
    }

    CampaignScreen {
        id: campaign_screen

        anchors.fill: parent
        z: 21
        visible: false
        onVisibleChanged: {
            if (visible) {
                campaign_screen.forceActiveFocus();
                Design.UiSound.panelOpen();
            }
            mainWindow.sync_audio_context();
        }
        onMission_selected: function (campaign_id, mission_id, difficulty) {
            console.log("Main: Campaign mission selected:", campaign_id + "/" + mission_id, "at", difficulty);
            if (typeof game !== 'undefined' && game.setup.start_campaign_mission) {
                mainWindow.confirm_leaving_battle(function () {
                        game.setup.start_campaign_mission(campaign_id + "/" + mission_id, difficulty, true, campaign_screen.record_replay, campaign_screen.record_replay_view);
                        campaign_screen.visible = false;
                        mainWindow.menu_visible = false;
                        mainWindow.game_started = true;
                        mainWindow.game_paused = false;
                        gameViewItem.forceActiveFocus();
                    });
            }
        }
        onCancelled: function () {
            Design.UiSound.back();
            mainWindow.return_to_main_menu();
            campaign_screen.visible = false;
        }
    }

    MissionsScreen {
        id: missions_screen

        anchors.fill: parent
        z: 21
        visible: false
        onVisibleChanged: {
            if (visible) {
                missions_screen.forceActiveFocus();
                Design.UiSound.panelOpen();
            }
            mainWindow.sync_audio_context();
        }
        onMission_chosen: function (file_path, difficulty) {
            if (typeof game === 'undefined' || !game.setup.start_mission_file)
                return;
            mainWindow.confirm_leaving_battle(function () {
                    load_screen.dispatch = missions_screen.selected;
                    game.setup.start_mission_file(file_path, difficulty, true, missions_screen.record_replay, missions_screen.record_replay_view);
                    missions_screen.visible = false;
                    mainWindow.menu_visible = false;
                    mainWindow.game_started = true;
                    mainWindow.game_paused = false;
                    gameViewItem.forceActiveFocus();
                });
        }
        onCancelled: function () {
            Design.UiSound.back();
            mainWindow.return_to_main_menu();
            missions_screen.visible = false;
        }
    }

    SaveGamePanel {
        id: save_game_panel

        anchors.fill: parent
        over_battle: mainWindow.game_started
        z: 22
        visible: false
        onVisibleChanged: {
            if (visible) {
                save_game_panel.forceActiveFocus();
                Design.UiSound.panelOpen();
            }
            mainWindow.sync_audio_context();
        }
        onSave_requested: function (slot_name) {
            if (typeof game !== 'undefined' && game.saves.save_to_slot)
                game.saves.save_to_slot(slot_name);
            mainWindow.return_to_main_menu();
            save_game_panel.visible = false;
        }
        onCancelled: function () {
            Design.UiSound.back();
            mainWindow.return_to_main_menu();
            save_game_panel.visible = false;
        }
    }

    LoadGamePanel {
        id: load_game_panel

        anchors.fill: parent
        over_battle: mainWindow.game_started
        z: 22
        visible: false
        onVisibleChanged: {
            if (visible) {
                load_game_panel.forceActiveFocus();
                Design.UiSound.panelOpen();
            }
            mainWindow.sync_audio_context();
        }
        onLoad_requested: function (slot_name) {
            mainWindow.confirm_leaving_battle(function () {
                    mainWindow.start_load(slot_name);
                });
        }
        onCancelled: function () {
            Design.UiSound.back();
            mainWindow.return_to_main_menu();
            load_game_panel.visible = false;
        }
    }

    ModsPanel {
        id: mods_panel

        anchors.fill: parent
        z: 22
        visible: false
        manager: typeof mod_manager !== "undefined" ? mod_manager : null
        labels: mainMenu.mod_labels
        onVisibleChanged: mainWindow.sync_audio_context()
        onCancelled: {
            mainWindow.return_to_main_menu();
            mods_panel.visible = false;
        }
    }

    ReplayLibraryPanel {
        id: replay_library

        anchors.fill: parent
        z: 22
        visible: false
        library: game.setup.replay.library
        onVisibleChanged: mainWindow.sync_audio_context()
        onWatch_requested: function (path) {
            if (!game.setup.replay.watch(path))
                return;
            replay_library.visible = false;
            mainWindow.menu_visible = false;
            mainWindow.game_started = true;
            mainWindow.game_paused = false;
            mainWindow.push_simulation_suspended();
            gameViewItem.forceActiveFocus();
        }
        onCancelled: {
            mainWindow.return_to_main_menu();
            replay_library.visible = false;
        }
    }

    SettingsPanel {
        id: settingsPanel

        anchors.fill: parent
        over_battle: mainWindow.game_started
        z: 22
        visible: false
        onVisibleChanged: {
            if (visible) {
                settingsPanel.forceActiveFocus();
                Design.UiSound.panelOpen();
            }
            mainWindow.sync_audio_context();
        }
        onCancelled: function () {
            Design.UiSound.back();
            mainWindow.return_to_main_menu();
            settingsPanel.visible = false;
        }
    }

    ObjectivesPanel {
        id: objectivesPanel

        anchors.fill: parent
        over_battle: mainWindow.game_started
        z: 22
        visible: false
        onVisibleChanged: {
            if (visible) {
                objectivesPanel.forceActiveFocus();
                Design.UiSound.panelOpen();
            }
            mainWindow.sync_audio_context();
        }
        onClose_requested: function () {
            Design.UiSound.back();
            if (typeof game !== 'undefined' && typeof game.setup.is_mission_match !== 'undefined' && game.setup.is_mission_match && mainWindow.game_started) {
                mainWindow.game_paused = false;
                objectivesPanel.visible = false;
                gameViewItem.forceActiveFocus();
            } else {
                mainWindow.return_to_main_menu();
                objectivesPanel.visible = false;
            }
        }
    }

    HelpPanel {
        id: help_panel

        anchors.fill: parent
        over_battle: mainWindow.game_started
        z: 22
        visible: false
        onVisibleChanged: {
            if (visible) {
                help_panel.forceActiveFocus();
                Design.UiSound.panelOpen();
            }
            mainWindow.sync_audio_context();
        }
        onStart_tutorial_requested: mainWindow.start_tutorial()
        onClose_requested: {
            Design.UiSound.back();
            if (help_panel.from_menu || !mainWindow.game_started) {
                mainWindow.return_to_main_menu();
                help_panel.visible = false;
                return;
            }
            help_panel.visible = false;
            gameViewItem.forceActiveFocus();
        }
    }

    Item {
        id: commander_preview

        anchors.fill: parent
        z: 40
        visible: false

        readonly property QtObject stub: QtObject {
            property bool active: true
            property string message_id: "preview"
            property string speaker_name: "Marcus Claudius Marcellus"
            property string speaker_role: qsTr("Roman field commander")
            property string nation: "roman_republic"
            property string relationship: "enemy"
            property string speaker_id: "roman_field_commander"
            property string pose: "dismissive"
            property string text: qsTr("A new standard in the valley, and nobody under it who has held a spear more than twice.")
            property real duration: 9.0
            property bool holds_outcome: false

            function dismiss() {
            }
        }

        Rectangle {
            anchors.fill: parent
            color: Design.Theme.night
        }

        CommanderMessagePanel {
            anchors.centerIn: parent
            scale: 2.0
            source: commander_preview.stub
        }
    }

    SaveProgressOverlay {
        id: save_progress_overlay

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.bottomMargin: hud.visible ? hud.bottom_panel_height : 0
        top_anchored: hud.visible && hud.commander_rpg_mode
        top_margin: hud.visible ? hud.top_reserved_height : 0
        z: 30
    }

    ProfilingOverlay {
        id: profiling_overlay

        anchors.fill: parent
        z: 40
    }

    Item {
        id: edge_scroll_overlay

        readonly property real horz_threshold: EdgeScroll.horizontalZone(Design.A11y.edgeScrollSensitivity, Design.A11y.uiScale)
        readonly property real vert_threshold: EdgeScroll.verticalZone(Design.A11y.edgeScrollSensitivity, Design.A11y.uiScale)
        property real x_pos: -1
        property real y_pos: -1
        property bool hover_cleared: true

        function in_hud_zone(x, y) {
            return hud.blocks_world_pointer(x, y);
        }

        function clear_world_hover() {
            if (edge_scroll_overlay.hover_cleared)
                return;
            edge_scroll_overlay.hover_cleared = true;
            if (typeof game !== 'undefined' && game.orders.set_hover_at_screen)
                game.orders.set_hover_at_screen(-1, -1);
        }

        function publish_world_hover(x, y) {
            if (typeof game === 'undefined' || !game.orders.set_hover_at_screen)
                return;
            if (x < 0 || y < 0 || mainWindow.edge_scroll_disabled || edge_scroll_overlay.in_hud_zone(x, y)) {
                edge_scroll_overlay.clear_world_hover();
                return;
            }
            edge_scroll_overlay.hover_cleared = false;
            game.orders.set_hover_at_screen(x, y);
        }

        function edge_pan() {
            if (!Design.A11y.edgeScrollEnabled || mainWindow.edge_scroll_disabled)
                return Qt.point(0, 0);
            const cursor = EdgeScroll.cursorIn(edge_scroll_overlay);
            if (cursor.x < 0 || cursor.y < 0)
                return Qt.point(0, 0);
            if (hud.visible && hud.blocks_edge_scroll(cursor.x, cursor.y))
                return Qt.point(0, 0);
            return EdgeScroll.vector(cursor.x, cursor.y, edge_scroll_overlay.width, edge_scroll_overlay.height, Design.A11y.edgeScrollSensitivity, Design.A11y.uiScale);
        }

        function hold_edge_pan(pan) {
            if (typeof game !== 'undefined' && game.camera.hold_edge_pan)
                game.camera.hold_edge_pan(pan.x, pan.y);
        }

        anchors.fill: parent
        z: 0.5
        visible: !mainWindow.menu_visible && !mapSelect.visible && !missions_screen.visible && !replay_library.visible && !mods_panel.visible && !multiplayer_screen.visible && !mainWindow.watching_replay
        enabled: visible

        MouseArea {
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.NoButton
            propagateComposedEvents: true
            preventStealing: false
            onPositionChanged: function (mouse) {
                edge_scroll_overlay.x_pos = mouse.x;
                edge_scroll_overlay.y_pos = mouse.y;
                edge_scroll_overlay.publish_world_hover(mouse.x, mouse.y);
                if (typeof game !== 'undefined' && game.placement.is_placing_formation && game.placement.on_formation_mouse_move) {
                    if (!edge_scroll_overlay.in_hud_zone(mouse.x, mouse.y))
                        game.placement.on_formation_mouse_move(mouse.x, mouse.y);
                }
                if (typeof game !== 'undefined' && game.placement.is_placing_construction && game.placement.on_construction_mouse_move) {
                    if (!edge_scroll_overlay.in_hud_zone(mouse.x, mouse.y))
                        game.placement.on_construction_mouse_move(mouse.x, mouse.y);
                }
            }
            onWheel: function (w) {
                if (typeof game !== 'undefined' && game.placement.construction_preview_rotatable && game.placement.construction_preview_rotatable()) {
                    var constructionDy = (w.angleDelta ? w.angleDelta.y / 120 : w.delta / 120);
                    if (constructionDy !== 0 && game.placement.on_construction_scroll)
                        game.placement.on_construction_scroll(constructionDy);
                    w.accepted = true;
                    return;
                }
                if (typeof game !== 'undefined' && game.placement.is_placing_formation && game.placement.on_formation_scroll) {
                    var dy = (w.angleDelta ? w.angleDelta.y / 120 : w.delta / 120);
                    if (dy !== 0)
                        game.placement.on_formation_scroll(dy);
                    w.accepted = true;
                    return;
                }
                w.accepted = false;
            }
            onEntered: function () {
                edge_scroll_overlay.publish_world_hover(edge_scroll_overlay.x_pos, edge_scroll_overlay.y_pos);
            }
            onExited: function () {
                edge_scroll_overlay.x_pos = -1;
                edge_scroll_overlay.y_pos = -1;
                edge_scroll_overlay.clear_world_hover();
            }
        }

        onEnabledChanged: {
            if (!enabled) {
                edge_scroll_overlay.x_pos = -1;
                edge_scroll_overlay.y_pos = -1;
                edge_scroll_overlay.clear_world_hover();
            }
        }

        Timer {
            id: edge_scroll_timer

            interval: 16
            repeat: true
            running: edge_scroll_overlay.enabled && mainWindow.active
            onRunningChanged: {
                if (!running)
                    edge_scroll_overlay.hold_edge_pan(Qt.point(0, 0));
            }
            onTriggered: {
                edge_scroll_overlay.publish_world_hover(edge_scroll_overlay.x_pos, edge_scroll_overlay.y_pos);
                edge_scroll_overlay.hold_edge_pan(edge_scroll_overlay.edge_pan());
            }
        }
    }

    BootScreen {
        anchors.fill: parent
        z: 50
        visible: !gameViewItem.renderer_ready && !error_dialog.visible
    }

    Design.IronDialog {
        id: abandon_battle_dialog

        property bool restarting: false

        anchors.centerIn: parent
        width: Math.min(parent.width * 0.6, 520)
        title: restarting ? qsTr("Restart this battle?") : qsTr("Leave this battle?")
        tone: "warning"
        message: mainMenu.networked ? qsTr("You will leave the shared battle. If you are hosting, it ends for every player.") : restarting ? qsTr("The battle starts again from the beginning and everything won since is lost. Save it first if you want to come back to it.") : qsTr("The battle in progress will be lost. Save it first if you want to come back to it.")
        primaryAction: restarting ? qsTr("Restart the battle") : qsTr("Leave the battle")
        secondaryAction: qsTr("Keep fighting")
        onPrimaryActivated: {
            var launch = mainWindow.pending_launch;
            mainWindow.pending_launch = null;
            abandon_battle_dialog.close();
            if (launch)
                launch();
        }
        onSecondaryActivated: mainWindow.pending_launch = null
        onClosed: mainWindow.pending_launch = null
    }

    Design.IronDialog {
        id: quickload_dialog

        anchors.centerIn: parent
        width: Math.min(parent.width * 0.6, 520)
        title: qsTr("Load the quicksave?")
        tone: "warning"
        message: qsTr("The battle in progress will be replaced by the quicksave. Anything since then is lost.")
        primaryAction: qsTr("Load the quicksave")
        secondaryAction: qsTr("Keep fighting")
        onPrimaryActivated: Qt.callLater(function () {
                mainWindow.start_load("quicksave");
            })
    }

    Connections {
        function onSave_slots_changed() {
            mainWindow.refresh_continue_slot();
        }

        target: (typeof game !== 'undefined' && game) ? game.saves : null
    }

    Connections {
        function onMatch_ended() {
            mainWindow.load_ended_the_match = true;
            mainWindow.game_started = false;
            mainWindow.game_paused = false;
            save_game_panel.visible = false;
            load_game_panel.visible = false;
            objectivesPanel.visible = false;
            mainWindow.menu_visible = true;
            mainWindow.refresh_continue_slot();
            mainMenu.forceActiveFocus();
        }

        target: game
    }

    Design.IronDialog {
        id: error_dialog

        property string renderer_error: ""
        readonly property bool renderer_failed: renderer_error !== ""

        anchors.centerIn: parent
        width: Math.min(parent.width * 0.6, 520)
        title: qsTr("Error")
        tone: "danger"
        closePolicy: renderer_failed ? Popup.NoAutoClose : Popup.CloseOnEscape
        primaryAction: renderer_failed ? qsTr("Quit") : qsTranslate("IronDialog", "OK")
        message: renderer_failed ? renderer_error : (game ? game.last_error : "")
        onPrimaryActivated: {
            if (renderer_failed)
                game.exit_game();
        }
        // However it is closed: the same error must be able to show again.
        onClosed: {
            if (!renderer_failed && game)
                game.clear_error();
        }
    }

    Connections {
        function onTutorial_finished() {
            Core.UiPreferences.tutorialCompleted = true;
        }

        target: (typeof game !== 'undefined' && game) ? game.tutorial : null
    }

    Connections {
        function onLast_error_changed() {
            if (!error_dialog.renderer_failed && game.last_error !== "" && !mainWindow.suppress_modals)
                error_dialog.open();
        }
        function onRenderer_failed(error) {
            error_dialog.renderer_error = error;
            error_dialog.open();
        }

        target: game
    }

    Connections {
        function onCurrent_mission_changed() {
            if (mainWindow.suppress_modals || mainWindow.watching_replay)
                return;
            if (typeof game !== 'undefined' && typeof game.setup.is_mission_match !== 'undefined' && game.setup.is_mission_match && !game.is_loading) {
                mainWindow.game_paused = true;
                objectivesPanel.visible = true;
            }
        }

        target: typeof game !== 'undefined' ? game.setup : null
    }

    Connections {
        function onPresented(entry) {
            if (!entry || entry.priority === "ambient")
                return;
            if (entry.channel && String(entry.channel).indexOf("refusal-") === 0)
                return;
            Design.UiSound.notification();
        }

        target: Design.Notifications
    }

    Connections {
        function onPlayer_defeated(text, ally, owner_id) {
            if (!text || !mainWindow.game_started)
                return;
            Design.Notifications.push(ally ? "urgent" : "info", text, {
                    "channel": "player-defeated-" + owner_id,
                    "icon": ally ? Design.Icons.warning : Design.Icons.attack
                });
        }

        target: game
    }

    Connections {
        function onAlly_exchange(text, positive) {
            if (!text || !mainWindow.game_started)
                return;
            Design.Notifications.push("info", text, {
                    "channel": "ally-exchange",
                    "icon": Design.Icons.resourceGlyph("gold")
                });
        }

        target: game
    }

    SystemVoice {
        engine: typeof game !== 'undefined' ? game : null
    }

    Connections {
        // Whoever fights as the commander reads his wounds on the wall.
        function onCommander_endangered(text, world_x, world_z) {
            if (!text || !mainWindow.game_started || hud.commander_rpg_mode)
                return;
            Design.Notifications.urgent(text, {
                    "channel": "commander-danger",
                    "detail": qsTr("Click to look"),
                    "icon": Design.Icons.warning,
                    "activate": function () {
                        if (typeof game !== 'undefined' && game.camera && game.camera.look_at_world && !hud.commander_rpg_mode)
                            game.camera.look_at_world(world_x, world_z);
                    }
                });
        }

        function onHome_attacked(text, world_x, world_z) {
            if (!text || !mainWindow.game_started)
                return;
            Design.Notifications.urgent(text, {
                    "channel": "home-attacked",
                    "detail": hud.commander_rpg_mode ? qsTr("%1 for the army view").arg(InputBindings.display_shortcut_for("global.toggle_control_mode")) : qsTr("Click to look"),
                    "icon": Design.Icons.warning,
                    "activate": function () {
                        if (typeof game !== 'undefined' && game.camera && game.camera.look_at_world && !hud.commander_rpg_mode)
                            game.camera.look_at_world(world_x, world_z);
                    }
                });
        }

        target: (typeof game !== 'undefined' && game) ? game.minimap : null
    }

    Connections {
        function onMission_announcement(text, headline) {
            if (!text || !mainWindow.game_started)
                return;
            Design.Notifications.push(headline ? "urgent" : "info", text, {
                    "channel": "mission-announcement:" + text,
                    "watchSecond": mainWindow.watchSecond,
                    "icon": Design.Icons.objective
                });
        }

        target: game
    }
}
