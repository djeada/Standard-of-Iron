import QtQuick 2.15
import ".." as Design

// A short word stamped into the plate (a count, a side, a state): lettered in
// its tone inside a shallow recess, never an outlined pill.
Item {
    id: root

    property alias text: label.text
    property alias pixelSize: label.font.pixelSize
    property color tone: Design.Theme.accent
    readonly property bool paper: Design.Theme.on_paper(parent)

    implicitWidth: label.implicitWidth + (paper ? 0 : Design.Metrics.space16)
    implicitHeight: label.implicitHeight + Design.Metrics.space4 + 2

    Design.IronPlate {
        anchors.fill: parent
        visible: !root.paper
        fill: Qt.darker(Design.Theme.panelIron, 1.4)
        recessed: true
        outlined: false
        grain: 0
        chamfer: Design.Metrics.chamferSmall
    }

    Text {
        id: label
        textFormat: Text.PlainText
        anchors.centerIn: parent
        color: root.paper ? Design.Theme.written(root, root.tone) : Design.Theme.highContrast ? root.tone : Qt.lighter(root.tone, 1.12)
        font.family: Design.Typography.family
        font.pixelSize: Design.Typography.caption
        font.weight: Design.Typography.bold
    }
}
