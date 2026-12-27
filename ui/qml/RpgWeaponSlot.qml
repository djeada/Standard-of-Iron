import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// A slot for a weapon: the picked one is pressed in on leather, the rest are
// sockets, and the grade is a band of colour along the foot.
Item {
    required property var scaled
    property bool filled: false
    property bool selected: false
    property bool hovered: false
    property color grade: "transparent"

    anchors.fill: parent

    Design.IronWell {
        anchors.fill: parent
        visible: !parent.filled
        fillOpacity: 0.6
        chamfer: scaled(5)
    }

    Design.IronRowFace {
        anchors.fill: parent
        visible: parent.filled
        selected: parent.selected
        hovered: parent.hovered
    }

    Rectangle {
        visible: parent.filled
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: scaled(6)
        anchors.rightMargin: scaled(6)
        anchors.bottomMargin: 2
        height: scaled(parent.selected ? 4 : 3)
        color: parent.grade
    }
}
