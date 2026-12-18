import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// The command console: one iron plate across the foot of the screen. Its free
// upper corner is cut off rather than rounded, it casts a short shadow up onto
// the field, and the zones on it are parted by grooves cut into the iron.
Item {
    id: plate

    property bool reachesRightEdge: false
    property var dividers: []

    readonly property int shadowReach: Design.A11y.scaled(22)

    Accessible.ignored: true

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: body.top
        height: plate.shadowReach
        gradient: Gradient {
            GradientStop {
                position: 0.0
                color: "transparent"
            }
            GradientStop {
                position: 1.0
                color: Qt.alpha(Design.Theme.backgroundDeep, 0.4)
            }
        }
    }

    Design.IronPlate {
        id: body

        anchors.fill: parent
        fill: Design.Theme.panelIron
        fillOpacity: 0.97
        chamfer: [0, plate.reachesRightEdge ? 0 : Design.Metrics.chamferLarge * 2, 0, 0]
        rivets: false
    }

    Repeater {
        model: plate.dividers

        delegate: Design.IronDivider {
            required property var modelData

            vertical: true
            x: Math.round(modelData) - 1
            y: Design.Metrics.space12
            height: body.height - Design.Metrics.space16 * 2
        }
    }
}
