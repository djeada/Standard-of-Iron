import QtQuick 2.15
import ".." as Design

// Points the player at one control. Four corner brackets close in round it, the
// way a surveyor marks a plot: they frame the thing without redrawing its edge.
Item {
    id: root

    property bool active: false
    property color tone: Design.Theme.focus
    property real inset: -Design.Metrics.space4
    property Item target: root.parent

    readonly property bool animating: root.active && !Design.A11y.reducedMotion
    readonly property real arm: Math.max(Design.Metrics.space8, Math.min(width, height) * 0.26)
    readonly property real weight: Design.Metrics.borderFocus + 1
    // How far the brackets stand off, 0 closed up to 1 wide.
    property real reach: 0

    anchors.fill: root.target
    anchors.margins: root.inset - root.reach * Design.Metrics.space4
    visible: root.active
    z: 40

    Accessible.ignored: true

    SequentialAnimation on reach  {
        running: root.animating
        loops: Animation.Infinite

        NumberAnimation {
            from: 0
            to: 1
            duration: 900
            easing.type: Easing.InOutQuad
        }

        NumberAnimation {
            to: 0
            duration: 900
            easing.type: Easing.InOutQuad
        }
    }

    onAnimatingChanged: {
        if (!root.animating)
            root.reach = 0;
    }

    Repeater {
        model: 4

        delegate: Item {
            id: corner

            required property int index
            readonly property bool farSide: index % 2 === 1
            readonly property bool low: index > 1

            x: farSide ? root.width - root.arm : 0
            y: low ? root.height - root.arm : 0
            width: root.arm
            height: root.arm

            Rectangle {
                width: parent.width
                height: root.weight
                y: corner.low ? parent.height - height : 0
                color: root.tone
            }

            Rectangle {
                width: root.weight
                height: parent.height
                x: corner.farSide ? parent.width - width : 0
                color: root.tone
            }
        }
    }
}
