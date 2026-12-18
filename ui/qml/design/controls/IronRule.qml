import QtQuick 2.15
import ".." as Design

// A groove cut across the plate: a dark line with the light catching its lower
// lip. It underlines a heading the way a mason rules a line on stone, and it
// fades out before the far edge so it never boxes in what follows.
Item {
    id: root

    property bool strong: true

    implicitWidth: 120
    implicitHeight: 2
    Accessible.ignored: true

    readonly property real reach: root.strong ? 1 : 0.7

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 1
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop {
                position: Design.Icons.mirrored ? 1 : 0
                color: Design.Theme.highContrast ? Design.Theme.borderStrong : Qt.rgba(0, 0, 0, 0.75)
            }
            GradientStop {
                position: Design.Icons.mirrored ? 1 - root.reach : root.reach
                color: Design.Theme.highContrast ? Design.Theme.borderStrong : Qt.rgba(0, 0, 0, 0.6)
            }
            GradientStop {
                position: Design.Icons.mirrored ? 0 : 1
                color: Design.Theme.highContrast ? Design.Theme.borderStrong : "transparent"
            }
        }
    }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 1
        visible: !Design.Theme.highContrast
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop {
                position: Design.Icons.mirrored ? 1 : 0
                color: Qt.rgba(1, 0.93, 0.8, 0.14)
            }
            GradientStop {
                position: Design.Icons.mirrored ? 1 - root.reach : root.reach
                color: Qt.rgba(1, 0.93, 0.8, 0.08)
            }
            GradientStop {
                position: Design.Icons.mirrored ? 0 : 1
                color: "transparent"
            }
        }
    }
}
