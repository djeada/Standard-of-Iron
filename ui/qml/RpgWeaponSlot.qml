import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// A place on the wall for a weapon: a nail while it is empty, and under the weapon that
// hangs there a line in the colour of its grade.
Item {
    required property var scaled
    property bool filled: false
    property bool selected: false
    property bool hovered: false
    property color grade: "transparent"
    // Where the weapon hangs, across the place.
    property real nail: width / 2

    anchors.fill: parent

    Rectangle {
        visible: !parent.filled
        x: parent.nail - width / 2
        anchors.verticalCenter: parent.verticalCenter
        width: scaled(7)
        height: width
        radius: width / 2
        color: Design.Theme.inkFaint
        opacity: 0.7
    }

    Design.IronRowFace {
        anchors.fill: parent
        selected: parent.selected
        hovered: parent.hovered && parent.filled
    }

    Rectangle {
        visible: parent.filled
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        width: parent.width * 0.5
        height: scaled(2)
        color: parent.grade
    }
}
