import QtQuick 2.15
import ".." as Design

Item {
    id: root

    property real spread: Design.Metrics.space8
    property real lift: Design.Metrics.space4

    property real strength: 1

    anchors.fill: parent
    z: -1
    visible: !Design.Theme.highContrast && root.strength > 0

    Accessible.ignored: true

    Repeater {
        model: 4

        Rectangle {
            required property int index

            readonly property real grow: root.spread * (index + 1) / 4

            x: -grow
            y: -grow + root.lift
            width: root.width + grow * 2
            height: root.height + grow * 2
            radius: grow
            color: Design.Theme.night
            opacity: 0.14 * root.strength * (1 - index * 0.2)
        }
    }
}
