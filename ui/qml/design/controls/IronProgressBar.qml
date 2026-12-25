import QtQuick 2.15
import QtQuick.Controls 2.15
import ".." as Design

ProgressBar {
    id: control

    property bool paper: Design.Theme.on_paper(parent)
    property color fillColor: control.paper ? Design.Theme.rubric : Design.Theme.accent

    // What the bar is counting, lettered over the metal when the bar is tall enough to carry it.
    property string label: ""

    property real animatedPosition: control.visualPosition

    implicitHeight: control.label.length > 0 ? Design.Typography.caption + Design.Metrics.space8 : Math.max(8, Design.Metrics.space8)

    Behavior on animatedPosition  {
        NumberAnimation {
            duration: Design.Motion.fast
            easing.type: Design.Motion.standardEasing
        }
    }

    // A channel cut into the plate, filled like poured metal.
    background: Design.IronPlate {
        fill: control.paper ? Design.Theme.ink : Design.Theme.backgroundDeep
        fillOpacity: control.paper ? 0.22 : 1
        recessed: !control.paper
        bevel: control.paper ? 0 : 1
        grain: 0
        chamfer: 0
    }

    contentItem: Item {
        Rectangle {
            width: control.animatedPosition * parent.width
            height: parent.height
            visible: width > 0

            gradient: Gradient {
                GradientStop {
                    position: 0
                    color: Design.Theme.sheenTop(control.fillColor)
                }

                GradientStop {
                    position: 1
                    color: Design.Theme.sheenBottom(control.fillColor)
                }
            }
        }

        Text {
            anchors.centerIn: parent
            visible: control.label.length > 0
            text: control.label
            color: Design.Theme.textPrimary
            font.family: Design.Typography.family
            font.pixelSize: Design.Typography.caption
            font.weight: Design.Typography.bold
            style: Text.Outline
            styleColor: Design.Theme.backgroundDeep
        }
    }
}
