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

    // A small key set into another surface (a map, a rail): sized to its word.
    property bool compact: false

    // A lit choice stays picked when the pointer leaves the group.
    property bool lit: false
    // A choice is a word in ink. The first choice, and one that is in force, stands on a
    // stroke of the red brush.
    readonly property bool painted: interactive && primary || lit || checked

    implicitHeight: compact ? Math.round(Design.Metrics.controlHeight * 0.78) : Design.Metrics.controlHeight
    implicitWidth: compact ? contentItem.implicitWidth + Design.Metrics.space12 * 2 : Math.max(112, contentItem.implicitWidth + Design.Metrics.space24 * 2)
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
        color: control.painted ? Design.Theme.limewash : !control.interactive ? Design.Theme.inkFaint : control.destructive || control.hovered || control.down ? Design.Theme.rubric : Design.Theme.ink
        font.family: Design.Typography.displayFamily
        font.letterSpacing: Design.Typography.trackingNormal
        font.pixelSize: Design.Typography.label
        font.weight: Design.Typography.bold
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    background: Item {
        implicitHeight: Design.Metrics.controlHeight

        Design.IronStroke {
            anchors.fill: parent
            visible: control.painted
            color: control.down ? Qt.darker(Design.Theme.pigment, 1.27) : control.hovered ? Qt.lighter(Design.Theme.pigment, 1.18) : Design.Theme.pigment
        }

        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            y: Math.round((parent.height + Design.Typography.label) / 2 + Design.Metrics.space2)
            width: Math.min(parent.width, control.contentItem.contentWidth)
            height: control.hovered ? 2 : 1
            visible: !control.painted && control.interactive && (!control.flat || control.hovered)
            color: control.contentItem.color
            opacity: control.hovered ? 1 : 0.5
        }

        Rectangle {
            anchors.fill: parent
            visible: control.showFocusRing
            color: "transparent"
            border.width: Design.Metrics.borderFocus
            border.color: Design.Theme.focus
        }
    }
}
