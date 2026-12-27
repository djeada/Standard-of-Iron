import QtQuick 2.15
import ".." as Design


// What lies under a row of a list: nothing, a wash of ink under the pointer, a stroke of
// red on the one that is picked. The words on it stay as they are written.
Item {
    id: root

    property bool selected: false
    property bool hovered: false
    property bool pressed: false
    property bool focusRing: false

    Design.IronStroke {
        anchors.fill: parent
        visible: root.selected || root.hovered || root.pressed
        taper: true
        color: root.pressed && !root.selected ? Qt.alpha(Design.Theme.ink, 0.26) : Design.Theme.rowColor(root.selected, root.hovered)
    }

    Rectangle {
        anchors.fill: parent
        visible: root.focusRing
        color: "transparent"
        border.width: Design.Metrics.borderFocus
        border.color: Design.Theme.focus
    }
}
