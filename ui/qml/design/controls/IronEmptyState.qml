import QtQuick 2.15
import ".." as Design

// What a list or a pane says when it has nothing to show: its sign, struck into
// the plate, and one plain sentence about how it fills up. Centre it in the
// space it stands for.
Column {
    id: root

    property string glyph: Design.Icons.briefing
    property string text: ""

    spacing: Design.Metrics.space8
    Accessible.role: Accessible.StaticText
    Accessible.name: root.text

    Text {
        anchors.horizontalCenter: parent.horizontalCenter
        text: root.glyph
        color: Design.Theme.inkFaint
        font.family: Design.Typography.family
        font.pixelSize: Design.Typography.glyph
        Accessible.ignored: true
    }

    Text {
        objectName: "emptyStateText"
        width: parent.width
        text: root.text
        color: Design.Theme.inkMuted
        font.family: Design.Typography.displayFamily
        font.italic: true
        font.pixelSize: Design.Typography.body
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        Accessible.ignored: true
    }
}
