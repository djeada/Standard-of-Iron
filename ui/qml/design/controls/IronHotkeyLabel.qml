import QtQuick 2.15
import ".." as Design

// The key that gives an order, stamped into the plate beside it: a small
// recess with the letter in gold, rather than a boxed badge.
Item {
    id: root

    property alias text: label.text
    property alias pixelSize: label.font.pixelSize
    // On parchment the key is drawn in ink, over the open field in limewash.
    property bool paper: Design.Theme.on_paper(parent)
    property bool lime: false

    implicitWidth: Math.max(label.implicitWidth + Design.Metrics.space8, label.implicitHeight + Design.Metrics.space2)
    implicitHeight: label.implicitHeight + Design.Metrics.space2

    Rectangle {
        anchors.fill: parent
        visible: root.paper || root.lime
        color: "transparent"
        border.color: root.lime ? Design.Theme.limewash : Design.Theme.inkMuted
        border.width: root.lime ? 2 : 1
    }

    Design.IronPlate {
        anchors.fill: parent
        visible: !root.paper && !root.lime
        fill: Qt.darker(Design.Theme.panelIron, 1.45)
        recessed: true
        outlined: false
        grain: 0
        chamfer: 2
    }

    Text {
        id: label
        anchors.centerIn: parent
        color: root.lime ? Design.Theme.limewash : root.paper ? Design.Theme.ink : root.enabled ? Design.Theme.accent : Design.Theme.textDisabled
        font.family: Design.Typography.family
        font.weight: Design.Typography.bold
        font.pixelSize: Design.Typography.eyebrow
        style: root.lime ? Text.Outline : Text.Normal
        styleColor: Design.Theme.limewashEdge
    }
}
