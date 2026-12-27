import QtQuick 2.15
import ".." as Design

// A place on the page. It has no ground of its own: a place to write in or to pick from
// stands on a line, as words do on a ruled page, and what the keyboard is on has an edge
// all round.
Rectangle {
    id: root

    property color edge: "transparent"
    property real edgeWidth: 0
    property bool ruled: false

    color: "transparent"
    border.width: ruled ? 0 : edgeWidth
    border.color: edge
    Accessible.ignored: true

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: root.edgeWidth
        visible: root.ruled
        color: root.edge
    }
}
