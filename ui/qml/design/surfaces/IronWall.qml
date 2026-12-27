import QtQuick 2.15
import ".." as Design

// A piece of limewashed wall in the light of the evening. On three sides the plaster wears
// away into what is painted behind it; the fourth is the edge of the screen it stands on.
Item {
    id: root

    // How far the worn edge reaches out of the place that is written on.
    readonly property int wear: Design.Metrics.space24 * 3

    Accessible.ignored: true

    Rectangle {
        anchors.fill: parent
        visible: Design.Theme.highContrast
        color: Design.Theme.parchment
        border.color: Design.Theme.ink
    }

    BorderImage {
        // A small piece of wall has small chips in its edge.
        readonly property real grain: Math.max(0.3, Math.min(1, root.width / 700, root.height / 420))

        x: -root.wear * grain
        y: -root.wear * grain
        width: root.width / grain + 2 * root.wear
        height: root.height / grain + root.wear
        scale: grain
        transformOrigin: Item.TopLeft
        visible: !Design.Theme.highContrast
        source: "qrc:/assets/ui/wall_piece.png"
        border.left: 150
        border.right: 150
        border.top: 150
        border.bottom: 2
    }
}
