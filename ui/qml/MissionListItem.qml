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
    readonly property string mission_glyph_prefix: "✦ "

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
    radius: Design.Metrics.radiusMedium
    gradient: Gradient {
        GradientStop {
            position: 0
            color: is_selected ? Design.Theme.panelLeather : (mouse_area.containsMouse ? Design.Theme.panelLeather : Design.Theme.panelIron)
        }

        GradientStop {
            position: 1
            color: is_selected ? Design.Theme.panelIron : Design.Theme.backgroundRaised
        }
    }
    color: "transparent"
    border.color: is_selected ? Design.Theme.accent : (mouse_area.containsMouse ? Design.Theme.borderStrong : Design.Theme.borderSubtle)
    border.width: is_selected ? 1.5 : 1
    opacity: (mission_data && mission_data.unlocked === false) ? 0.45 : 1
    clip: true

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

        Rectangle {
            Layout.preferredWidth: 34
            Layout.preferredHeight: 34
            Layout.alignment: Qt.AlignVCenter
            radius: 17
            color: mission_data && mission_data.completed ? Qt.rgba(Design.Theme.success.r, Design.Theme.success.g, Design.Theme.success.b, 0.16) : (is_selected ? Qt.rgba(Design.Theme.accent.r, Design.Theme.accent.g, Design.Theme.accent.b, 0.2) : Design.Theme.backgroundDeep)
            border.color: mission_data && mission_data.completed ? Design.Theme.success : (is_selected ? Design.Theme.accent : Design.Theme.borderStrong)
            border.width: 1

            Label {
                anchors.centerIn: parent
                text: mission_data ? Design.Numerals.ordinal(mission_data.order_index) : "?"
                color: mission_data && mission_data.completed ? Design.Theme.success : (is_selected ? Design.Theme.focus : Design.Theme.textPrimary)
                font.family: Design.Typography.displayFamily
                font.pixelSize: Design.Typography.label
                font.bold: true
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingTiny

            Label {
                objectName: "missionListTitle"
                text: mission_glyph_prefix + root.mission_title
                color: Design.Theme.textPrimary
                font.pixelSize: Design.Typography.bodyLarge
                font.bold: true
                font.family: "serif"
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }

            Flow {
                id: heading_row

                Layout.fillWidth: true
                spacing: Theme.spacingSmall

                Rectangle {
                    visible: mission_data && mission_data.completed
                    width: archived_label.implicitWidth + 16
                    height: 20
                    radius: Design.Metrics.radiusSmall
                    color: Theme.successBg
                    border.color: Theme.successBr
                    border.width: 1

                    Label {
                        id: archived_label

                        anchors.centerIn: parent
                        text: qsTr("✓ Archived")
                        color: Design.Theme.success
                        font.pixelSize: Design.Typography.label
                        font.bold: true
                    }
                }

                CompletedDifficultyChip {
                    objectName: "missionCompletedDifficulty"
                    height: 20
                    icon_size: Design.Metrics.iconSmall - 2
                    difficulty_id: mission_data && mission_data.completed && mission_data.completed_difficulty ? mission_data.completed_difficulty : ""
                }

                Rectangle {
                    visible: mission_data && mission_data.unlocked === false
                    width: sealed_label.implicitWidth + 16
                    height: 20
                    radius: Design.Metrics.radiusSmall
                    color: Design.Theme.surfaceDisabled
                    border.color: Design.Theme.borderSubtle
                    border.width: 1

                    Label {
                        id: sealed_label

                        anchors.centerIn: parent
                        text: Design.Icons.locked + " " + qsTr("Sealed")
                        color: Design.Theme.textDisabled
                        font.pixelSize: Design.Typography.label
                    }
                }

                Rectangle {
                    visible: mission_data && mission_data.unlocked && !mission_data.completed
                    width: open_order_label.implicitWidth + 16
                    height: 20
                    radius: Design.Metrics.radiusSmall
                    color: Theme.infoBg
                    border.color: Theme.infoBr
                    border.width: 1

                    Label {
                        id: open_order_label

                        anchors.centerIn: parent
                        text: qsTr("Open Order")
                        color: Theme.infoText
                        font.pixelSize: Design.Typography.label
                        font.bold: true
                    }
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
                font.family: "serif"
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

        Text {
            id: advanceArrow

            text: "➤"
            font.pixelSize: Design.Typography.heading
            color: "#c29555"
            Layout.alignment: Qt.AlignVCenter

            transform: Scale {
                origin.x: advanceArrow.width / 2
                xScale: Design.Icons.mirrored ? -1 : 1
            }
        }
    }

    Behavior on color  {
        ColorAnimation {
            duration: Theme.animNormal
        }
    }

    Behavior on border.color  {
        ColorAnimation {
            duration: Theme.animNormal
        }
    }
}
