import QtQuick 2.15
import ".." as Design


// A whole page is written on a limewashed wall, as notices were in the towns of the time.
// The wall rises from the foot of the screen, behind the page and past its lower edge.
Design.IronPanel {
    id: root

    property int framePadding: Design.Metrics.space24 + Design.Metrics.space8
    default property alias frameContent: body.data

    plated: false
    contentPadding: 0

    Design.IronWall {
        z: 1
        width: root.width
        height: root.parent ? root.parent.height - root.y : root.height
    }

    Item {
        id: body

        anchors.fill: parent
        anchors.margins: root.framePadding
        z: 3
    }
}
