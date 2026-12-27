import QtQuick 2.15
import ".." as Design

// The key that gives an order, stamped into the plate beside it: a small
// recess with the letter in gold, rather than a boxed badge.
Item {
    id: root

    property alias text: label.text
    property alias pixelSize: label.font.pixelSize
    // On parchment the key is drawn in ink, over the open field in limewash.
    property bool lime: false

    implicitWidth: Math.max(label.implicitWidth + Design.Metrics.space8, label.implicitHeight + Design.Metrics.space2)
    implicitHeight: label.implicitHeight + Design.Metrics.space2

    Rectangle {
        anchors.fill: parent
        color: "transparent"
        border.color: root.lime ? Design.Theme.limewash : Design.Theme.inkMuted
        border.width: root.lime ? 2 : 1
    }



    Text {
        id: label
        anchors.centerIn: parent
        color: root.lime ? Design.Theme.limewash : Design.Theme.ink
        font.family: Design.Typography.family
        font.weight: Design.Typography.bold
        font.pixelSize: Design.Typography.eyebrow
        style: root.lime ? Text.Outline : Text.Normal
        styleColor: Design.Theme.limewashEdge
    }
}
