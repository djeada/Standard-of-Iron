import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import QtQuick.Window 2.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0

Item {
    id: topRoot

    property bool game_is_paused: false
    property real current_speed: 1
    // A match shared with others runs at one speed for everybody.
    property bool speed_locked: false
    property bool commander_rpg_mode: false
    property bool directControl: false

    readonly property bool compact: width < Design.A11y.scaled(1240) || directControl
    readonly property bool splitCounters: !directControl && !convoyEscort && width < Design.A11y.scaled(620)
    readonly property bool stacked: splitCounters || (!directControl && controlsRow.implicitWidth + countersRow.implicitWidth + objectiveZone.Layout.minimumWidth + 2 * barContent.columnSpacing > barContent.width)
    readonly property bool ultraCompact: width < 620
    readonly property var speedOptions: GameSpeeds.options
    readonly property var tutorial: (typeof game !== 'undefined' && game && game.tutorial) ? game.tutorial : null
    readonly property string tutorialFocusRegion: (topRoot.tutorial && topRoot.tutorial.active) ? topRoot.tutorial.focus_region : ""
    readonly property var tutorialFocusPoints: (topRoot.tutorial && topRoot.tutorial.active) ? topRoot.tutorial.focus_points : []

    readonly property real barHeight: bar.height
    readonly property real barRight: bar.x + bar.width
    readonly property rect minimapZone: minimap.visible ? Qt.rect(minimap.x, minimap.y, minimap.width, minimap.height + topRoot.minimapLegendHeight) : Qt.rect(0, 0, 0, 0)

    readonly property real minimapLegendHeight: fogLegend.visible ? Design.Metrics.space4 + fogLegend.implicitHeight + Design.Metrics.space8 : 0

    readonly property bool minimapDragActive: minimap.visible && minimap.pressed

    property bool camera_legend_visible: false
    property bool objectives_visible: false

    signal pause_toggled
    signal speed_changed(real speed)
    signal help_requested
    signal camera_legend_toggled
    signal objectives_toggled

    function game_ready() {
        return typeof game !== 'undefined' && game !== null;
    }

    function speed_label(speed) {
        return GameSpeeds.label(speed);
    }

    function speed_index(speed) {
        return GameSpeeds.index_of(speed);
    }

    function speed_labels() {
        return GameSpeeds.labels();
    }

    property string watchTarget: ""
    readonly property bool missionStaged: game_ready() && game.mission && game.mission.staged
    readonly property var convoyStatus: game_ready() && game.mission && game.mission.convoy ? game.mission.convoy : ({})
    readonly property bool convoyEscort: (convoyStatus.wagons || []).length > 0
    readonly property bool objectiveShownInline: objectiveRow.visible
    readonly property bool objectivesAvailable: game_ready() && !game.is_spectator_mode && (topRoot.missionStaged || (!!game.setup && game.setup.is_mission_match === true))

    readonly property string primaryObjectiveText: {
        if (!missionStaged)
            return "";
        if (game.mission.active_index < 0)
            return qsTr("All objectives complete");
        var staged = game.mission.active_title;
        if (game.mission.active_detail !== "")
            return staged;
        if (game.mission.active_required > 1)
            staged += qsTr(" (%1/%2)").arg(game.mission.active_progress).arg(game.mission.active_required);
        return staged;
    }

    readonly property string objectiveDetailText: (topRoot.missionStaged && game.mission.active_detail) ? game.mission.active_detail : ""
    readonly property string objectiveCompactText: (topRoot.missionStaged && game.mission.active_compact_detail) ? game.mission.active_compact_detail : ""
    readonly property string objectivePercentText: topRoot.objectiveDetailText !== "" ? qsTr("%1%").arg(Math.floor(game.mission.active_fraction * 100)) : ""

    function objective_tooltip(canFocusTarget) {
        var lines = [];
        if (topRoot.primaryObjectiveText !== "")
            lines.push(topRoot.primaryObjectiveText);
        if (topRoot.objectiveDetailText !== "")
            lines.push(topRoot.objectiveDetailText);
        if (topRoot.missionStaged && game.mission.active_hint !== "" && lines.indexOf(game.mission.active_hint) < 0)
            lines.push(game.mission.active_hint);
        if (canFocusTarget)
            lines.push(qsTr("Click to look at the objective."));
        return lines.join("\n");
    }

    function resource_amount(kind) {
        if (!game_ready() || !game.selected_player_state || !game.selected_player_state.resources)
            return 0;
        return game.selected_player_state.resources[kind] || 0;
    }

    readonly property var economy: game_ready() && game.economy ? game.economy : null

    readonly property var resource_entries: {
        var entries = economy && economy.resources ? economy.resources : [];
        var shown = [];
        for (var i = 0; i < entries.length; ++i) {
            if (entries[i].relevant !== false)
                shown.push(entries[i]);
        }
        if (shown.length > 0)
            return shown;
        var fallback = [];
        for (var k = 0; k < EconomyGuide.resourceOrder.length; ++k) {
            var key = EconomyGuide.resourceOrder[k];
            fallback.push({
                    "key": key,
                    "amount": resource_amount(key)
                });
        }
        return fallback;
    }

    // What the match knows of one kind of resource; null while it has no use for it.
    function resource_entry(key) {
        for (var i = 0; i < topRoot.resource_entries.length; ++i) {
            if (topRoot.resource_entries[i].key === key)
                return topRoot.resource_entries[i];
        }
        return null;
    }

    function resource_status(entry) {
        if (!entry || !entry.shortfall || entry.shortfall <= 0)
            return "default";
        return "warning";
    }

    signal economy_help_requested

    property bool idle_selection_pending_focus: false

    function select_idle_builders() {
        if (!game_ready() || !game.orders || !game.orders.select_idle_builders)
            return;
        // First click selects them; a second click while they are still the
        // selection brings the camera to them.
        if (topRoot.idle_selection_pending_focus && game.has_units_selected && game.camera && game.camera.center_on_selection) {
            game.camera.center_on_selection();
            topRoot.idle_selection_pending_focus = false;
            return;
        }
        if (game.orders.select_idle_builders() > 0) {
            topRoot.idle_selection_pending_focus = true;
            idleFocusReset.restart();
        } else {
            Design.Notifications.ambient(qsTr("No idle builders"));
        }
    }

    function cycle_production_building(focus_camera) {
        if (!game_ready() || !game.orders || !game.orders.cycle_production_building)
            return;
        if (game.orders.cycle_production_building("") > 0) {
            if (focus_camera && game.camera && game.camera.center_on_selection)
                game.camera.center_on_selection();
        } else {
            Design.Notifications.ambient(qsTr("No production buildings available"));
        }
    }

    Timer {
        id: idleFocusReset

        interval: 4000
        onTriggered: topRoot.idle_selection_pending_focus = false
    }

    function manpower() {
        return game_ready() && game.selected_player_state ? (game.selected_player_state.manpower || 0) : 0;
    }

    function manpower_tooltip() {
        var state = game_ready() ? game.selected_player_state : null;
        if (state && state.manpower_tooltip)
            return state.manpower_tooltip;
        return qsTr("Men in the field: %1 of %2.\nEvery recruit costs the men in its squad; reserve held at a barracks raises the cap.").arg(topRoot.manpower()).arg(topRoot.manpower_cap());
    }

    function manpower_cap() {
        return game_ready() && game.selected_player_state ? (game.selected_player_state.manpower_cap || 0) : 0;
    }

    function manpower_status() {
        var cap = manpower_cap();
        if (cap <= 0)
            return "disabled";
        var count = manpower();
        if (count >= cap)
            return "danger";
        if (count >= cap * 0.8)
            return "warning";
        return "default";
    }

    function owner_count(type) {
        var owners = game_ready() ? (game.owner_info || []) : [];
        var count = 0;
        for (var i = 0; i < owners.length; ++i) {
            if (owners[i].type === type && owners[i].is_contender !== false)
                count++;
        }
        return count;
    }

    function owners_tooltip() {
        var owners = game_ready() ? (game.owner_info || []) : [];
        var lines = [];
        for (var i = 0; i < owners.length; ++i) {
            if (owners[i].is_contender === false || (owners[i].type !== "Player" && owners[i].type !== "AI"))
                continue;
            var line = owners[i].name;
            if (owners[i].isLocal)
                line += qsTr(" [You]");
            lines.push(line);
        }
        return lines.join("\n");
    }

    Design.IronPanel {
        id: bar

        anchors.left: parent.left
        anchors.leftMargin: topRoot.directControl ? Design.Metrics.hudZoneMargin : 0
        anchors.top: parent.top
        anchors.topMargin: topRoot.directControl ? Design.Metrics.space8 : 0
        width: topRoot.directControl ? Math.min(parent.width - anchors.leftMargin, barContent.implicitWidth + Design.Metrics.space16) : parent.width
        readonly property int extraRows: topRoot.splitCounters ? 2 : topRoot.stacked ? 1 : 0
        height: 2 * contentPadding + Design.Metrics.controlHeight + extraRows * (Design.Metrics.controlHeight + barContent.rowSpacing)
        contentPadding: topRoot.directControl ? Design.Metrics.space4 : Design.Metrics.panelPadding
        raised: false
        still: true
        translucent: true
        chamfer: topRoot.directControl ? Design.Metrics.chamferSmall : 0

        GridLayout {
            id: barContent
            anchors.fill: parent
            anchors.leftMargin: topRoot.directControl ? Design.Metrics.space4 : 0
            anchors.rightMargin: anchors.leftMargin
            columns: topRoot.stacked ? 2 : 3
            columnSpacing: topRoot.compact ? Design.Metrics.space4 : Design.Metrics.space12
            rowSpacing: Design.Metrics.space4

            RowLayout {
                id: controlsRow

                spacing: topRoot.compact ? Design.Metrics.space4 : Design.Metrics.space8
                Layout.alignment: Qt.AlignVCenter

                Item {
                    id: speedZone

                    Layout.fillHeight: true
                    implicitWidth: speedGroup.implicitWidth
                    implicitHeight: speedGroup.implicitHeight

                    RowLayout {
                        id: speedGroup

                        anchors.fill: parent
                        spacing: controlsRow.spacing

                        Design.IronIconButton {
                            iconId: topRoot.game_is_paused ? "play" : "pause"
                            tooltip: (topRoot.game_is_paused ? qsTr("Resume (%1)") : qsTr("Pause (%1)")).arg(InputBindings.display_shortcut_for(topRoot.game_ready() && game.commander.mode_state === "active" ? "commander.pause" : "rts.pause"))
                            onClicked: topRoot.pause_toggled()
                        }

                        Design.IronDivider {
                            vertical: true
                            Layout.fillHeight: true
                            visible: !topRoot.ultraCompact && !topRoot.speed_locked
                        }

                        // The speeds sit in one slot cut into the bar; the one in
                        // force stands up out of it as a block, lettered in gold.
                        Item {
                            visible: !topRoot.compact && !topRoot.speed_locked
                            Layout.alignment: Qt.AlignVCenter
                            implicitWidth: speedRail.implicitWidth + Design.Metrics.space4 * 2
                            implicitHeight: Design.Metrics.controlHeight + Design.Metrics.space4

                            Design.IronPlate {
                                anchors.fill: parent
                                fill: Qt.darker(Design.Theme.panelIron, 1.5)
                                recessed: true
                                outlined: false
                                chamfer: Design.Metrics.chamferSmall
                            }

                            RowLayout {
                                id: speedRail

                                anchors.centerIn: parent
                                spacing: Design.Metrics.space2

                                Repeater {
                                    model: topRoot.speedOptions

                                    delegate: Design.IronButton {
                                        id: speedButton

                                        required property var modelData
                                        readonly property bool isCurrent: topRoot.current_speed === speedButton.modelData

                                        objectName: "speedButton"
                                        Layout.preferredWidth: Design.Metrics.space24 * 2
                                        Layout.preferredHeight: Design.Metrics.controlHeight - Design.Metrics.space4
                                        implicitWidth: Design.Metrics.space24 * 2
                                        text: topRoot.speed_label(modelData)
                                        flat: true
                                        lit: speedButton.isCurrent
                                        accessibleName: qsTr("Battle speed %1").arg(topRoot.speed_label(modelData))
                                        ToolTip.text: qsTr("Battle speed %1").arg(topRoot.speed_label(modelData)) + "\n" + qsTr("Speed up %1, slow down %2").arg(InputBindings.display_shortcut_for("rts.speed_up")).arg(InputBindings.display_shortcut_for("rts.speed_down"))
                                        ToolTip.visible: speedButton.hovered
                                        ToolTip.delay: Design.Metrics.tooltipDelay
                                        onClicked: topRoot.speed_changed(modelData)
                                    }
                                }
                            }
                        }

                        Design.IronDropdown {
                            visible: topRoot.compact && !topRoot.speed_locked
                            Layout.preferredWidth: Design.Metrics.space24 * 3
                            model: topRoot.speed_labels()
                            currentIndex: topRoot.speed_index(topRoot.current_speed)
                            accessibleName: qsTr("Battle speed")
                            onActivated: function (index) {
                                topRoot.speed_changed(topRoot.speedOptions[index]);
                            }
                        }
                    }

                    Design.IronSpotlight {
                        active: topRoot.tutorialFocusRegion === "speed"
                    }
                }

                Design.IronDivider {
                    vertical: true
                    Layout.fillHeight: true
                    visible: !topRoot.ultraCompact && !topRoot.commander_rpg_mode
                }

                Item {
                    id: cameraZone

                    visible: !topRoot.commander_rpg_mode
                    Layout.fillHeight: true
                    implicitWidth: cameraGroup.implicitWidth
                    implicitHeight: cameraGroup.implicitHeight

                    RowLayout {
                        id: cameraGroup

                        anchors.fill: parent
                        spacing: controlsRow.spacing

                        Design.IronIconButton {
                            id: followButton

                            iconId: "follow"
                            tooltip: qsTr("Follow the selection with the camera")
                            checkable: true
                            checked: topRoot.game_ready() && game.camera.following_selection === true
                            tone: checked ? "primary" : "secondary"
                            onToggled: {
                                if (topRoot.game_ready() && game.camera.follow_selection)
                                    game.camera.follow_selection(checked);
                            }

                            Connections {
                                function onFollowing_selectionChanged() {
                                    followButton.checked = game.camera.following_selection === true;
                                }

                                target: topRoot.game_ready() ? game.camera : null
                                ignoreUnknownSignals: true
                            }
                        }

                        Design.IronIconButton {
                            iconId: "reset"
                            tooltip: qsTr("Return the camera to your camp (%1)").arg(InputBindings.display_shortcut_for("rts.camera_reset"))
                            onClicked: {
                                if (topRoot.game_ready() && game.camera.reset)
                                    game.camera.reset();
                            }
                        }

                        Design.IronIconButton {
                            iconId: "camera"
                            tooltip: topRoot.camera_legend_visible ? qsTr("Hide the camera controls") : qsTr("Show how to move the camera")
                            accessibleName: qsTr("Camera controls")
                            checkable: true
                            checked: topRoot.camera_legend_visible
                            tone: checked ? "primary" : "secondary"
                            onToggled: topRoot.camera_legend_toggled()
                        }
                    }

                    Design.IronSpotlight {
                        active: topRoot.tutorialFocusRegion === "camera"
                    }
                }

                Design.IronIconButton {
                    iconId: "help"
                    tooltip: qsTr("Open the field manual (help)")
                    onClicked: topRoot.help_requested()
                }
            }

            Item {
                id: objectiveZone

                visible: !topRoot.directControl
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumWidth: objectivesButton.visible ? objectivesButton.implicitWidth : 0
                clip: true

                Row {
                    id: objectiveRow

                    readonly property real budget: Math.max(0, objectiveZone.width - (objectivesButton.visible ? objectivesButton.width + Design.Metrics.space8 : 0))

                    readonly property real minimumTextWidth: Design.Metrics.space24 * 5
                    readonly property bool fits: objectiveGlyph.implicitWidth + spacing + Math.min(objectiveText.implicitWidth, minimumTextWidth) <= budget && (topRoot.objectiveDetailText === "" || objectiveGlyph.implicitWidth + spacing + objectivePercentMetrics.advanceWidth <= budget)

                    anchors.verticalCenter: parent.verticalCenter
                    x: Math.max(0, (budget - width) / 2)
                    spacing: Design.Metrics.space8
                    width: Math.min(objectiveGlyph.implicitWidth + spacing + objectiveText.implicitWidth + (objectiveDetail.visible ? spacing + objectiveDetail.implicitWidth : 0), objectiveRow.budget)
                    visible: topRoot.primaryObjectiveText !== "" && fits && !(topRoot.game_ready() && game.is_spectator_mode)

                    Design.IronHudIcon {
                        id: objectiveGlyph

                        anchors.verticalCenter: parent.verticalCenter
                        iconId: "objective"
                    }

                    TextMetrics {
                        id: objectiveDetailFullMetrics

                        font: objectiveDetail.font
                        text: topRoot.objectiveDetailText
                    }

                    TextMetrics {
                        id: objectivePercentMetrics

                        font: objectiveDetail.font
                        text: topRoot.objectivePercentText
                    }

                    TextMetrics {
                        id: objectiveDetailCompactMetrics

                        font: objectiveDetail.font
                        text: topRoot.objectiveCompactText
                    }

                    Text {
                        id: objectiveDetail

                        readonly property real room: Math.max(0, objectiveRow.budget - objectiveGlyph.width - objectiveRow.spacing)

                        anchors.verticalCenter: parent.verticalCenter

                        width: Math.min(implicitWidth, room)
                        visible: topRoot.objectiveDetailText !== "" && width > 0
                        text: {
                            if (objectiveDetailFullMetrics.advanceWidth <= room || topRoot.objectiveCompactText === "")
                                return objectiveDetailFullMetrics.advanceWidth <= room || topRoot.objectivePercentText === "" ? topRoot.objectiveDetailText : topRoot.objectivePercentText;
                            if (objectiveDetailCompactMetrics.advanceWidth <= room)
                                return topRoot.objectiveCompactText;
                            return topRoot.objectivePercentText;
                        }
                        color: Design.Theme.accent
                        font.family: Design.Typography.family
                        font.pixelSize: Design.Typography.label
                        elide: Text.ElideRight
                    }

                    Text {
                        id: objectiveText

                        anchors.verticalCenter: parent.verticalCenter
                        width: Math.min(implicitWidth, Math.max(0, objectiveRow.budget - objectiveGlyph.width - objectiveRow.spacing - (objectiveDetail.visible ? objectiveDetail.width + objectiveRow.spacing : 0)))
                        visible: width > 0
                        text: topRoot.primaryObjectiveText
                        color: Design.Theme.textSecondary
                        font.family: Design.Typography.family
                        font.pixelSize: Design.Typography.label
                        elide: Text.ElideRight
                    }
                }

                MouseArea {
                    id: objectiveFocusArea

                    readonly property bool canFocusTarget: topRoot.missionStaged && topRoot.game_ready() && game.mission.active_has_target

                    anchors.fill: objectiveRow
                    enabled: objectiveRow.visible
                    hoverEnabled: enabled
                    cursorShape: objectiveFocusArea.canFocusTarget ? Qt.PointingHandCursor : Qt.ArrowCursor

                    Design.IronTooltip {
                        visible: objectiveFocusArea.containsMouse && text !== ""
                        text: topRoot.objective_tooltip(objectiveFocusArea.canFocusTarget)
                    }

                    onClicked: {
                        if (objectiveFocusArea.canFocusTarget)
                            game.mission.focus_active_stage();
                    }
                }

                Design.IronSpotlight {
                    target: objectiveRow.visible ? objectiveRow : objectivesButton
                    active: topRoot.tutorialFocusRegion === "objective" && (objectiveRow.visible || objectiveButtonProgress.visible)
                }

                Design.IronIconButton {
                    id: objectivesButton

                    objectName: "objectivesToggleButton"
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    visible: topRoot.objectivesAvailable
                    iconId: "briefing"
                    tooltip: ((!objectiveRow.fits && topRoot.primaryObjectiveText !== "") ? topRoot.primaryObjectiveText + (topRoot.objectiveDetailText !== "" ? "\n" + topRoot.objectiveDetailText : "") + "\n\n" : "") + (topRoot.objectives_visible ? qsTr("Hide the objectives list") : qsTr("Show every objective and defeat condition")) + " (O)"
                    accessibleName: qsTr("Objectives")
                    checkable: true
                    uiSound: "none"
                    checked: topRoot.objectives_visible
                    tone: checked ? "primary" : "secondary"
                    onToggled: topRoot.objectives_toggled()

                    Connections {
                        function onObjectives_visibleChanged() {
                            objectivesButton.checked = topRoot.objectives_visible;
                        }

                        target: topRoot
                    }

                    Rectangle {
                        id: objectiveButtonProgress

                        objectName: "objectiveButtonProgress"
                        anchors.left: parent.left
                        anchors.bottom: parent.bottom
                        anchors.leftMargin: Design.Metrics.space4
                        anchors.bottomMargin: Design.Metrics.space4
                        width: (parent.width - Design.Metrics.space4 * 2) * (topRoot.missionStaged ? game.mission.active_fraction : 0)
                        height: 3
                        radius: 1
                        color: Design.Theme.accent
                        visible: !objectiveRow.fits && topRoot.missionStaged && topRoot.objectiveDetailText !== ""
                    }
                }

                Row {
                    id: spectatorBadge

                    anchors.centerIn: parent
                    visible: topRoot.game_ready() && game.is_spectator_mode
                    spacing: Design.Metrics.space4
                    Accessible.name: spectatorLabel.text

                    Design.IronHudIcon {
                        anchors.verticalCenter: parent.verticalCenter
                        iconId: "spectator"
                    }

                    Design.IronBadge {
                        id: spectatorLabel

                        anchors.verticalCenter: parent.verticalCenter
                        visible: implicitWidth + spectatorBadge.spacing + Design.Metrics.iconMedium <= objectiveZone.width
                        tone: Design.Theme.warning
                        text: qsTr("SPECTATOR")
                    }

                    Design.IronTooltip {
                        visible: spectatorHover.hovered
                        text: qsTr("Watching a CPU-only match. You cannot issue commands.")
                    }

                    HoverHandler {
                        id: spectatorHover
                    }
                }
            }

            GridLayout {
                id: countersRow

                visible: !topRoot.directControl
                // At high UI scales give the five resources and their guide a row.
                columns: topRoot.splitCounters ? topRoot.resource_entries.length + 1 : -1
                columnSpacing: topRoot.splitCounters ? Design.Metrics.space4 : topRoot.compact ? Design.Metrics.space8 : Design.Metrics.space12
                rowSpacing: barContent.rowSpacing
                Layout.alignment: Qt.AlignVCenter | (topRoot.stacked ? Qt.AlignHCenter : Qt.AlignRight)
                Layout.columnSpan: topRoot.stacked ? 2 : 1

                Repeater {
                    // One counter per kind for the life of the bar, shown or hidden.
                    // Rebuilding them on a change destroys items the bar is measuring.
                    model: EconomyGuide.resourceOrder

                    delegate: Design.IronResourceCounter {
                        required property string modelData
                        readonly property var entry: topRoot.resource_entry(modelData)

                        visible: entry !== null && !topRoot.convoyEscort
                        iconId: modelData
                        iconText: Design.Icons.resourceGlyph(modelData)
                        label: EconomyGuide.resource_label(modelData)
                        amount: entry ? entry.amount || 0 : 0
                        status: topRoot.resource_status(entry)
                        tooltipText: EconomyGuide.resource_tooltip(entry)
                    }
                }

                Design.IronIconButton {
                    iconId: "economy"
                    visible: !topRoot.convoyEscort
                    tooltip: qsTr("Resource and building guide")
                    onClicked: topRoot.economy_help_requested()
                }

                Design.IronDivider {
                    vertical: true
                    Layout.fillHeight: true
                    visible: !topRoot.compact && !topRoot.convoyEscort
                }

                Design.IronResourceCounter {
                    iconId: "population"
                    visible: !topRoot.convoyEscort
                    label: qsTr("Manpower")
                    amountText: topRoot.manpower() + " / " + topRoot.manpower_cap()
                    status: topRoot.manpower_status()
                    tooltipText: topRoot.manpower_tooltip()
                }

                Design.IronDivider {
                    vertical: true
                    Layout.fillHeight: true
                    visible: !topRoot.compact && !topRoot.convoyEscort
                }

                RowLayout {
                    visible: !topRoot.compact && !topRoot.convoyEscort
                    spacing: Design.Metrics.space8

                    Design.IronResourceCounter {
                        iconId: "human"
                        label: qsTr("Human players")
                        amount: topRoot.owner_count("Player")
                    }

                    Design.IronResourceCounter {
                        iconId: "ai"
                        label: qsTr("AI players")
                        amount: topRoot.owner_count("AI")
                    }

                    Design.IronTooltip {
                        visible: ownersHover.hovered
                        text: topRoot.owners_tooltip()
                    }

                    HoverHandler {
                        id: ownersHover
                    }
                }

                Design.IronResourceCounter {
                    id: idleBuilderBadge

                    readonly property int idleCount: topRoot.economy && topRoot.economy.help && topRoot.economy.help.idle_builder_count !== undefined ? topRoot.economy.help.idle_builder_count : 0

                    objectName: "hudIdleBuilderBadge"
                    visible: !topRoot.convoyEscort && !(topRoot.game_ready() && game.is_spectator_mode)
                    iconId: "builder"
                    label: qsTr("Idle builders")
                    amount: idleCount
                    status: idleCount > 0 ? "warning" : "default"
                    clickable: true
                    tooltipText: idleCount > 0 ? qsTr("%1 idle builders. Click to select them; click again to look at them (%2).").arg(idleCount).arg(InputBindings.display_shortcut_for("rts.select_idle_builders")) : qsTr("Every builder is at work.")
                    onClicked: topRoot.select_idle_builders()
                }

                Design.IronIconButton {
                    objectName: "hudCycleProductionButton"
                    iconId: "rally"
                    visible: !topRoot.convoyEscort && !(topRoot.game_ready() && game.is_spectator_mode)
                    tooltip: qsTr("Next production building (%1). Queue troops or trade without moving the camera; hold Shift with the key to look at it.").arg(InputBindings.display_shortcut_for("rts.cycle_production_building"))
                    onClicked: topRoot.cycle_production_building(false)
                }

                Design.IronResourceCounter {
                    iconId: "defeated"
                    label: qsTr("Enemies defeated")
                    amount: topRoot.game_ready() ? game.enemy_troops_defeated : 0
                }
            }
        }
    }

    MinimapView {
        id: minimap

        readonly property real screenHeight: topRoot.Window.height > 0 ? topRoot.Window.height : 900

        visible: !topRoot.ultraCompact
        width: Math.round(screenHeight * (topRoot.directControl ? 0.16 : 0.2))
        height: width
        anchors.right: parent.right

        anchors.top: topRoot.directControl ? parent.top : bar.bottom
        anchors.rightMargin: Design.Metrics.hudZoneMargin
        anchors.topMargin: Design.Metrics.space8
        z: 100
        accessibleName: qsTr("Minimap")
        tip: qsTr("Left click moves the camera, right click orders selected troops.\nVisible: currently scouted, enemies shown.\nExplored: seen before, terrain only.\nUnseen: never scouted.")
        minimap: topRoot.game_ready() ? game.minimap : null
        waveAlerts: (topRoot.game_ready() && game.waves) ? game.waves.alerts : []
        currentTask: topRoot.watchTarget
        tutorialPins: topRoot.tutorialFocusPoints
        taskPins: {
            if (!topRoot.game_ready() || !game.mission)
                return [];
            var pins = topRoot.convoyStatus.pins;
            if (pins)
                return pins;
            var watch = game.mission.watch;
            return watch && watch.pins ? watch.pins : game.mission.markers;
        }
    }

    Flow {
        id: fogLegend

        readonly property color visibleSwatch: "#ff9ea452"
        readonly property color exploredSwatch: "#ffc4be8e"
        readonly property color unseenSwatch: "#ffe4d6ba"

        visible: minimap.visible && !(topRoot.game_ready() && game.is_spectator_mode) && !topRoot.commander_rpg_mode && (minimap.hovered || topRoot.camera_legend_visible)
        anchors.right: minimap.right
        anchors.top: minimap.bottom
        anchors.topMargin: Design.Metrics.space4
        spacing: Design.Metrics.space8
        z: 100

        Repeater {
            model: [{
                    "swatch": fogLegend.visibleSwatch,
                    "label": qsTr("Visible")
                }, {
                    "swatch": fogLegend.exploredSwatch,
                    "label": qsTr("Explored")
                }, {
                    "swatch": fogLegend.unseenSwatch,
                    "label": qsTr("Unseen")
                }]

            delegate: Row {
                required property var modelData

                spacing: Design.Metrics.space2

                Rectangle {
                    width: Design.Metrics.space8
                    height: width
                    anchors.verticalCenter: parent.verticalCenter
                    color: parent.modelData.swatch
                    border.width: Design.Metrics.borderThin
                    border.color: Design.Theme.borderSubtle
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: parent.modelData.label
                    color: Design.Theme.textSecondary
                    font.family: Design.Typography.family
                    font.pixelSize: Design.Typography.caption
                    font.weight: Design.Typography.medium
                }
            }
        }
    }

    Design.IronPlate {
        visible: fogLegend.visible
        anchors.fill: fogLegend
        anchors.leftMargin: -Design.Metrics.space8
        anchors.rightMargin: -Design.Metrics.space4
        anchors.topMargin: -Design.Metrics.space2
        anchors.bottomMargin: -Design.Metrics.space2
        z: 99
        opacity: 0.86
    }
}
