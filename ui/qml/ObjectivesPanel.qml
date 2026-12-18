import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design

Item {
    id: root

    property var mission_objectives: null

    signal close_requested
    property bool over_battle: false

    function game_ready() {
        return typeof game !== 'undefined' && game !== null;
    }

    function refresh_objectives() {
        mission_objectives = (game_ready() && game.setup.current_mission_objectives) ? game.setup.current_mission_objectives() : null;
    }

    function objective_list(key) {
        return (mission_objectives && mission_objectives[key]) ? mission_objectives[key] : [];
    }

    readonly property var stage_list: (game_ready() && game.mission && game.mission.staged) ? game.mission.stages : objective_list("stages")

    readonly property bool stages_are_victory_conditions: game_ready() && game.mission && game.mission.staged && game.mission.stages_mirror_victory_conditions

    anchors.fill: parent
    z: 10
    focus: true
    Keys.onPressed: function (event) {
        if (event.key === Qt.Key_Escape || event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
            root.close_requested();
            event.accepted = true;
        }
    }

    Shortcut {
        enabled: root.visible
        sequences: ["Return", "Enter", "Space", "Esc"]
        onActivated: root.close_requested()
    }
    Component.onCompleted: refresh_objectives()
    onVisibleChanged: {
        if (visible)
            refresh_objectives();
    }

    Connections {
        function onCurrent_mission_changed() {
            root.refresh_objectives();
        }

        ignoreUnknownSignals: true
        target: root.game_ready() ? game.setup : null
    }

    Design.IronScreenBackdrop {
        art: StyleGuide.backdrops[0]
        overBattle: root.over_battle
    }

    Design.IronScreenFrame {
        id: container

        width: Math.min(parent.width - Design.Metrics.space32, Design.A11y.scaled(1000))
        height: Math.min(parent.height - Design.Metrics.space32, Design.A11y.scaled(820))
        framePadding: parent.height < Design.A11y.scaled(760) ? Design.Metrics.space16 : Design.Metrics.space24
        anchors.centerIn: parent
        accessibleName: qsTr("Mission briefing")

        ColumnLayout {
            anchors.fill: parent
            spacing: Design.Metrics.space12

            Design.IronScreenHeader {
                Layout.fillWidth: true
                title: qsTr("Mission Briefing")

                Design.IronIconButton {
                    iconText: Design.Icons.close
                    tooltip: qsTr("Close the briefing")
                    onClicked: root.close_requested()
                }
            }

            Design.BriefingLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true

                factionId: root.game_ready() ? game.local_player_nation : ""
                title: root.mission_objectives && root.mission_objectives.title ? root.mission_objectives.title : ""
                summary: {
                    var orders = root.mission_objectives;
                    if (!orders)
                        return "";
                    var story = orders.summary || "";
                    return orders.teaching_goal ? story + "\n\n" + orders.teaching_goal : story;
                }
                victoryConditions: root.objective_list("victory_conditions")
                defeatConditions: root.objective_list("defeat_conditions")
                optionalObjectives: root.objective_list("optional_objectives")
                stages: root.stage_list
                stagesAreVictoryConditions: root.stages_are_victory_conditions
                victoryMode: root.mission_objectives && root.mission_objectives.victory_mode ? root.mission_objectives.victory_mode : "any"
            }

            RowLayout {
                Layout.fillWidth: true

                Item {
                    Layout.fillWidth: true
                }

                Design.IronButton {
                    text: qsTr("To Battle")
                    tone: "primary"
                    onClicked: root.close_requested()
                }
            }
        }
    }
}
