import QtQuick 2.15
import QtQuick.Controls 2.15
import ".." as Design

ScrollBar {
    id: control

    readonly property int thickness: Design.Metrics.scrollBarThickness
    readonly property bool overflowing: control.size > 0 && control.size < 1
    readonly property bool lit: control.overflowing && (control.active || control.pressed || control.hovered)

    implicitWidth: control.thickness
    implicitHeight: control.thickness
    minimumSize: 0.15
    // Keep the full drag target while the visible track stays fine.
    horizontalPadding: orientation === Qt.Vertical ? Math.floor(thickness * 0.28) : 0
    verticalPadding: orientation === Qt.Horizontal ? Math.floor(thickness * 0.28) : 0
    visible: control.overflowing
    policy: control.overflowing ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff

    contentItem: Rectangle {
        implicitWidth: control.thickness
        implicitHeight: control.thickness
        color: (control.pressed || control.hovered) ? Design.Theme.accent : Qt.lighter(Design.Theme.borderStrong, 1.35)
        opacity: control.lit ? 1 : 0.76

        Behavior on opacity  {
            NumberAnimation {
                duration: Design.Motion.fast
            }
        }

        Behavior on color  {
            ColorAnimation {
                duration: Design.Motion.fast
            }
        }
    }

    background: Rectangle {
        color: Design.Theme.backgroundDeep
        opacity: control.lit ? 0.85 : 0.6
    }
}
