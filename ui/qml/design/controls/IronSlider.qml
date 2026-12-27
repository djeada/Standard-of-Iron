import QtQuick 2.15
import QtQuick.Controls 2.15
import ".." as Design

Slider {
    id: control

    property string accessibleName: ""

    property bool blocked: false
    readonly property bool interactive: enabled && !blocked

    readonly property bool showFocusRing: visualFocus || (Design.A11y.alwaysShowFocus && activeFocus)

    implicitHeight: Math.max(Design.Metrics.controlHeight, Design.Metrics.minTouchTarget)
    implicitWidth: Design.Metrics.space24 * 6
    hoverEnabled: true

    Accessible.name: accessibleName
    Accessible.description: Math.round(control.position * 100) + "%"

    Connections {
        function onPressedChanged() {
            if (control.pressed)
                Design.UiSound.toggle();
        }

        target: control
    }

    MouseArea {
        anchors.fill: parent
        enabled: control.blocked
        visible: enabled
        acceptedButtons: Qt.AllButtons
        cursorShape: Qt.ForbiddenCursor
        onPressed: Design.UiSound.warning()
    }

    // A line, painted red as far as it goes, and the brush that is pulled along it.
    background: Rectangle {
        x: control.leftPadding
        y: control.topPadding + control.availableHeight / 2 - height / 2
        width: control.availableWidth
        height: Design.Metrics.space2
        color: Design.Theme.line

        Rectangle {
            x: control.mirrored ? parent.width - width : 0
            anchors.verticalCenter: parent.verticalCenter
            width: control.position * parent.width
            height: Design.Metrics.space4
            color: control.interactive ? Design.Theme.pigment : Design.Theme.inkFaint
        }
    }

    handle: Rectangle {
        x: control.leftPadding + control.visualPosition * (control.availableWidth - width)
        y: control.topPadding + control.availableHeight / 2 - height / 2
        width: Math.round(Design.Metrics.iconSmall * 0.5)
        height: Design.Metrics.iconSmall
        color: !control.interactive ? Design.Theme.inkFaint : control.pressed || control.hovered ? Design.Theme.ink : Design.Theme.pigment
        border.width: control.showFocusRing ? Design.Metrics.borderFocus : 0
        border.color: Design.Theme.focus
    }
}
