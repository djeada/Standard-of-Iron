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

    indicator: Rectangle {
        x: control.mirrored ? control.width - width - control.rightPadding : control.leftPadding
        y: (control.height - height) / 2
        implicitWidth: Design.Metrics.iconSmall
        implicitHeight: Design.Metrics.iconSmall
        radius: Design.Metrics.radiusSmall
        color: control.checked ? Design.Theme.accent : Design.Theme.panelIron
        border.width: control.showFocusRing ? Design.Metrics.borderFocus : Design.Metrics.borderThin
        border.color: !control.interactive ? Design.Theme.borderSubtle : control.showFocusRing ? Design.Theme.focus : control.hovered ? Design.Theme.accent : Design.Theme.borderStrong

        Text {
            anchors.centerIn: parent
            opacity: control.checked ? 1 : 0
            scale: control.checked ? 1 : 0.4
            text: "✓"
            color: Design.Theme.backgroundDeep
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

        Behavior on border.color  {
            ColorAnimation {
                duration: Design.Motion.fast
            }
        }

        Behavior on color  {
            ColorAnimation {
                duration: Design.Motion.fast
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
