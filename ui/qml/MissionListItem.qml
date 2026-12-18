import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import "ui_audio.js" as UiAudio
import StandardOfIron.Core 1.0

Rectangle {
    id: root

    property var mission_data: null
    property bool is_selected: false
    signal clicked

    readonly property string mission_title: {
        if (!mission_data)
            return "";
        if (mission_data.title)
            return mission_data.title;
        if (mission_data.mission_id && typeof game !== "undefined" && game.setup.mission_definition) {
            var definition = game.setup.mission_definition(mission_data.mission_id);
            if (definition && definition.title)
                return definition.title;
        }
        return titleize(mission_data.mission_id);
    }

    function titleize(value) {
        if (!value)
            return "";
        var parts = value.split("_");
        for (var i = 0; i < parts.length; i++) {
            var part = parts[i];
            if (part.length === 0)
                continue;
            parts[i] = part.charAt(0).toUpperCase() + part.slice(1);
        }
        return parts.join(" ");
    }

    implicitHeight: Math.max(112, item_layout.implicitHeight + Theme.spacingMedium * 2)
    height: implicitHeight
    color: "transparent"
    opacity: (mission_data && mission_data.unlocked === false) ? 0.45 : 1
    clip: true

    Design.IronRowFace {
        anchors.fill: parent
        selected: is_selected
        hovered: mouse_area.containsMouse
    }

    MouseArea {
        id: mouse_area

        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onContainsMouseChanged: {
            if (containsMouse && typeof game !== "undefined")
                UiAudio.play_hover(game.audio_system);
        }
        onClicked: {
            if (typeof game !== "undefined")
                UiAudio.play_click(game.audio_system);
            root.clicked();
        }
    }

    RowLayout {
        id: item_layout

        anchors.fill: parent
        anchors.margins: Theme.spacingMedium
        spacing: Theme.spacingMedium

        // Missions are a sequence, so they keep their number: cut into the
        // plate in the inscription face, no seal around it.
        Label {
            Layout.preferredWidth: Design.A11y.scaled(36)
            Layout.alignment: Qt.AlignVCenter
            horizontalAlignment: Text.AlignHCenter
            text: mission_data ? Design.Numerals.ordinal(mission_data.order_index) : "?"
            color: mission_data && mission_data.completed ? Design.Theme.success : (is_selected ? Design.Theme.accent : Design.Theme.textSecondary)
            style: Text.Sunken
            styleColor: Qt.rgba(0, 0, 0, 0.7)
            font.family: Design.Typography.titleFamily
            font.capitalization: Font.AllUppercase
            font.hintingPreference: Design.Typography.titleHinting
            font.kerning: true
            font.pixelSize: Design.Typography.heading
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingTiny

            Label {
                objectName: "missionListTitle"
                text: root.mission_title
                color: is_selected ? Design.Theme.accent : Design.Theme.textPrimary
                font.pixelSize: Design.Typography.bodyLarge
                font.bold: true
                font.family: Design.Typography.displayFamily
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }

            Flow {
                id: heading_row

                Layout.fillWidth: true
                spacing: Theme.spacingSmall

                Design.IronBadge {
                    visible: mission_data && mission_data.completed
                    text: qsTr("✓ Archived")
                    tone: Design.Theme.success
                }

                CompletedDifficultyChip {
                    objectName: "missionCompletedDifficulty"
                    height: 20
                    icon_size: Design.Metrics.iconSmall - 2
                    difficulty_id: mission_data && mission_data.completed && mission_data.completed_difficulty ? mission_data.completed_difficulty : ""
                }

                Design.IronBadge {
                    visible: mission_data && mission_data.unlocked === false
                    text: Design.Icons.locked + " " + qsTr("Sealed")
                    tone: Design.Theme.textDisabled
                }

                Design.IronBadge {
                    visible: mission_data && mission_data.unlocked && !mission_data.completed
                    text: qsTr("Open Order")
                    tone: Design.Theme.accent
                }
            }

            Label {
                id: mission_intro_label

                text: mission_data && mission_data.intro_text ? mission_data.intro_text : ""
                color: Design.Theme.textSecondary
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
                Layout.fillWidth: true
                font.pixelSize: Design.Typography.body
                font.italic: true
            }

            RowLayout {
                spacing: Theme.spacingTiny
                visible: !!mission_data && ScenarioChallenge.has_rating(mission_data.difficulty_modifier)

                Label {
                    objectName: "missionChallengeLabel"
                    text: qsTr("Challenge:")
                    color: Design.Theme.textDisabled
                    font.pixelSize: Design.Typography.label
                }

                Repeater {

                    model: ScenarioChallenge.maxRating

                    delegate: Text {
                        required property int index

                        readonly property int filled: ScenarioChallenge.rating(mission_data ? mission_data.difficulty_modifier : 0)

                        text: index < filled ? "★" : "☆"
                        color: index < filled ? Design.Theme.warning : Design.Theme.textDisabled
                        font.pixelSize: Design.Typography.label
                    }
                }
            }
        }
    }
}
