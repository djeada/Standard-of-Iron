import QtQuick 2.15
import QtQuick.Controls 2.15
import ".." as Design

ProgressBar {
    id: control

    property color fillColor: Design.Theme.rubric

    // What the bar is counting, lettered over it when it is tall enough.
    property string label: ""

    property bool animateChanges: true
    property real animatedPosition: control.position

    implicitHeight: control.label.length > 0 ? Design.Typography.caption + Design.Metrics.space8 : Math.max(8, Design.Metrics.space8)

    Behavior on animatedPosition  {
        enabled: control.animateChanges

        NumberAnimation {
            duration: Design.Motion.fast
            easing.type: Design.Motion.standardEasing
        }
    }

    background: Rectangle {
        color: Design.Theme.washLit
    }

    contentItem: Item {
        Rectangle {
            width: control.animatedPosition * parent.width
            x: control.mirrored ? parent.width - width : 0
            height: parent.height
            visible: width > 0

            color: control.fillColor
        }

        Text {
            anchors.centerIn: parent
            visible: control.label.length > 0
            text: control.label
            color: Design.Theme.limewash
            font.family: Design.Typography.family
            font.pixelSize: Design.Typography.caption
            font.weight: Design.Typography.bold
            style: Text.Outline
            styleColor: Design.Theme.limewashEdge
        }
    }
}
