import QtQuick 2.15
import ".." as Design

Rectangle {
    id: root

    property alias text: label.text
    property color tone: Design.Theme.accent

    implicitWidth: label.implicitWidth + Design.Metrics.space16
    implicitHeight: label.implicitHeight + Design.Metrics.space4 + 2
    radius: height / 2
    color: Qt.rgba(tone.r, tone.g, tone.b, 0.16)
    border.width: Design.Metrics.borderThin
    border.color: Qt.rgba(tone.r, tone.g, tone.b, 0.65)
    Text {
        id: label
        anchors.centerIn: parent
        color: Design.Theme.highContrast ? root.tone : Qt.lighter(root.tone, 1.18)
        font.family: Design.Typography.family
        font.pixelSize: Design.Typography.caption
        font.weight: Design.Typography.bold
        font.letterSpacing: 0.4
    }
}
