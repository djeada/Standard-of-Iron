import QtQuick 2.15
import ".." as Design


// A piece of limewashed wall with worn edges on three sides; the fourth is the edge of
// the screen it stands on.
Item {
    Accessible.ignored: true

    Design.IronShadow {
        spread: Design.Metrics.space24
    }

    Rectangle {
        anchors.fill: parent
        visible: Design.Theme.highContrast
        color: Design.Theme.parchment
        border.color: Design.Theme.ink
    }

    BorderImage {
        anchors.fill: parent
        visible: !Design.Theme.highContrast
        source: "qrc:/assets/ui/wall_piece.png"
        border.left: 12
        border.right: 12
        border.top: 12
        border.bottom: 2
    }
}
