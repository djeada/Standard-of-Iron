import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0
import "skirmish_rules.js" as Rules

Item {
    id: root

    readonly property bool short_screen: height < Design.A11y.scaled(820)
    readonly property bool narrow: width < Design.A11y.scaled(1210)
    readonly property bool stack_seat_controls: !economy_only && width < Design.A11y.scaled(950)
    readonly property int seat_height: Design.A11y.scaled(stack_seat_controls ? 116 : short_screen ? 68 : 78)
    readonly property int roster_height: seat_height * (economy_only ? 1 : 2)
    property var maps_model: (typeof game !== "undefined" && game.setup.maps) ? game.setup.maps : []
    property bool show_player_maps: false
    property var player_maps: (typeof game !== "undefined" && game.setup.player_maps) ? game.setup.player_maps : []
    // Keep the latest result at the foot of the list. Older rolls live in My Maps.
    property var generated_map: null
    readonly property var catalog: show_player_maps ? player_maps : generated_map ? Rules.variant_list_to_array(maps_model).concat([generated_map]) : maps_model
    // Only the player's own folder can take a while; the shipped maps are there at once.
    readonly property bool maps_loading: show_player_maps && typeof game !== "undefined" && !!game.setup.player_maps_loading
    property int selected_map_index: -1
    readonly property int map_count: catalog ? Number(catalog.length === undefined ? catalog.count : catalog.length) : 0
    readonly property var selected_map_data: Rules.map_entry(catalog, selected_map_index)
    readonly property alias selected_map_path: players_model.selected_map_path
    readonly property alias map_slots: players_model.map_slots
    readonly property bool has_selection: selected_map_data !== null
    property alias economy_only: seats.economy_only
    property alias roster: players_model
    property alias map_bases: camps.map_bases
    property alias available_nations: players_model.available_nations
    property alias focused_player_index: players_model.focused_player_index
    readonly property alias player_configs: players_model.player_configs
    readonly property alias validation_error: players_model.validation_error
    readonly property bool rival_match: !economy_only && player_configs.length >= 2 && player_configs.some(seat => seat.isHuman)
    readonly property bool has_checkpoints: rival_match && map_bases.length > player_configs.length
    property string victory_mode: "elimination"
    property int squad_count: 2
    property bool checkpoint_income: false
    property var provisions: [-1, -1, -1, -1]
    readonly property string effective_mode: !rival_match || (victory_mode === "domination" && !has_checkpoints) ? "elimination" : victory_mode
    readonly property string mode_name: effective_mode === "domination" ? qsTr("Domination") : effective_mode === "assassination" ? qsTr("Assassination") : qsTr("Elimination")

    function match_rules() {
        return {
            "mode": effective_mode,
            "squads": economy_only ? 2 : squad_count,
            "checkpointIncome": has_checkpoints && checkpoint_income,
            "food": provisions[0],
            "wood": provisions[1],
            "stone": provisions[2],
            "iron": provisions[3]
        };
    }

    function cycle_stock(index) {
        const tiers = [-1, 0, 100, 300, 600, 1200];
        const copy = provisions.slice();
        copy[index] = tiers[(tiers.indexOf(copy[index]) + 1) % tiers.length];
        provisions = copy;
    }

    signal map_chosen(string map_path, var player_configs, var options)

    signal observe_requested(string map_path)
    signal cancelled
    readonly property alias record_replay: recording_options.record_match
    readonly property alias record_replay_view: recording_options.record_view

    SkirmishBases {
        id: camps

        roster: players_model
    }

    SkirmishRoster {
        id: players_model

        selected_map_data: root.selected_map_data
        economy_only: root.economy_only
        bases: camps
    }

    function select_map(index) {
        selected_map_index = index >= 0 && index < map_count ? index : -1;
    }

    function ensure_selection() {
        if (!has_selection)
            select_map(0);
    }

    function choose_catalog(local) {
        select_map(-1);
        maps_panel.reset();
        show_player_maps = local;
        select_map(0);
    }

    function refresh_player_maps() {
        game.setup.refresh_player_maps();
        choose_catalog(true);
    }

    function select_generated_map(entry, startingPlayer = 0) {
        generated_map = entry;
        if (show_player_maps) {
            maps_panel.reset();
            show_player_maps = false;
        }
        select_map(map_count - 1);
        // A second roll can replace the model without changing the index.
        Qt.callLater(maps_panel.reveal_selection);
        // Fill the requested seats, retaining any nations and commanders already chosen.
        for (let i = 0; i < map_slots.length; ++i) {
            if (i >= players_model.count)
                add_cpu();
            else if (!players_model.get(i).isEnabled)
                toggle_player_enabled(i);
        }
        // Move the entire starting slot so the builder and healer stay
        // on the correct side of the chosen gate.
        if (startingPlayer)
            players_model.choose_human_slot(startingPlayer);
    }

    function enabled_player_count() {
        return player_configs.length;
    }

    function can_start() {
        return has_selection && selected_map_path !== "" && validation_error === "";
    }

    function accept_selection() {
        if (can_start())
            root.map_chosen(selected_map_path, player_configs, {
                    "economy_only": economy_only,
                    "skirmishRules": match_rules(),
                    "record_replay": record_replay,
                    "record_view": record_replay_view
                });
    }

    function can_observe() {
        return !economy_only && has_selection && map_slots.length >= 2;
    }

    function observe_selection() {
        if (can_observe())
            root.observe_requested(selected_map_path);
    }

    // Keep the screen API available to callers. The view and these entry
    // points both operate on the same roster and camp assignments.
    function prefer_human_commander(nationId, troop) {
        players_model.prefer_human_commander(nationId, troop);
    }

    function initialize_players(mapData) {
        players_model.initialize_players(mapData);
    }

    function get_player_configs() {
        return players_model.get_player_configs();
    }

    function add_cpu() {
        players_model.add_cpu();
    }

    function remove_player(index) {
        players_model.remove_player(index);
    }

    function toggle_player_enabled(index) {
        players_model.toggle_player_enabled(index);
    }

    function cycle_human_slot() {
        players_model.cycle_human_slot();
    }

    function cycle_player_color(index) {
        players_model.cycle_player_color(index);
    }

    function set_player_color(index, colorIdx, picked = true) {
        players_model.set_player_color(index, colorIdx, picked);
    }

    function cycle_player_difficulty(index) {
        players_model.cycle_player_difficulty(index);
    }

    function cycle_player_team(index) {
        players_model.cycle_player_team(index);
    }

    function cycle_player_nation(index) {
        players_model.cycle_player_nation(index);
    }

    function cycle_player_commander(index) {
        players_model.cycle_player_commander(index);
    }

    function focus_player(index) {
        players_model.focus_player(index);
    }

    function claim_base(key) {
        players_model.claim_base(key);
    }

    function focused_seat_summary() {
        return players_model.focused_seat_summary();
    }

    function base_owner_map() {
        return players_model.base_owner_map();
    }

    function apply_base(index, key) {
        camps.apply_base(index, key);
    }

    function set_player_base(index, key) {
        camps.set_player_base(index, key);
    }

    function cycle_player_base(index) {
        camps.cycle_player_base(index);
    }

    function reseat_bases() {
        camps.reseat_bases();
    }

    onCatalogChanged: Qt.callLater(ensure_selection)
    Component.onCompleted: ensure_selection()
    anchors.fill: parent
    focus: true
    onVisibleChanged: {
        if (!visible)
            return;
        root.focus = true;
        select_map(-1);
        if (show_player_maps)
            refresh_player_maps();
        if (typeof game !== "undefined" && game.setup.refresh_maps)
            game.setup.refresh_maps();
        ensure_selection();
    }

    Keys.onPressed: function (event) {
        if (!visible || map_generator.visible)
            return;
        switch (event.key) {
        case Qt.Key_Escape:
            root.cancelled();
            break;
        case Qt.Key_Return:
        case Qt.Key_Enter:
            accept_selection();
            break;
        case Qt.Key_Down:
            select_map(Math.min(selected_map_index + 1, map_count - 1));
            break;
        case Qt.Key_Up:
            select_map(Math.max(selected_map_index - 1, 0));
            break;
        default:
            return;
        }
        event.accepted = true;
    }

    SkirmishMapGenerator {
        id: map_generator

        anchors.centerIn: parent
        width: Math.min(root.width - Design.Metrics.space24, Design.A11y.scaled(960))
        height: Math.min(root.height - Design.Metrics.space24, implicitHeight)
        onGenerated: (entry, startingPlayer) => root.select_generated_map(entry, startingPlayer)
        onClosed: root.forceActiveFocus()
    }

    Design.IronDialog {
        id: match_options

        objectName: "skirmishOptions"
        x: Math.round((root.width - width) / 2)
        y: Math.round((root.height - height) / 2)
        width: Math.min(root.width - Design.Metrics.space24, Design.A11y.scaled(560))
        title: qsTr("Battle settings")
        primaryAction: qsTr("Done")
        secondaryAction: qsTr("Reset rules")
        onSecondaryActivated: {
            root.victory_mode = "elimination";
            root.squad_count = 2;
            root.checkpoint_income = false;
            root.provisions = [-1, -1, -1, -1];
        }

        contentItem: ColumnLayout {
            spacing: Design.Metrics.space12

            RowLayout {
                Layout.fillWidth: true
                visible: !root.economy_only
                spacing: Design.Metrics.space8

                SkirmishChip {
                    objectName: "skirmishVictoryMode"
                    Layout.fillWidth: true
                    caption: qsTr("Victory")
                    value: root.mode_name
                    interactive: root.rival_match
                    tooltip_text: root.rival_match ? qsTr("Click to cycle battle modes") : qsTr("Add a rival to change the battle mode")
                    onActivated: {
                        if (root.effective_mode === "elimination")
                            root.victory_mode = root.has_checkpoints ? "domination" : "assassination";
                        else
                            root.victory_mode = root.effective_mode === "domination" ? "assassination" : "elimination";
                    }
                }

                SkirmishChip {
                    objectName: "skirmishSquads"
                    Layout.fillWidth: true
                    caption: qsTr("Starting army")
                    value: root.squad_count === 1 ? qsTr("1 squad") : qsTr("%1 squads").arg(root.squad_count)
                    interactive: true
                    tooltip_text: qsTr("Combat squads at each camp before difficulty adjustments")
                    onActivated: {
                        const choices = [1, 2, 4, 6];
                        root.squad_count = choices[(choices.indexOf(root.squad_count) + 1) % choices.length];
                    }
                }

                SkirmishChip {
                    objectName: "checkpointIncome"
                    Layout.fillWidth: true
                    caption: qsTr("Camp income")
                    value: root.has_checkpoints && root.checkpoint_income ? qsTr("On") : qsTr("Off")
                    interactive: root.has_checkpoints
                    dimmed: !interactive
                    tooltip_text: root.has_checkpoints ? qsTr("Each checkpoint pays its owner 25 gold every 30 seconds") : qsTr("Requires a rival and a vacant camp")
                    onActivated: root.checkpoint_income = !root.checkpoint_income
                }
            }

            Label {
                Layout.fillWidth: true
                visible: root.rival_match
                text: !root.has_checkpoints ? qsTr("Leave a camp vacant to enable domination and camp income.") : root.checkpoint_income ? qsTr("Each camp that starts vacant pays its owner 25 gold every 30 seconds.") : qsTr("Enable camp income to earn gold from captured checkpoints.")
                font.pixelSize: Design.Typography.label
                color: Design.Theme.inkMuted
                wrapMode: Text.WordWrap
            }

            Design.IronRule {
                Layout.fillWidth: true
            }

            Label {
                Layout.fillWidth: true
                text: qsTr("Starting supplies")
                font.pixelSize: Design.Typography.subheading
                font.bold: true
                color: Design.Theme.ink
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Design.Metrics.space8
                Repeater {
                    model: [qsTr("Food"), qsTr("Wood"), qsTr("Stone"), qsTr("Iron")]
                    delegate: SkirmishChip {
                        required property int index
                        required property string modelData
                        Layout.fillWidth: true
                        caption: modelData
                        value: root.provisions[index] < 0 ? qsTr("Map") : Design.Numerals.grouped(root.provisions[index])
                        interactive: true
                        tooltip_text: qsTr("Click to cycle the starting amount for each player")
                        onActivated: root.cycle_stock(index)
                    }
                }
            }

            Label {
                Layout.fillWidth: true
                text: qsTr("Change gold on the Treasury chip. Difficulty modifies each opponent’s starting army and supplies.")
                font.pixelSize: Design.Typography.label
                color: Design.Theme.inkMuted
                wrapMode: Text.WordWrap
            }
        }
    }

    Design.IronScreenBackdrop {
        art: StyleGuide.backdrops[1]
    }

    Design.IronScreenFrame {
        id: container

        width: Math.min(parent.width - Design.Metrics.space24 * 2, Design.A11y.scaled(1560))
        height: Math.min(parent.height - Design.Metrics.space24 * 2, Design.A11y.scaled(980))
        framePadding: root.short_screen ? Design.Metrics.space16 : Design.Metrics.space24
        accessibleName: qsTr("Skirmish")

        ColumnLayout {
            anchors.fill: parent
            spacing: root.short_screen ? Design.Metrics.space8 : Design.Metrics.space16

            Design.IronScreenHeader {
                Layout.fillWidth: true
                title: qsTr("Skirmish")
                compact: root.height < Design.A11y.scaled(700)
                subtitle: root.economy_only ? qsTr("Choose a map, a starting base and a nation for your settlement.") : qsTr("Pick a battlefield, then set the colours, nations and commanders that take the field.")

                StyledButton {
                    button_style: "secondary"
                    uiSound: "none"
                    text: qsTr("← Back")
                    onClicked: root.cancelled()
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: Theme.spacingLarge

                SkirmishCatalog {
                    id: maps_panel

                    Layout.preferredWidth: Math.max(Design.A11y.scaled(220), Math.round(container.width * (root.narrow ? 0.267 : 0.285)))
                    Layout.fillHeight: true
                    catalog: root.catalog
                    narrow: root.narrow
                    maps_loading: root.maps_loading
                    show_player_maps: root.show_player_maps
                    current_index: root.selected_map_index
                    onSelected: index => root.select_map(index)
                    onAccepted: root.accept_selection()
                    onShow_builtin: root.choose_catalog(false)
                    onRefresh_requested: root.refresh_player_maps()
                    onNew_map_requested: map_generator.open()
                }

                ColumnLayout {
                    id: right_column

                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: Theme.spacingMedium

                    SkirmishBriefing {
                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.min(Design.A11y.scaled(320), Math.max(Design.A11y.scaled(168), right_column.height - root.roster_height - Design.A11y.scaled(108)))
                        roster: players_model
                        narrow: root.narrow
                        maps_loading: root.maps_loading
                    }

                    Design.IronRule {
                        Layout.fillWidth: true
                        visible: root.has_selection
                    }

                    SkirmishSeats {
                        id: seats

                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredHeight: root.roster_height + Design.A11y.scaled(60)
                        roster: players_model
                        narrow: root.narrow
                        stack_seat_controls: root.stack_seat_controls
                        seat_height: root.seat_height
                        roster_height: root.roster_height
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: Design.Theme.lineFaint
            }

            ReplayRecordingOptions {
                id: recording_options

                Layout.fillWidth: true
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingMedium

                Row {
                    spacing: Theme.spacingMedium
                    layoutDirection: root.LayoutMirroring.enabled ? Qt.RightToLeft : Qt.LeftToRight

                    Design.IronKeyHint {
                        key: "↑ ↓"
                        action: qsTr("Choose")
                    }

                    Design.IronKeyHint {
                        key: qsTr("Enter")
                        action: qsTr("Start")
                    }

                    Design.IronKeyHint {
                        key: qsTr("Esc")
                        action: qsTr("Back")
                    }
                }

                Label {
                    text: validation_error
                    visible: validation_error !== "" && root.has_selection
                    color: Design.Theme.danger
                    font.pixelSize: Design.Typography.label
                    font.bold: true
                    horizontalAlignment: Text.AlignRight
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }

                Item {
                    Layout.fillWidth: true
                    visible: validation_error === "" || !root.has_selection
                }

                StyledButton {
                    objectName: "skirmishOptionsButton"
                    visible: root.has_selection
                    text: root.economy_only || root.narrow ? qsTr("Settings") : qsTr("Rules · %1").arg(root.mode_name)
                    button_style: "secondary"
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Set the battle mode, starting troops and supplies for Play")
                    ToolTip.delay: Design.Metrics.tooltipDelay
                    onClicked: match_options.open()
                }

                StyledButton {
                    id: observe_button

                    objectName: "observeButton"
                    visible: !root.economy_only
                    readonly property bool allowed: root.can_observe()

                    text: qsTr("Observe")
                    button_style: "secondary"
                    implicitWidth: Design.Metrics.space24 * 6
                    implicitHeight: Design.Metrics.controlHeight + Design.Metrics.space8
                    blocked: !allowed
                    disabledReason: qsTr("Pick a battlefield with at least two camps to watch")
                    ToolTip.visible: hovered && allowed
                    ToolTip.text: qsTr("Watch the computer fight itself on this battlefield")
                    ToolTip.delay: Design.Metrics.tooltipDelay
                    onClicked: observe_selection()
                }

                StyledButton {
                    id: play_button

                    readonly property bool allowed: root.can_start()

                    text: qsTr("Play ▶")
                    button_style: "primary"
                    implicitWidth: Design.Metrics.space24 * 8
                    implicitHeight: Design.Metrics.controlHeight + Design.Metrics.space8
                    blocked: !allowed
                    disabledReason: validation_error !== "" ? validation_error : qsTr("Select a battlefield to continue")
                    ToolTip.visible: hovered && allowed
                    ToolTip.text: root.economy_only ? qsTr("Start the settlement (Enter)") : qsTr("Start the battle (Enter)")
                    ToolTip.delay: Design.Metrics.tooltipDelay
                    onClicked: accept_selection()
                }
            }
        }
    }
}
