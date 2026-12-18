import QtQuick 2.15
import ".." as Design

// Screen content shares a baseline and gutters. The backdrop handles contrast
// across the full window, including the space between the columns.
Design.IronPanel {
    id: root

    property int framePadding: Design.Metrics.space24 + Design.Metrics.space8
    default property alias frameContent: body.data

    plated: false
    contentPadding: 0

    Item {
        id: body

        anchors.fill: parent
        anchors.margins: root.framePadding
        z: 3
    }
}
