import QtQuick 2.15
import QtQuick.Controls 2.15
import ".." as Design

Button {
    id: control

    property string tone: "secondary"
    property string disabledReason: ""
    property string accessibleName: text

    property bool blocked: false
    readonly property bool interactive: enabled && !blocked

    property string uiSound: checkable ? "toggle" : "click"
    property bool hoverSound: true

    readonly property bool destructive: tone === "destructive"
    readonly property bool primary: tone === "primary"

    readonly property bool showFocusRing: visualFocus || (Design.A11y.alwaysShowFocus && activeFocus)

    implicitHeight: Design.Metrics.controlHeight
    implicitWidth: Math.max(112, contentItem.implicitWidth + Design.Metrics.space24 * 2)
    hoverEnabled: true

    focusPolicy: Qt.TabFocus
    Accessible.name: accessibleName
    Accessible.description: interactive ? ToolTip.text : disabledReason
    ToolTip.text: interactive ? "" : disabledReason
    ToolTip.visible: !interactive && hovered && disabledReason.length > 0
    ToolTip.delay: Design.Metrics.tooltipDelay

    Connections {
        function onClicked() {
            Design.UiSound.play(control.uiSound);
        }

        function onHoveredChanged() {
            if (control.hovered && control.interactive && control.hoverSound)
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

    contentItem: Text {
        text: control.text
        color: !control.interactive ? Design.Theme.textDisabled : control.destructive && !Design.Theme.highContrast ? Qt.lighter(Design.Theme.danger, 1.8) : Design.Theme.textPrimary
        font.family: control.primary ? Design.Typography.displayFamily : Design.Typography.family
        font.letterSpacing: control.primary ? Design.Typography.trackingTitle : Design.Typography.trackingNormal
        style: control.primary && control.interactive && !Design.Theme.highContrast ? Text.Raised : Text.Normal
        styleColor: Design.Theme.backgroundDeep
        font.pixelSize: Design.Typography.label
        font.weight: Design.Typography.medium
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    background: Rectangle {
        id: face

        readonly property color primaryFill: Qt.darker(Design.Theme.selection, Design.Theme.highContrast ? 2.4 : 1.48)
        readonly property bool decorated: control.primary && control.interactive && !Design.Theme.highContrast

        color: {
            if (!control.interactive)
                return Design.Theme.panelIron;
            if (control.primary) {
                if (control.down)
                    return Qt.darker(face.primaryFill, 1.35);
                return control.hovered ? Qt.lighter(face.primaryFill, 1.28) : face.primaryFill;
            }
            if (control.down)
                return Qt.darker(Design.Theme.panelLeather, 1.35);
            return control.hovered ? Design.Theme.panelLeather : Design.Theme.panelIron;
        }
        radius: Design.Metrics.radiusSmall
        border.width: control.showFocusRing ? Design.Metrics.borderFocus : Design.Metrics.borderThin
        border.color: !control.interactive ? Design.Theme.borderSubtle : control.showFocusRing ? Design.Theme.focus : control.destructive ? Design.Theme.danger : control.primary ? (control.hovered ? Design.Theme.focus : Design.Theme.accent) : (control.hovered ? Design.Theme.accent : Design.Theme.borderStrong)

        Behavior on color  {
            ColorAnimation {
                duration: Design.Motion.fast
            }
        }

        Behavior on border.color  {
            ColorAnimation {
                duration: Design.Motion.fast
            }
        }

        gradient: Gradient {
            GradientStop {
                position: 0
                color: control.down ? Design.Theme.sheenBottom(face.color) : Design.Theme.sheenTop(face.color)
            }

            GradientStop {
                position: 1
                color: control.down ? face.color : Design.Theme.sheenBottom(face.color)
            }
        }

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.leftMargin: face.radius + face.border.width
            anchors.rightMargin: face.radius + face.border.width
            anchors.topMargin: face.border.width
            height: Design.Metrics.borderThin
            color: Design.Theme.edgeHighlight
            visible: control.interactive && !control.down
        }

        Rectangle {
            anchors.fill: parent
            anchors.margins: Design.Metrics.space4
            visible: face.decorated
            color: "transparent"
            border.color: control.down ? Design.Theme.backgroundDeep : Design.Theme.focus
            opacity: control.hovered ? 0.7 : 0.36
        }

        // Leave both ends clear when the caption needs the full button width.
        Repeater {
            model: face.decorated && control.width >= control.contentItem.implicitWidth + Design.Metrics.space24 * 2 ? 2 : 0

            Rectangle {
                required property int index

                anchors.verticalCenter: parent.verticalCenter
                x: index === 0 ? Design.Metrics.space12 : parent.width - Design.Metrics.space12 - width
                width: Design.Metrics.space4
                height: width
                rotation: 45
                color: control.down ? Design.Theme.borderStrong : Design.Theme.focus
            }
        }

        Behavior on color  {
            ColorAnimation {
                duration: Design.Motion.fast
            }
        }

        Behavior on border.color  {
            ColorAnimation {
                duration: Design.Motion.fast
            }
        }
    }
}
