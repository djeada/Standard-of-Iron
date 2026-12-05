import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import StandardOfIron.Design 1.0 as Design

// One thing one player said. Names and words are another player's, so both are
// shown as plain text.
RowLayout {
    id: root

    required property var line

    spacing: Design.Metrics.space8

    Label {
        Layout.alignment: Qt.AlignTop
        Layout.maximumWidth: Design.A11y.scaled(150)
        text: qsTr("%1:").arg(root.line.name || "")
        textFormat: Text.PlainText
        elide: Text.ElideRight
        color: root.line.local ? Design.Theme.accent : Design.Theme.focus
        font.family: Design.Typography.family
        font.pixelSize: Design.Typography.label
        font.bold: true
    }

    Label {
        Layout.fillWidth: true
        text: root.line.text || ""
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        color: Design.Theme.textPrimary
        font.family: Design.Typography.family
        font.pixelSize: Design.Typography.label
    }
}
