import QtQuick 2.15
import ".." as Design

// The engraved brass frame every front-end screen and dialog sits in: one
// raised panel, one inlay, one margin. A screen sizes and places the frame and
// fills it; it does not draw its own.
Design.IronPanel {
    id: root

    property int framePadding: Design.Metrics.space24
    default property alias frameContent: body.data

    raised: true
    contentPadding: 0

    Design.IronInlay {
        anchors.fill: parent
        z: 2
    }

    Item {
        id: body

        anchors.fill: parent
        anchors.margins: root.framePadding
        z: 3
    }
}
