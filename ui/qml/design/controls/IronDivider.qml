import QtQuick 2.15
import ".." as Design

// A cut line between two things on the same plate: dark, with a lit lip.
Item {
    id: root

    property bool vertical: false
    readonly property bool paper: Design.Theme.on_paper(parent)

    implicitWidth: vertical ? 2 : 80
    implicitHeight: vertical ? 24 : 2
    Accessible.ignored: true

    Rectangle {
        width: root.vertical ? 1 : root.width
        height: root.vertical ? root.height : 1
        color: root.paper ? Qt.alpha(Design.Theme.ink, 0.4) : Design.Theme.highContrast ? Design.Theme.borderSubtle : Qt.rgba(0, 0, 0, 0.62)
    }

    Rectangle {
        x: root.vertical ? 1 : 0
        y: root.vertical ? 0 : 1
        width: root.vertical ? 1 : root.width
        height: root.vertical ? root.height : 1
        visible: !Design.Theme.highContrast && !root.paper
        color: Qt.rgba(1, 0.93, 0.8, 0.09)
    }
}
