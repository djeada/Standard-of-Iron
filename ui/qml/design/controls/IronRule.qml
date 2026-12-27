import QtQuick 2.15
import ".." as Design


// The line under a heading: the reed runs dry towards its end.
Item {
    id: root

    property bool strong: true
    readonly property real reach: root.strong ? 0.8 : 0.5

    implicitWidth: 120
    implicitHeight: 1
    Accessible.ignored: true

    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop {
                position: Design.Icons.mirrored ? 1 : 0
                color: Design.Theme.line
            }
            GradientStop {
                position: Design.Icons.mirrored ? 1 - root.reach : root.reach
                color: Design.Theme.line
            }
            GradientStop {
                position: Design.Icons.mirrored ? 0 : 1
                color: Design.Theme.highContrast ? Design.Theme.line : "transparent"
            }
        }
    }
}
