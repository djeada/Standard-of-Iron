import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// The quest list for a mission that can be overrun: what has to be done, what
// may be done, and how close the dead are to taking the valley. Shown in both
// views, since the clock runs whichever one the player is in.
Item {
    id: questRoot

    readonly property var mission: (typeof game !== 'undefined' && game && game.mission) ? game.mission : null
    readonly property bool has_quests: mission !== null && mission.outposts_limit > 0
    property var optional_titles: []

    function refresh_titles() {
        var objectives = (typeof game !== 'undefined' && game && game.setup && game.setup.current_mission_objectives) ? game.setup.current_mission_objectives() : null;
        questRoot.optional_titles = (objectives && objectives.optional_objectives) ? objectives.optional_objectives : [];
    }

    function quest_rows() {
        var rows = [];
        if (!questRoot.has_quests)
            return rows;
        var stages = questRoot.mission.stages;
        for (var i = 0; i < stages.length; ++i)
            rows.push({
                    "title": stages[i].title,
                    "done": !!stages[i].complete,
                    "fraction": Math.max(0, Math.min(1, Number(stages[i].fraction || 0))),
                    "optional": false
                });
        var optional = questRoot.mission.optional;
        for (var j = 0; j < optional.length; ++j) {
            var source = questRoot.optional_titles[optional[j].index];
            if (source && source.description)
                rows.push({
                        "title": source.description,
                        "done": !!optional[j].complete,
                        "fraction": Math.max(0, Math.min(1, Number(optional[j].fraction || 0))),
                        "optional": true
                    });
        }
        return rows;
    }

    implicitWidth: panel.implicitWidth
    implicitHeight: panel.implicitHeight
    onHas_questsChanged: refresh_titles()
    Component.onCompleted: refresh_titles()

    Connections {
        function onCurrent_mission_changed() {
            questRoot.refresh_titles();
        }

        ignoreUnknownSignals: true
        target: (typeof game !== 'undefined' && game && game.setup) ? game.setup : null
    }

    Design.IronPanel {
        id: panel

        raised: true
        implicitWidth: Design.A11y.scaled(312)
        implicitHeight: content.implicitHeight + contentPadding * 2 + Design.Metrics.space8

        Column {
            id: content

            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: Design.Metrics.space4

            Text {
                text: qsTr("Quests")
                color: Design.Theme.accent
                font.family: Design.Typography.family
                font.pixelSize: Design.Typography.body
                font.weight: Design.Typography.bold
                font.letterSpacing: Design.Typography.trackingWide
            }

            Rectangle {
                width: content.width
                height: 1
                color: Design.Theme.borderSubtle
                opacity: 0.7
            }

            Repeater {
                model: questRoot.quest_rows()

                Column {
                    required property var modelData

                    width: content.width
                    spacing: Design.Metrics.space2

                    Text {
                        width: parent.width
                        text: (modelData.done ? "✓ " : (modelData.optional ? "◇ " : "◆ ")) + modelData.title
                        wrapMode: Text.WordWrap
                        color: modelData.done ? Design.Theme.success : Design.Theme.textPrimary
                        opacity: modelData.optional && !modelData.done ? 0.78 : (modelData.done ? 0.88 : 1)
                        font.family: Design.Typography.family
                        font.pixelSize: Design.Typography.body
                    }

                    Rectangle {
                        visible: !modelData.done && modelData.fraction > 0.01
                        width: parent.width
                        height: Math.max(3, Design.A11y.scaled(4))
                        radius: height / 2
                        color: Design.Theme.backgroundDeep

                        Rectangle {
                            width: Math.round(parent.width * modelData.fraction)
                            height: parent.height
                            radius: parent.radius
                            color: Design.Theme.accent
                        }
                    }
                }
            }

            Rectangle {
                width: content.width
                height: 1
                color: Design.Theme.borderSubtle
                opacity: 0.7
            }

            Text {
                readonly property int lost: questRoot.has_quests ? questRoot.mission.outposts_lost : 0
                readonly property int limit: questRoot.has_quests ? questRoot.mission.outposts_limit : 0
                readonly property bool critical: limit > 1 && lost >= limit - 1

                width: content.width
                topPadding: Design.Metrics.space2
                text: questRoot.has_quests ? qsTr("Strongholds lost to the dead: %1 of %2").arg(lost).arg(limit) : ""
                wrapMode: Text.WordWrap
                color: critical ? Design.Theme.danger : (lost > 0 ? Design.Theme.warning : Design.Theme.textSecondary)
                font.family: Design.Typography.family
                font.pixelSize: Design.Typography.body
                font.weight: critical ? Design.Typography.bold : Design.Typography.medium
            }
        }
    }
}
