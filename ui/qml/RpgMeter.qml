import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// A gauge of the commander's own: a groove cut into the plate and filled, with
// a trailing ghost for what was just lost and notches to read it by. `alarm`
// (0..1) lights the groove's rim when the thing it measures has run out.
Item {
    id: meter

    property real value: 0.0
    property real ghostValue: -1.0
    property color fillColor: Design.Theme.danger
    property real alarm: 0.0
    property int segments: 0
    property bool crest: true
    property bool starved: false
    property int fillDuration: Design.Motion.fast
    property int ghostDuration: Design.Motion.reducedMotion ? 0 : 520

    readonly property real clampedValue: Math.max(0.0, Math.min(1.0, value))
    readonly property real clampedGhost: Math.max(clampedValue, Math.min(1.0, ghostValue))

    implicitHeight: Math.max(6, Design.Metrics.space8)

    Design.IronPlate {
        anchors.fill: parent
        fill: Design.Theme.backgroundDeep
        recessed: true
        grain: 0
        chamfer: 0
    }

    Item {
        id: channel

        anchors.fill: parent
        anchors.margins: 2
        clip: true

        Rectangle {
            visible: meter.ghostValue >= 0.0 && width > 1
            width: channel.width * meter.clampedGhost
            height: channel.height
            color: Qt.alpha(meter.fillColor, 0.3)

            Behavior on width  {
                NumberAnimation {
                    duration: meter.ghostDuration
                    easing.type: Design.Motion.exitEasing
                }
            }
        }

        Rectangle {
            width: channel.width * meter.clampedValue
            height: channel.height
            opacity: meter.starved ? 0.55 : 1.0

            gradient: Gradient {
                GradientStop {
                    position: 0
                    color: meter.crest ? Qt.lighter(meter.fillColor, 1.28) : Design.Theme.sheenTop(meter.fillColor)
                }

                GradientStop {
                    position: 1
                    color: Design.Theme.sheenBottom(meter.fillColor)
                }
            }

            Behavior on width  {
                NumberAnimation {
                    duration: meter.fillDuration
                    easing.type: Design.Motion.standardEasing
                }
            }
        }

        Repeater {
            model: Math.max(0, meter.segments - 1)

            delegate: Rectangle {
                required property int index

                x: Math.round(channel.width * (index + 1) / meter.segments)
                width: 2
                height: channel.height
                color: Qt.rgba(0, 0, 0, 0.62)
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        visible: opacity > 0
        opacity: meter.alarm
        color: "transparent"
        border.width: Design.Metrics.borderFocus
        border.color: Design.Theme.danger
    }
}
