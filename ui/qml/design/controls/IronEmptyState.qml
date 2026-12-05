import QtQuick 2.15
import ".." as Design

// What a list or a pane says when it has nothing to show: a seal, and one
// plain sentence about how it fills up. Centre it in the space it stands for.
Column {
    id: root

    property string glyph: Design.Icons.briefing
    property string text: ""

    spacing: Design.Metrics.space12
    Accessible.role: Accessible.StaticText
    Accessible.name: root.text

    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        width: Design.Metrics.commandButtonSize + Design.Metrics.space8
        height: width
        radius: width / 2
        color: Design.Theme.backgroundDeep
        border.width: Design.Metrics.borderThin
        border.color: Design.Theme.borderStrong

        Rectangle {
            anchors.fill: parent
            anchors.margins: Design.Metrics.space4
            radius: width / 2
            color: "transparent"
            border.width: Design.Metrics.borderThin
            border.color: Design.Theme.borderSubtle
        }

        Text {
            anchors.centerIn: parent
            text: root.glyph
            color: Design.Theme.accent
            font.family: Design.Typography.family
            font.pixelSize: Design.Typography.glyphSmall
            Accessible.ignored: true
        }
    }

    Text {
        objectName: "emptyStateText"
        width: parent.width
        text: root.text
        color: Design.Theme.textSecondary
        font.family: Design.Typography.family
        font.pixelSize: Design.Typography.body
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        Accessible.ignored: true
    }
}
