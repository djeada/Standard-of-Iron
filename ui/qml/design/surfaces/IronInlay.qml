import QtQuick 2.15
import ".." as Design

// The well a frame's content sits in. The frame's rim is the plate the parent
// draws; this cuts the inside of it away, so the rim stands proud of the page
// and the page lies a step below it, lit from above like a recess in metal.
Item {
    id: root

    property int rimWidth: Design.Metrics.space12
    property color wellColor: Qt.darker(Design.Theme.panelIron, 1.18)

    Design.IronPlate {
        anchors.fill: parent
        anchors.margins: root.rimWidth
        fill: root.wellColor
        recessed: true
        outlined: false
        chamfer: Math.max(Design.Metrics.chamferSmall, Design.Metrics.chamferLarge - root.rimWidth / 2)
    }
}
