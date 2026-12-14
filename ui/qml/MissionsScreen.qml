import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0

Item {
    id: root

    property var missions: []
    property int selected_index: -1

    readonly property var selected: (selected_index >= 0 && selected_index < missions.length) ? missions[selected_index] : null
    readonly property var selected_objective_lines: objective_lines(selected)
    readonly property bool compact: layout.compact
    readonly property bool shallow: layout.shallow
    // Brass marks what is picked; green is kept for what is already won.
    readonly property color selected_tone: Design.Theme.accent
    readonly property color status_tone: (selected && selected.completed) ? Design.Theme.success : Design.Theme.accent
    readonly property int completed_count: {
        var count = 0;
        for (var i = 0; i < missions.length; i++) {
            if (missions[i] && missions[i].completed)
                count++;
        }
        return count;
    }

    property string selected_difficulty: (typeof game !== "undefined" && game.setup) ? game.setup.preferred_difficulty : DifficultyCatalog.defaultId

    signal mission_chosen(string file_path, string difficulty)
    signal cancelled
    readonly property alias record_replay: recording_options.record_match
    readonly property alias record_replay_view: recording_options.record_view

    function refresh_missions() {
        if (typeof game === "undefined" || !game.setup)
            return;
        if (game.setup.load_missions)
            game.setup.load_missions();
        missions = game.setup.missions || [];
        clamp_selection();
    }

    function clamp_selection() {
        if (missions.length === 0)
            selected_index = -1;
        else if (selected_index < 0 || selected_index >= missions.length)
            selected_index = 0;
    }

    function condition_lines(conditions) {
        if (!conditions)
            return [];
        var lines = [];
        for (var i = 0; i < conditions.length; i++) {
            var line = conditions[i];
            if (line && line.description)
                lines.push(String(line.description));
        }
        return lines;
    }

    function objective_lines(mission) {
        return root.condition_lines(mission ? mission.objectives : null);
    }

    function bonus_lines(mission) {
        return root.condition_lines(mission ? mission.optional_objectives : null);
    }

    function failure_lines(mission) {
        return root.condition_lines(mission ? mission.defeat_conditions : null);
    }

    function starting_force_text(mission, want_structures) {
        if (!mission || !mission.starting_force || mission.starting_force.length === 0)
            return "";
        var check_structures = want_structures === true;
        var parts = [];
        for (var i = 0; i < mission.starting_force.length; i++) {
            var unit = mission.starting_force[i];
            if (!unit)
                continue;
            var is_struct = !!unit.is_structure;
            if (want_structures !== undefined && is_struct !== check_structures)
                continue;
            parts.push(qsTr("%1 × %2").arg(Design.Numerals.grouped(unit.count)).arg(Design.Icons.humanise(String(unit.type))));
        }
        return parts.join(", ");
    }

    function starting_supplies_text(mission) {
        if (!mission || !mission.starting_resources || mission.starting_resources.length === 0)
            return "";
        var parts = [];
        for (var i = 0; i < mission.starting_resources.length; i++) {
            var stock = mission.starting_resources[i];
            if (!stock)
                continue;
            parts.push(qsTr("%1 %2").arg(Design.Numerals.grouped(stock.amount)).arg(Design.Icons.humanise(String(stock.type))));
        }
        return parts.join(", ");
    }

    function orders_heading(mission) {
        if (!mission)
            return "";
        if (root.objective_lines(mission).length < 2)
            return qsTr("Orders");
        return String(mission.victory_mode).toLowerCase() === "any" ? qsTr("Orders — any one of these ends it") : qsTr("Orders — all of them, or none");
    }

    function field_size(mission) {
        if (!mission || !mission.map_width || !mission.map_height)
            return "";
        return mission.map_width + " × " + mission.map_height;
    }

    function mission_meta(mission) {
        if (!mission)
            return "";
        var parts = [];
        if (mission.map_name)
            parts.push(String(mission.map_name));
        var size = root.field_size(mission);
        if (size.length > 0)
            parts.push(size);
        return parts.join("  •  ");
    }

    function player_faction_label(mission) {
        if (!mission)
            return "";
        var raw = String(mission.player_nation || mission.player_faction || "").toLowerCase();
        if (raw.length === 0)
            return "";
        if (raw.indexOf("carth") !== -1)
            return qsTr("Carthage");
        if (raw.indexOf("roman") !== -1 || raw.indexOf("rome") !== -1)
            return qsTr("Rome");
        return Design.Icons.humanise(raw);
    }

    function preview_configs(mission) {
        if (!mission || !mission.map_path)
            return [];
        var nation = String(mission.player_nation || "");
        if (nation.length === 0 && String(mission.player_faction || "").toLowerCase().indexOf("carth") !== -1)
            nation = "carthage";
        return [{
                "player_id": 1,
                "playerName": qsTr("You"),
                "colorIndex": nation === "carthage" ? 1 : 0,
                "team_id": 1,
                "nationId": nation.length > 0 ? nation : "roman_republic",
                "isHuman": true
            }];
    }

    function start_selected() {
        if (!root.selected || !root.selected.file_path)
            return;
        root.mission_chosen(String(root.selected.file_path), root.selected_difficulty);
    }

    anchors.fill: parent
    focus: true

    onVisibleChanged: {
        if (visible)
            refresh_missions();
    }

    onSelected_indexChanged: Qt.callLater(function () {
            if (root.selected_index >= 0)
                mission_list.positionViewAtIndex(root.selected_index, ListView.Contain);
            briefing_scroll.contentY = 0;
            objectives_scroll.contentY = 0;
        })

    Keys.onPressed: function (event) {
        if (event.key === Qt.Key_Escape) {
            root.cancelled();
            event.accepted = true;
        } else if (event.key === Qt.Key_Down) {
            if (root.selected_index < root.missions.length - 1)
                root.selected_index++;
            event.accepted = true;
        } else if (event.key === Qt.Key_Up) {
            if (root.selected_index > 0)
                root.selected_index--;
            event.accepted = true;
        } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
            root.start_selected();
            event.accepted = true;
        }
    }

    Connections {
        function onMissions_changed() {
            root.missions = game.setup.missions || [];
            root.clamp_selection();
        }

        target: (typeof game !== "undefined") ? game.setup : null
    }

    Design.IronSetupLayout {
        id: layout

        art: StyleGuide.backdrops[2]
        eyebrow: qsTr("FIELD ORDERS · SECOND PUNIC WAR")
        title: qsTr("Missions")
        subtitle: qsTr("One small field, one order to carry out. No campaign to lose, no second army to worry about.")
        accessibleName: qsTr("Mission orders")
        listTitle: qsTr("Dispatches")
        listCount: root.missions.length > 0 ? qsTr("%1 / %2").arg(Design.Numerals.grouped(root.completed_count)).arg(Design.Numerals.grouped(root.missions.length)) : ""
        listCountColor: root.completed_count === root.missions.length ? Design.Theme.success : Design.Theme.accent
        listCountObjectName: "missionsCompletedCount"
        onBack: root.cancelled()

        list: [
            Text {
                anchors.centerIn: parent
                width: Math.max(0, parent.width - Design.Metrics.space24 * 2)
                visible: root.missions.length === 0
                text: qsTr("No missions are installed.")
                color: Design.Theme.textSecondary
                font.family: Design.Typography.family
                font.pixelSize: Design.Typography.label
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
            },
            ListView {
                id: mission_list

                readonly property int gutter: Design.Metrics.scrollBarThickness + Design.Metrics.space4

                anchors.fill: parent
                model: root.missions
                spacing: Design.Metrics.space2
                clip: true
                currentIndex: root.selected_index
                boundsBehavior: Flickable.StopAtBounds
                visible: root.missions.length > 0
                keyNavigationWraps: false

                ScrollBar.vertical: Design.IronScrollBar {
                    objectName: "missionListScrollBar"
                }

                delegate: Rectangle {
                    id: row

                    required property int index
                    required property var modelData

                    readonly property bool is_selected: root.selected_index === row.index
                    readonly property bool is_done: !!(row.modelData && row.modelData.completed)

                    width: Math.max(0, mission_list.width - mission_list.gutter)
                    implicitHeight: Math.max(Design.A11y.scaled(56), row_layout.implicitHeight + Design.Metrics.space16)
                    radius: Design.Metrics.radiusSmall
                    color: row.is_selected ? Design.Theme.rowSelectedFill : (row_mouse.containsMouse ? Design.Theme.rowHoverFill : "transparent")
                    Accessible.role: Accessible.ListItem
                    Accessible.name: row.modelData ? String(row.modelData.title) : ""
                    Accessible.description: row.is_done ? row_stars.description : root.mission_meta(row.modelData)
                    Accessible.selected: row.is_selected

                    Rectangle {
                        anchors.left: parent.left
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        width: Design.Metrics.space4
                        radius: width / 2
                        color: Design.Theme.accent
                        visible: row.is_selected
                    }

                    RowLayout {
                        id: row_layout

                        anchors.fill: parent
                        anchors.leftMargin: Design.Metrics.space12
                        anchors.rightMargin: Design.Metrics.space8
                        anchors.topMargin: Design.Metrics.space8
                        anchors.bottomMargin: Design.Metrics.space8
                        spacing: Design.Metrics.space12

                        Text {
                            Layout.preferredWidth: Design.A11y.scaled(36)
                            Layout.alignment: Qt.AlignVCenter
                            text: Design.Numerals.ordinal(row.index)
                            color: row.is_selected ? Design.Theme.accent : Design.Theme.textDisabled
                            font.family: Design.Typography.displayFamily
                            font.pixelSize: Design.Typography.label
                            font.weight: Design.Typography.bold
                            horizontalAlignment: Text.AlignHCenter
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: Design.Metrics.space2

                            Text {
                                objectName: "missionRowTitle"
                                Layout.fillWidth: true
                                text: row.modelData ? String(row.modelData.title) : ""
                                color: Design.Theme.textPrimary
                                font.family: Design.Typography.displayFamily
                                font.pixelSize: Design.Typography.body
                                font.weight: Design.Typography.bold
                                wrapMode: Text.WordWrap
                                maximumLineCount: 2
                                elide: Text.ElideRight
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Design.Metrics.space8

                                Text {
                                    Layout.fillWidth: true
                                    text: row.modelData && row.modelData.map_name ? String(row.modelData.map_name) : ""
                                    color: Design.Theme.textSecondary
                                    font.family: Design.Typography.family
                                    font.pixelSize: Design.Typography.caption
                                    elide: Text.ElideRight
                                }

                                DifficultyStars {
                                    id: row_stars

                                    objectName: "missionRowStars"
                                    completed: row.is_done
                                    difficulty_id: row.modelData && row.modelData.completed_difficulty ? row.modelData.completed_difficulty : ""
                                    star_size: Design.A11y.scaled(12)
                                }
                            }
                        }
                    }

                    MouseArea {
                        id: row_mouse

                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onContainsMouseChanged: {
                            if (containsMouse)
                                Design.UiSound.hover();
                        }
                        onClicked: {
                            Design.UiSound.activate();
                            root.selected_index = row.index;
                        }
                        onDoubleClicked: {
                            root.selected_index = row.index;
                            root.start_selected();
                        }
                    }

                    Behavior on color  {
                        ColorAnimation {
                            duration: Design.Motion.fast
                        }
                    }
                }
            }
        ]

        options: [
            DifficultySelector {
                objectName: "missionDifficultySelector"
                Layout.preferredWidth: Math.min(Design.A11y.scaled(480), Math.round(layout.frameWidth * 0.52))
                Layout.alignment: Qt.AlignTop
                segmented: true
                selected_id: root.selected_difficulty
                onChosen: function (difficulty_id) {
                    root.selected_difficulty = difficulty_id;
                }
            },
            ReplayRecordingOptions {
                id: recording_options

                Layout.fillWidth: true
                Layout.alignment: Qt.AlignTop
            }
        ]

        actions: [
            Design.IronButton {
                objectName: "missionDeployButton"
                implicitWidth: Design.A11y.scaled(190)
                implicitHeight: Design.Metrics.controlHeight + Design.Metrics.space8
                enabled: root.selected !== null
                text: qsTr("Start ▶")
                tone: "primary"
                accessibleName: qsTr("Start")
                onClicked: root.start_selected()
            }
        ]

        Text {
            anchors.centerIn: parent
            width: Math.max(0, parent.width - Design.Metrics.space24 * 2)
            visible: root.selected === null
            text: qsTr("Choose a dispatch to review its field orders.")
            color: Design.Theme.textSecondary
            font.family: Design.Typography.family
            font.pixelSize: Design.Typography.label
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
        }

        ColumnLayout {
            id: stage

            anchors.fill: parent
            spacing: layout.gap
            visible: root.selected !== null

            RowLayout {
                Layout.fillWidth: true
                spacing: Design.Metrics.space16

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Design.Metrics.space4

                    Text {
                        Layout.fillWidth: true
                        text: root.selected ? String(root.selected.title) : ""
                        color: Design.Theme.textPrimary
                        font.family: Design.Typography.displayFamily
                        font.pixelSize: root.shallow ? Design.Typography.heading : Design.Typography.title
                        font.weight: Design.Typography.bold
                        wrapMode: Text.WordWrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Design.Metrics.space8

                        Design.IronBadge {
                            objectName: "missionPlayerFactionBadge"
                            visible: root.player_faction_label(root.selected).length > 0
                            text: root.player_faction_label(root.selected)
                            tone: Design.Theme.accent
                        }

                        Text {
                            Layout.fillWidth: true
                            text: root.mission_meta(root.selected)
                            color: Design.Theme.textSecondary
                            font.family: Design.Typography.family
                            font.pixelSize: Design.Typography.label
                            elide: Text.ElideRight
                        }
                    }
                }

                ColumnLayout {
                    Layout.alignment: Qt.AlignVCenter
                    spacing: Design.Metrics.space4
                    visible: !!(root.selected && root.selected.completed)

                    DifficultyStars {
                        id: selected_stars

                        objectName: "missionCompletionStars"
                        Layout.alignment: Qt.AlignRight
                        completed: !!(root.selected && root.selected.completed)
                        difficulty_id: root.selected && root.selected.completed_difficulty ? root.selected.completed_difficulty : ""
                        star_size: Design.A11y.scaled(22)
                    }

                    Text {
                        objectName: "missionCarriedOutNote"
                        Layout.alignment: Qt.AlignRight
                        text: selected_stars.description
                        color: root.status_tone
                        font.family: Design.Typography.family
                        font.pixelSize: Design.Typography.caption
                        font.weight: Design.Typography.medium
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: layout.gap

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: Design.Metrics.space16

                    Item {
                        id: selected_objectives

                        readonly property var lines: root.selected_objective_lines
                        readonly property int height_cap: Math.min(root.shallow ? Design.A11y.scaled(120) : Design.A11y.scaled(200), Math.round(stage.height * 0.36))

                        objectName: "selectedMissionObjectives"
                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.min(objectives_list.implicitHeight, selected_objectives.height_cap)
                        Layout.minimumHeight: Layout.preferredHeight
                        visible: selected_objectives.lines.length > 0
                        Accessible.role: Accessible.Pane
                        Accessible.name: root.orders_heading(root.selected)
                        Accessible.description: selected_objectives.lines.join(". ")

                        Flickable {
                            id: objectives_scroll

                            anchors.fill: parent
                            clip: true
                            contentWidth: width
                            contentHeight: objectives_list.implicitHeight
                            flickableDirection: Flickable.VerticalFlick
                            boundsBehavior: Flickable.StopAtBounds
                            interactive: contentHeight > height

                            ScrollBar.vertical: Design.IronScrollBar {
                                objectName: "selectedMissionObjectivesScrollBar"
                            }

                            MissionOrderList {
                                id: objectives_list

                                objectName: "selectedMissionObjectivesList"
                                width: Math.max(0, objectives_scroll.width - briefing_scroll.gutter)
                                heading: root.orders_heading(root.selected)
                                heading_color: root.selected_tone
                                marker: "◆"
                                lines: selected_objectives.lines
                            }
                        }
                    }

                    Flickable {
                        id: briefing_scroll

                        objectName: "missionBriefing"

                        readonly property int gutter: Design.Metrics.scrollBarThickness + Design.Metrics.space4

                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        contentWidth: width
                        contentHeight: briefing_column.implicitHeight
                        flickableDirection: Flickable.VerticalFlick
                        boundsBehavior: Flickable.StopAtBounds

                        function scroll_by_wheel(angle_delta) {
                            var limit = Math.max(0, briefing_scroll.contentHeight - briefing_scroll.height);
                            var step = (angle_delta / 120) * Design.Metrics.space24 * 2;
                            briefing_scroll.contentY = Math.max(0, Math.min(limit, briefing_scroll.contentY - step));
                        }

                        ScrollBar.vertical: Design.IronScrollBar {
                            objectName: "missionBriefingScrollBar"
                        }

                        ColumnLayout {
                            id: briefing_column

                            width: Math.max(0, briefing_scroll.width - briefing_scroll.gutter)
                            spacing: Design.Metrics.space16

                            Text {
                                Layout.fillWidth: true
                                visible: text.length > 0
                                text: root.selected && root.selected.summary ? String(root.selected.summary) : ""
                                color: Design.Theme.textSecondary
                                font.family: Design.Typography.displayFamily
                                font.pixelSize: Design.Typography.body
                                lineHeight: 1.15
                                wrapMode: Text.WordWrap
                            }

                            MissionOrderList {
                                Layout.fillWidth: true
                                heading: qsTr("Worth doing as well")
                                heading_color: Design.Theme.warning
                                marker: "◆"
                                lines: root.bonus_lines(root.selected)
                            }

                            MissionOrderList {
                                Layout.fillWidth: true
                                heading: qsTr("You bring")
                                heading_color: Design.Theme.textSecondary
                                marker: Design.Icons.formation
                                lines: root.starting_force_text(root.selected, false).length > 0 ? [root.starting_force_text(root.selected, false)] : []
                            }

                            MissionOrderList {
                                Layout.fillWidth: true
                                heading: qsTr("Garrison & works")
                                heading_color: Design.Theme.textSecondary
                                marker: Design.Icons.build
                                lines: root.starting_force_text(root.selected, true).length > 0 ? [root.starting_force_text(root.selected, true)] : []
                            }

                            MissionOrderList {
                                Layout.fillWidth: true
                                heading: qsTr("You start with")
                                heading_color: Design.Theme.textSecondary
                                marker: Design.Icons.collect
                                lines: root.starting_supplies_text(root.selected).length > 0 ? [root.starting_supplies_text(root.selected)] : [qsTr("Nothing in the stores. Everything you spend, you gather first.")]
                            }

                            MissionOrderList {
                                Layout.fillWidth: true
                                heading: qsTr("Defeat conditions")
                                heading_color: Design.Theme.danger
                                marker: Design.Icons.warning
                                lines: root.failure_lines(root.selected)
                            }
                        }
                    }
                }

                Item {
                    id: field_preview_frame

                    readonly property int side: Math.round(Math.min(stage.width * 0.42, Design.A11y.scaled(460)))
                    // The frame takes the map's own shape, so no bars are drawn beside it.
                    readonly property real aspect: root.selected && root.selected.map_width > 0 && root.selected.map_height > 0 ? Math.max(0.5, Math.min(1, root.selected.map_height / root.selected.map_width)) : 1

                    objectName: "missionFieldPreviewFrame"
                    Layout.preferredWidth: side
                    Layout.maximumWidth: side
                    Layout.preferredHeight: Math.round(side * aspect)
                    Layout.maximumHeight: Layout.preferredHeight
                    Layout.fillHeight: true
                    Layout.alignment: Qt.AlignTop
                    visible: !root.compact

                    MouseArea {
                        anchors.fill: parent
                        acceptedButtons: Qt.NoButton
                        onWheel: function (wheel) {
                            briefing_scroll.scroll_by_wheel(wheel.angleDelta.y !== 0 ? wheel.angleDelta.y : wheel.pixelDelta.y * 4);
                            wheel.accepted = true;
                        }
                    }

                    MapPreview {
                        anchors.fill: parent
                        color: Design.Theme.backgroundDeep
                        border.color: Design.Theme.borderSubtle
                        border.width: Design.Metrics.borderThin
                        legend_text: ""
                        map_path: root.selected ? String(root.selected.map_path) : ""
                        player_configs: root.preview_configs(root.selected)
                    }
                }
            }
        }
    }
}
