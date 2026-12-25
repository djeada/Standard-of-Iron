import QtQuick 2.15
import ".." as Design

// The list is a single surface. Paint only the row under consideration.
Item {
    id: root

    property bool selected: false
    property bool hovered: false
    property bool pressed: false
    property bool focusRing: false
    readonly property bool paper: Design.Theme.on_paper(parent)

    Rectangle {
        anchors.fill: parent
        visible: !root.paper && !root.selected && !root.hovered && !root.pressed
        color: Design.Theme.rowFill
    }

    Design.IronStroke {
        anchors.fill: parent
        visible: root.selected || root.hovered || root.pressed
        taper: true
        color: root.paper && !root.selected ? Qt.alpha(Design.Theme.ink, root.pressed ? 0.26 : 0.14) : root.pressed ? Qt.darker(Design.Theme.rowSelectedFill, 1.25) : Design.Theme.rowColor(root.selected, root.hovered)
    }

    Rectangle {
        anchors.fill: parent
        visible: root.focusRing
        color: "transparent"
        border.width: Design.Metrics.borderFocus
        border.color: Design.Theme.focus
    }
}
