import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import QtQuick.Window 2.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0

Item {
    id: topRoot

    // What there is to tell of the match.
    required property StateBook facts

    property bool game_is_paused: false
    property real current_speed: 1
    // A match shared with others runs at one speed for everybody.
    property bool speed_locked: false
    property bool commander_rpg_mode: false
    property bool directControl: false

    readonly property bool compact: width < Design.A11y.scaled(1240) || directControl
    readonly property bool splitCounters: !directControl && !topRoot.facts.convoyEscort && width < Design.A11y.scaled(620)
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
    readonly property bool objectiveShownInline: objectiveRow.visible

    // What the match knows of one kind of resource; null while it has no use for it.

    signal economy_help_requested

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
                            tooltip: (topRoot.game_is_paused ? qsTr("Resume (%1)") : qsTr("Pause (%1)")).arg(InputBindings.display_shortcut_for(topRoot.facts.game_ready() && game.commander.mode_state === "active" ? "commander.pause" : "rts.pause"))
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
                            checked: topRoot.facts.game_ready() && game.camera.following_selection === true
                            tone: checked ? "primary" : "secondary"
                            onToggled: {
                                if (topRoot.facts.game_ready() && game.camera.follow_selection)
                                    game.camera.follow_selection(checked);
                            }

                            Connections {
                                function onFollowing_selectionChanged() {
                                    followButton.checked = game.camera.following_selection === true;
                                }

                                target: topRoot.facts.game_ready() ? game.camera : null
                                ignoreUnknownSignals: true
                            }
                        }

                        Design.IronIconButton {
                            iconId: "reset"
                            tooltip: qsTr("Return the camera to your camp (%1)").arg(InputBindings.display_shortcut_for("rts.camera_reset"))
                            onClicked: {
                                if (topRoot.facts.game_ready() && game.camera.reset)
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
                    readonly property bool fits: objectiveGlyph.implicitWidth + spacing + Math.min(objectiveText.implicitWidth, minimumTextWidth) <= budget && (topRoot.facts.objectiveDetailText === "" || objectiveGlyph.implicitWidth + spacing + objectivePercentMetrics.advanceWidth <= budget)

                    anchors.verticalCenter: parent.verticalCenter
                    x: Math.max(0, (budget - width) / 2)
                    spacing: Design.Metrics.space8
                    width: Math.min(objectiveGlyph.implicitWidth + spacing + objectiveText.implicitWidth + (objectiveDetail.visible ? spacing + objectiveDetail.implicitWidth : 0), objectiveRow.budget)
                    visible: topRoot.facts.primaryObjectiveText !== "" && fits && !(topRoot.facts.game_ready() && game.is_spectator_mode)

                    Design.IronHudIcon {
                        id: objectiveGlyph

                        anchors.verticalCenter: parent.verticalCenter
                        iconId: "objective"
                    }

                    TextMetrics {
                        id: objectiveDetailFullMetrics

                        font: objectiveDetail.font
                        text: topRoot.facts.objectiveDetailText
                    }

                    TextMetrics {
                        id: objectivePercentMetrics

                        font: objectiveDetail.font
                        text: topRoot.facts.objectivePercentText
                    }

                    TextMetrics {
                        id: objectiveDetailCompactMetrics

                        font: objectiveDetail.font
                        text: topRoot.facts.objectiveCompactText
                    }

                    Text {
                        id: objectiveDetail

                        readonly property real room: Math.max(0, objectiveRow.budget - objectiveGlyph.width - objectiveRow.spacing)

                        anchors.verticalCenter: parent.verticalCenter

                        width: Math.min(implicitWidth, room)
                        visible: topRoot.facts.objectiveDetailText !== "" && width > 0
                        text: {
                            if (objectiveDetailFullMetrics.advanceWidth <= room || topRoot.facts.objectiveCompactText === "")
                                return objectiveDetailFullMetrics.advanceWidth <= room || topRoot.facts.objectivePercentText === "" ? topRoot.facts.objectiveDetailText : topRoot.facts.objectivePercentText;
                            if (objectiveDetailCompactMetrics.advanceWidth <= room)
                                return topRoot.facts.objectiveCompactText;
                            return topRoot.facts.objectivePercentText;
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
                        text: topRoot.facts.primaryObjectiveText
                        color: Design.Theme.textSecondary
                        font.family: Design.Typography.family
                        font.pixelSize: Design.Typography.label
                        elide: Text.ElideRight
                    }
                }

                MouseArea {
                    id: objectiveFocusArea

                    readonly property bool canFocusTarget: topRoot.facts.missionStaged && topRoot.facts.game_ready() && game.mission.active_has_target

                    anchors.fill: objectiveRow
                    enabled: objectiveRow.visible
                    hoverEnabled: enabled
                    cursorShape: objectiveFocusArea.canFocusTarget ? Qt.PointingHandCursor : Qt.ArrowCursor

                    Design.IronTooltip {
                        visible: objectiveFocusArea.containsMouse && text !== ""
                        text: topRoot.facts.objective_tooltip(objectiveFocusArea.canFocusTarget)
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
                    visible: topRoot.facts.objectivesAvailable
                    iconId: "briefing"
                    tooltip: ((!objectiveRow.fits && topRoot.facts.primaryObjectiveText !== "") ? topRoot.facts.primaryObjectiveText + (topRoot.facts.objectiveDetailText !== "" ? "\n" + topRoot.facts.objectiveDetailText : "") + "\n\n" : "") + (topRoot.objectives_visible ? qsTr("Hide the objectives list") : qsTr("Show every objective and defeat condition")) + " (O)"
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
                        width: (parent.width - Design.Metrics.space4 * 2) * (topRoot.facts.missionStaged ? game.mission.active_fraction : 0)
                        height: 3
                        radius: 1
                        color: Design.Theme.accent
                        visible: !objectiveRow.fits && topRoot.facts.missionStaged && topRoot.facts.objectiveDetailText !== ""
                    }
                }

                Row {
                    id: spectatorBadge

                    anchors.centerIn: parent
                    visible: topRoot.facts.game_ready() && game.is_spectator_mode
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
                columns: topRoot.splitCounters ? topRoot.facts.resource_entries.length + 1 : -1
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
                        readonly property var entry: topRoot.facts.resource_entry(modelData)

                        visible: entry !== null && !topRoot.facts.convoyEscort
                        iconId: modelData
                        iconText: Design.Icons.resourceGlyph(modelData)
                        label: EconomyGuide.resource_label(modelData)
                        amount: entry ? entry.amount || 0 : 0
                        status: topRoot.facts.resource_status(entry)
                        tooltipText: EconomyGuide.resource_tooltip(entry)
                    }
                }

                Design.IronIconButton {
                    iconId: "economy"
                    visible: !topRoot.facts.convoyEscort
                    tooltip: qsTr("Resource and building guide")
                    onClicked: topRoot.economy_help_requested()
                }

                Design.IronDivider {
                    vertical: true
                    Layout.fillHeight: true
                    visible: !topRoot.compact && !topRoot.facts.convoyEscort
                }

                Design.IronResourceCounter {
                    iconId: "population"
                    visible: !topRoot.facts.convoyEscort
                    label: qsTr("Manpower")
                    amountText: topRoot.facts.manpower() + " / " + topRoot.facts.manpower_cap()
                    status: topRoot.facts.manpower_status()
                    tooltipText: topRoot.facts.manpower_tooltip()
                }

                Design.IronDivider {
                    vertical: true
                    Layout.fillHeight: true
                    visible: !topRoot.compact && !topRoot.facts.convoyEscort
                }

                RowLayout {
                    visible: !topRoot.compact && !topRoot.facts.convoyEscort
                    spacing: Design.Metrics.space8

                    Design.IronResourceCounter {
                        iconId: "human"
                        label: qsTr("Human players")
                        amount: topRoot.facts.owner_count("Player")
                    }

                    Design.IronResourceCounter {
                        iconId: "ai"
                        label: qsTr("AI players")
                        amount: topRoot.facts.owner_count("AI")
                    }

                    Design.IronTooltip {
                        visible: ownersHover.hovered
                        text: topRoot.facts.owners_tooltip()
                    }

                    HoverHandler {
                        id: ownersHover
                    }
                }

                Design.IronResourceCounter {
                    id: idleBuilderBadge

                    readonly property int idleCount: topRoot.facts.economy && topRoot.facts.economy.help && topRoot.facts.economy.help.idle_builder_count !== undefined ? topRoot.facts.economy.help.idle_builder_count : 0

                    objectName: "hudIdleBuilderBadge"
                    visible: !topRoot.facts.convoyEscort && !(topRoot.facts.game_ready() && game.is_spectator_mode)
                    iconId: "builder"
                    label: qsTr("Idle builders")
                    amount: idleCount
                    status: idleCount > 0 ? "warning" : "default"
                    clickable: true
                    tooltipText: idleCount > 0 ? qsTr("%1 idle builders. Click to select them; click again to look at them (%2).").arg(idleCount).arg(InputBindings.display_shortcut_for("rts.select_idle_builders")) : qsTr("Every builder is at work.")
                    onClicked: topRoot.facts.select_idle_builders()
                }

                Design.IronIconButton {
                    objectName: "hudCycleProductionButton"
                    iconId: "rally"
                    visible: !topRoot.facts.convoyEscort && !(topRoot.facts.game_ready() && game.is_spectator_mode)
                    tooltip: qsTr("Next production building (%1). Queue troops or trade without moving the camera; hold Shift with the key to look at it.").arg(InputBindings.display_shortcut_for("rts.cycle_production_building"))
                    onClicked: topRoot.facts.cycle_production_building(false)
                }

                Design.IronResourceCounter {
                    iconId: "defeated"
                    label: qsTr("Enemies defeated")
                    amount: topRoot.facts.game_ready() ? game.enemy_troops_defeated : 0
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
        minimap: topRoot.facts.game_ready() ? game.minimap : null
        waveAlerts: (topRoot.facts.game_ready() && game.waves) ? game.waves.alerts : []
        currentTask: topRoot.watchTarget
        tutorialPins: topRoot.tutorialFocusPoints
        taskPins: topRoot.facts.task_pins
    }

    Flow {
        id: fogLegend

        readonly property color visibleSwatch: "#ff9ea452"
        readonly property color exploredSwatch: "#ffc4be8e"
        readonly property color unseenSwatch: "#ffe4d6ba"

        visible: minimap.visible && !(topRoot.facts.game_ready() && game.is_spectator_mode) && !topRoot.commander_rpg_mode && (minimap.hovered || topRoot.camera_legend_visible)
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
