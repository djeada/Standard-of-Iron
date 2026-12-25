import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// A small measure of a weapon: a groove, and how far it is filled.
Item {
    id: meter

    property real value: 0
    property color fillColor: Design.Theme.danger

    implicitHeight: Math.max(6, Design.Metrics.space8)

    Design.IronPlate {
        anchors.fill: parent
        fill: Design.Theme.backgroundDeep
        recessed: true
        grain: 0
        chamfer: 0
    }

    Rectangle {
        x: 2
        y: 2
        width: (parent.width - 4) * Math.max(0, Math.min(1, meter.value))
        height: parent.height - 4

        gradient: Gradient {
            GradientStop {
                position: 0
                color: Design.Theme.sheenTop(meter.fillColor)
            }

            GradientStop {
                position: 1
                color: Design.Theme.sheenBottom(meter.fillColor)
            }
        }

        Behavior on width  {
            NumberAnimation {
                duration: Design.Motion.fast
                easing.type: Design.Motion.standardEasing
            }
        }
    }
}
