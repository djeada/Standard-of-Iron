import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Window 2.15
import ".." as Design

AbstractButton {
    id: control

    property string actionId: ""
    property string label: text
    property string hotkey: ""

    property string vectorIcon: control.actionId
    property url iconSource: ""
    property string glyph: control.actionId ? Design.Icons.commandGlyph(control.actionId) : ""

    property bool active: false

    property bool mixed: false

    property bool placing: false

    property int eligibleCount: 0
    property int activeCount: 0

    property real cooldown: 0
    property string disabledReason: ""
    property string hint: ""

    property var details: []

    property string statusText: ""

    property bool blocked: false

    property bool spotlit: false
    readonly property bool interactive: enabled && !blocked

    property string shortLabel: ""
    property bool iconOnly: false

    property bool tile: false

    readonly property real minimumTightLabelWidth: Design.Metrics.space24 + Design.Metrics.space4
    readonly property real tightChromeWidth: Design.Metrics.iconMedium + Design.Metrics.space2
    readonly property bool compact: control.iconOnly || (availableWidth > 0 && availableWidth < tightChromeWidth + minimumTightLabelWidth)
    readonly property bool tightLabel: !control.compact && availableWidth > 0 && availableWidth < minimumShortWidth
    readonly property bool cornerHotkey: control.tightLabel && control.hotkey !== "" && availableWidth < tightChromeWidth + hotkeyWidth + Math.ceil(Math.max(tightLabelMetrics.width, tightLabelMetrics.advanceWidth))

    readonly property bool showsShortLabel: !control.iconOnly && control.shortLabel !== "" && availableWidth < minimumLabelledWidth
    readonly property string displayLabel: control.showsShortLabel ? control.shortLabel : control.label
    readonly property int labelWeight: control.highlighted ? Design.Typography.bold : Design.Typography.medium

    readonly property real labelChromeWidth: Design.Metrics.iconMedium + Design.Metrics.space8 + Design.Metrics.space8 + Design.Metrics.space4 + Design.Metrics.space4 + hotkeyWidth
    readonly property real minimumLabelledWidth: labelChromeWidth + Math.ceil(Math.max(labelMetrics.width, labelMetrics.advanceWidth))
    readonly property real minimumShortWidth: control.shortLabel !== "" ? labelChromeWidth + Math.ceil(Math.max(shortLabelMetrics.width, shortLabelMetrics.advanceWidth)) : minimumLabelledWidth
    readonly property real hotkeyWidth: control.hotkey !== "" ? hotkeyLabel.implicitWidth + Design.Metrics.space4 : 0

    TextMetrics {
        id: labelMetrics

        font.family: Design.Typography.family
        font.pixelSize: Design.Typography.label
        font.weight: control.labelWeight
        text: control.label
    }

    TextMetrics {
        id: shortLabelMetrics

        font.family: Design.Typography.family
        font.pixelSize: Design.Typography.label
        font.weight: control.labelWeight
        text: control.shortLabel
    }

    TextMetrics {
        id: tightLabelMetrics

        font.family: Design.Typography.family
        font.pixelSize: Design.Typography.caption
        font.weight: control.labelWeight
        text: control.displayLabel
    }

    readonly property bool highlighted: active || placing
    readonly property bool showFocusRing: visualFocus || (Design.A11y.alwaysShowFocus && activeFocus)
    readonly property color stateColor: !interactive ? Design.Theme.textDisabled : placing ? Design.Theme.warning : active ? Design.Theme.accent : mixed ? Design.Theme.textSecondary : Design.Theme.borderStrong

    readonly property string tooltipText: control.interactive ? control.hint : control.disabledReason

    readonly property alias tooltip: commandTooltip

    readonly property bool attachedToWindow: control.Window.window !== null

    readonly property bool hasTooltipBody: control.hint !== "" || control.statusText !== "" || (!control.interactive && control.disabledReason !== "") || (control.details && control.details.length > 0)

    readonly property string coverageText: (eligibleCount > 0 && activeCount > 0 && activeCount < eligibleCount) ? qsTr("%1 of %2").arg(activeCount).arg(eligibleCount) : ""

    implicitHeight: control.tile ? Math.max(Design.Metrics.orderButtonSize, Design.Metrics.minTouchTarget) : Math.max(Design.Metrics.commandButtonSize, Design.Metrics.minTouchTarget)
    implicitWidth: control.tile ? control.implicitHeight : compact ? Design.Metrics.commandButtonSize + Design.Metrics.space24 : Design.Metrics.commandButtonSize * 3
    padding: Design.Metrics.space2
    hoverEnabled: true

    focusPolicy: Qt.TabFocus

    Accessible.role: Accessible.Button
    Accessible.name: control.label
    Accessible.description: control.interactive ? (control.coverageText !== "" ? control.coverageText : control.hint) : control.disabledReason
    Accessible.checkable: true
    Accessible.checked: control.active

    Keys.onReturnPressed: control.clicked()
    Keys.onEnterPressed: control.clicked()

    Design.IronSpotlight {
        active: control.spotlit
    }

    Design.IronCommandTooltip {
        id: commandTooltip

        parent: control
        visible: control.attachedToWindow && (control.hovered || control.showFocusRing) && control.hasTooltipBody
        title: control.label
        hotkey: control.hotkey
        summary: control.hint

        details: visible ? control.details : []
        status: control.interactive ? control.statusText : ""
        warning: control.interactive ? "" : control.disabledReason
    }

    Connections {
        function onClicked() {
            Design.UiSound.activate();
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

    // An order is a lever on the console: an iron key at rest, set down into
    // the plate while it is in force, ringed in its state colour (gold for an
    // order the troops are carrying out, amber while it waits for a target).
    background: Item {
        id: face

        readonly property color restFill: Qt.lighter(Design.Theme.panelIron, 1.12)

        Design.IronPlate {
            anchors.fill: parent
            fill: !control.interactive ? Design.Theme.surfaceDisabled : control.highlighted ? Qt.darker(Design.Theme.panelLeather, 1.1) : control.hovered && !control.down ? Qt.lighter(face.restFill, 1.2) : face.restFill
            fillOpacity: control.interactive ? 1 : 0.6
            chamfer: Design.Metrics.chamferSmall
            recessed: control.down || control.highlighted
            bevel: control.interactive ? 1 : 0.3
            edge: control.showFocusRing ? Design.Theme.focus : control.highlighted ? Qt.alpha(control.stateColor, 0.45) : "transparent"
            edgeWidth: control.showFocusRing ? Design.Metrics.borderFocus : control.highlighted ? 1 : 0
        }
    }

    contentItem: Item {
        implicitWidth: control.tile ? control.implicitHeight : control.compact ? Design.Metrics.iconMedium + control.hotkeyWidth + Design.Metrics.space16 : Design.Metrics.iconMedium + textColumn.implicitWidth + Design.Metrics.space24

        Item {
            id: iconSlot

            anchors.left: parent.left
            anchors.leftMargin: control.tile || control.compact ? Math.max(0, (parent.width - width - (hotkeyLabel.visible ? hotkeyLabel.width : 0)) / 2) : control.tightLabel ? 0 : Design.Metrics.space8
            anchors.verticalCenter: parent.verticalCenter
            anchors.verticalCenterOffset: control.tile && tileHotkey.visible ? -Design.Metrics.space2 : 0

            width: Math.min(Design.Metrics.iconMedium, parent.width, parent.height)
            height: width
            opacity: control.interactive ? 1 : 0.65

            Image {
                id: art

                anchors.fill: parent
                source: control.iconSource.toString() !== "" ? control.iconSource : vectorArt.available ? "" : Design.Icons.command(control.actionId)
                fillMode: Image.PreserveAspectFit
                smooth: true
                mipmap: false
                visible: status === Image.Ready
            }

            Design.IronVectorIcon {
                id: vectorArt

                objectName: "commandIcon"
                anchors.fill: parent
                visible: !art.visible && vectorArt.available
                iconId: control.vectorIcon
                tint: control.interactive ? Design.Theme.textPrimary : Design.Theme.textDisabled
                accent: control.placing ? Design.Theme.warning : Design.Theme.accent
                monochrome: !control.interactive
            }

            Text {
                anchors.centerIn: parent
                visible: !art.visible && !vectorArt.available
                text: control.glyph
                color: control.stateColor
                font.family: Design.Typography.family
                font.pixelSize: Design.Typography.heading
            }
        }

        Column {
            id: textColumn

            visible: !control.compact
            anchors.left: iconSlot.right
            anchors.leftMargin: control.tightLabel ? 0 : Design.Metrics.space8
            anchors.right: hotkeyLabel.visible ? hotkeyLabel.left : parent.right
            anchors.rightMargin: control.tightLabel ? (hotkeyLabel.visible ? Design.Metrics.space2 : 0) : Design.Metrics.space4
            anchors.verticalCenter: parent.verticalCenter
            spacing: 0

            Text {
                objectName: "commandButtonLabel"
                width: parent.width
                text: control.displayLabel
                color: !control.interactive ? Design.Theme.textDisabled : control.highlighted && (control.active || control.placing) ? control.stateColor : Design.Theme.textPrimary
                font.family: Design.Typography.family
                font.pixelSize: control.tightLabel ? Design.Typography.caption : Design.Typography.label
                font.weight: control.labelWeight
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: Design.Typography.minimumSize
                elide: Text.ElideRight
            }

            Text {
                width: parent.width
                visible: text !== "" && !control.tightLabel && implicitWidth <= width
                text: control.statusText !== "" ? control.statusText : (control.placing ? qsTr("Pick a target") : control.coverageText)
                color: Design.Theme.textSecondary
                font.family: Design.Typography.family
                font.pixelSize: Design.Typography.caption
                elide: Text.ElideRight
            }
        }

        Design.IronHotkeyLabel {
            id: hotkeyLabel

            anchors.right: parent.right
            anchors.rightMargin: Design.Metrics.space4
            anchors.verticalCenter: parent.verticalCenter
            visible: !control.tile && !control.cornerHotkey && control.hotkey !== ""
            text: control.hotkey
        }

        Text {
            id: tileHotkey

            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.rightMargin: Design.Metrics.space2
            anchors.bottomMargin: 1
            visible: (control.tile || control.cornerHotkey) && control.hotkey !== ""
            text: control.hotkey
            color: control.interactive ? Design.Theme.textSecondary : Design.Theme.textDisabled
            font.family: "monospace"
            font.pixelSize: Math.max(9, Math.round(Design.Typography.caption * 0.72))
            opacity: 0.85
        }

        Rectangle {
            id: tileStateDot

            anchors.left: parent.left
            anchors.bottom: parent.bottom
            anchors.margins: Design.Metrics.space4
            width: Design.Metrics.space4
            height: width
            radius: width / 2
            visible: control.tile && (control.highlighted || control.mixed)
            color: control.stateColor
        }

        Rectangle {
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: parent.width * Math.max(0, Math.min(1, control.cooldown))
            visible: control.cooldown > 0
            color: Design.Theme.backgroundDeep
            opacity: 0.55

            Behavior on width  {
                NumberAnimation {
                    duration: Design.Motion.fast
                }
            }
        }
    }
}
