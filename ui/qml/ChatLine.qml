import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import StandardOfIron.Design 1.0 as Design

// One thing one player said. Names and words are another player's, so both are
// shown as plain text.
RowLayout {
    id: root

    required property var line
    // Cut to one line with an ellipsis instead of wrapping.
    property bool single_line: false

    spacing: Design.Metrics.space8

    // The colour the speaker wears on the battlefield.
    Rectangle {
        objectName: "chatLineColor"
        Layout.alignment: Qt.AlignTop
        Layout.topMargin: Design.Metrics.space4
        implicitWidth: Design.Metrics.space8
        implicitHeight: Design.Metrics.space8
        visible: !!root.line.color_hex
        color: root.line.color_hex || "transparent"
        border.color: Design.Theme.written(root, Design.Theme.textSecondary)
    }

    Label {
        Layout.alignment: Qt.AlignTop
        Layout.maximumWidth: Design.A11y.scaled(150)
        text: qsTr("%1:").arg(root.line.name || "")
        textFormat: Text.PlainText
        elide: Text.ElideRight
        color: Design.Theme.written(root, root.line.local ? Design.Theme.accent : Design.Theme.textSecondary)
        font.family: Design.Typography.family
        font.pixelSize: Design.Typography.label
        font.bold: true
    }

    Label {
        objectName: "chatLineText"
        Layout.fillWidth: true
        text: root.line.text || ""
        textFormat: Text.PlainText
        wrapMode: root.single_line ? Text.NoWrap : Text.Wrap
        elide: root.single_line ? Text.ElideRight : Text.ElideNone
        color: Design.Theme.written(root, Design.Theme.textPrimary)
        font.family: Design.Typography.family
        font.pixelSize: Design.Typography.label
    }
}
