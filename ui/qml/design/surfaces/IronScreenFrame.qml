import QtQuick 2.15
import ".." as Design

// A whole page is written on a limewashed wall, as notices were in the towns of the time.
// The wall stands on the foot of the screen, so the page does too.
Design.IronPanel {
    id: root

    property int framePadding: Design.Metrics.space24 + Design.Metrics.space8
    default property alias frameContent: body.data

    anchors.horizontalCenter: parent ? parent.horizontalCenter : undefined
    anchors.bottom: parent ? parent.bottom : undefined
    plated: false
    contentPadding: 0

    Design.IronWall {
        anchors.fill: parent
        z: 1
    }

    Item {
        id: body

        anchors.fill: parent
        anchors.margins: root.framePadding
        z: 3
    }
}
