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

    // On parchment a choice is a word in ink; only the first choice keeps its stroke of red.
    property bool paper: Design.Theme.on_paper(parent)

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
        opacity: control.paper && !control.interactive ? 0.6 : 1
        color: control.paper && !control.primary ? (!control.interactive ? Design.Theme.inkMuted : control.hovered || control.destructive ? Design.Theme.rubric : Design.Theme.ink) : !control.interactive ? Design.Theme.textDisabled : control.destructive && !Design.Theme.highContrast ? Qt.lighter(Design.Theme.danger, 1.8) : control.primary ? Design.Theme.textPrimary : (control.hovered || control.lit) ? Design.Theme.accent : Design.Theme.textPrimary
        font.family: Design.Typography.displayFamily
        font.letterSpacing: Design.Typography.trackingNormal
        font.underline: control.paper && !control.primary && control.interactive
        style: control.interactive && !Design.Theme.highContrast && (!control.paper || control.primary) ? Text.Sunken : Text.Normal
        styleColor: Qt.rgba(0, 0, 0, 0.8)
        font.pixelSize: Design.Typography.label
        font.weight: Design.Typography.bold
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    // A lit choice stays picked when the pointer leaves the group.
    property bool lit: false

    background: Item {
        id: face

        readonly property bool chosen: control.lit || control.checked
        readonly property color restFill: control.primary ? Design.Theme.orderFill : control.destructive ? Qt.darker(Design.Theme.danger, 3.2) : face.chosen ? Design.Theme.rowSelectedFill : Qt.lighter(Design.Theme.panelIron, 1.23)
        readonly property color fill: !control.interactive ? Design.Theme.surfaceDisabled : control.down ? Qt.darker(face.restFill, 1.27) : control.hovered ? Qt.lighter(face.restFill, 1.18) : face.restFill

        implicitHeight: Design.Metrics.controlHeight

        Design.IronPlate {
            anchors.fill: parent
            visible: !control.paper && !control.primary && !face.chosen && (!control.flat || control.hovered || control.down)
            fill: face.fill
            chamfer: Design.Metrics.chamferSmall
            recessed: control.down
            bevel: control.interactive ? 0.56 : 0
        }

        Design.IronStroke {
            anchors.fill: parent
            visible: control.primary || face.chosen
            color: face.fill
            taper: !control.primary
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
