import QtQuick 2.15
import QtQuick.Controls 2.15
import ".." as Design

CheckBox {
    id: control

    property string description: ""
    property string accessibleName: text

    property bool blocked: false
    readonly property bool interactive: enabled && !blocked
    readonly property bool showFocusRing: visualFocus || (Design.A11y.alwaysShowFocus && activeFocus)

    implicitHeight: Math.max(Design.Metrics.controlHeight, Design.Metrics.minTouchTarget)
    hoverEnabled: true
    spacing: Design.Metrics.space8
    Accessible.name: accessibleName
    Accessible.description: description

    Connections {
        function onToggled() {
            Design.UiSound.toggle();
        }

        function onHoveredChanged() {
            if (control.hovered && control.interactive)
                Design.UiSound.hover();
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

    indicator: Design.IronPlate {
        x: control.mirrored ? control.width - width - control.rightPadding : control.leftPadding
        y: (control.height - height) / 2
        implicitWidth: Design.Metrics.iconSmall
        implicitHeight: Design.Metrics.iconSmall
        recessed: true
        grain: 0
        chamfer: 2
        fill: control.hovered && control.interactive ? Design.Theme.panelLeather : Design.Theme.backgroundDeep
        edge: control.showFocusRing ? Design.Theme.focus : Design.Theme.textDisabled
        edgeWidth: control.showFocusRing ? Design.Metrics.borderFocus : Design.Metrics.borderThin

        Text {
            anchors.centerIn: parent
            opacity: control.checked ? 1 : 0
            scale: control.checked ? 1 : 0.4
            text: "✓"
            color: control.interactive ? Design.Theme.accent : Design.Theme.textDisabled
            font.family: Design.Typography.family
            font.pixelSize: Design.Typography.caption
            font.weight: Design.Typography.bold

            Behavior on opacity  {
                NumberAnimation {
                    duration: Design.Motion.fast
                }
            }

            Behavior on scale  {
                NumberAnimation {
                    duration: Design.Motion.fast
                    easing.type: Design.Motion.emphasizedEasing
                }
            }
        }
    }

    contentItem: Text {
        leftPadding: control.indicator && !control.mirrored ? control.indicator.width + control.spacing : 0
        rightPadding: control.indicator && control.mirrored ? control.indicator.width + control.spacing : 0
        horizontalAlignment: control.mirrored ? Text.AlignRight : Text.AlignLeft
        text: control.text
        color: control.interactive ? Design.Theme.textPrimary : Design.Theme.textDisabled
        font.family: Design.Typography.family
        font.pixelSize: Design.Typography.label
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
}
