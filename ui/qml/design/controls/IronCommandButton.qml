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
    readonly property real tightChromeWidth: Design.Metrics.iconMedium + 3 * Design.Metrics.space2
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
        cornerRadius: Design.Metrics.radiusMedium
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

    readonly property color giltLine: Qt.rgba(Design.Theme.accent.r, Design.Theme.accent.g, Design.Theme.accent.b, 1)

    background: Rectangle {
        id: face

        radius: Design.Metrics.radiusMedium + 1
        color: !control.interactive ? Qt.rgba(1, 1, 1, 0.025) : control.down ? Qt.rgba(0, 0, 0, 0.35) : control.highlighted ? Qt.rgba(Design.Theme.accent.r, Design.Theme.accent.g, Design.Theme.accent.b, 0.20) : control.hovered ? Qt.rgba(1, 0.9, 0.7, 0.10) : Qt.rgba(1, 0.92, 0.78, 0.055)
        border.width: control.showFocusRing ? Design.Metrics.borderFocus : Design.Metrics.borderThin
        border.color: control.showFocusRing ? Design.Theme.focus : !control.interactive ? Qt.rgba(1, 1, 1, 0.05) : control.highlighted ? control.stateColor : control.hovered ? Qt.rgba(Design.Theme.accent.r, Design.Theme.accent.g, Design.Theme.accent.b, 0.55) : Qt.rgba(1, 0.9, 0.7, 0.11)

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 1
            height: parent.height * 0.5
            radius: face.radius
            color: Qt.rgba(1, 1, 1, control.interactive && !control.down ? 0.035 : 0)
        }

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.leftMargin: face.radius
            anchors.rightMargin: face.radius
            height: control.highlighted ? Design.A11y.scaled(3) : Design.A11y.scaled(2)
            radius: height / 2
            color: control.highlighted ? control.stateColor : control.giltLine
            opacity: control.highlighted ? 1 : control.hovered && control.interactive ? 0.75 : 0
            visible: opacity > 0

            Behavior on opacity  {
                NumberAnimation {
                    duration: Design.Motion.fast
                }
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

    contentItem: Item {
        implicitWidth: control.tile ? control.implicitHeight : control.compact ? Design.Metrics.iconMedium + control.hotkeyWidth + Design.Metrics.space16 : Design.Metrics.iconMedium + textColumn.implicitWidth + Design.Metrics.space24

        Item {
            id: iconSlot

            anchors.left: parent.left
            anchors.leftMargin: control.tile || control.compact ? Math.max(0, (parent.width - width - (hotkeyLabel.visible ? hotkeyLabel.width : 0)) / 2) : control.tightLabel ? Design.Metrics.space2 : Design.Metrics.space8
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
                mipmap: true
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
            anchors.leftMargin: control.tightLabel ? Design.Metrics.space2 : Design.Metrics.space8
            anchors.right: hotkeyLabel.visible ? hotkeyLabel.left : parent.right
            anchors.rightMargin: control.tightLabel ? Design.Metrics.space2 : Design.Metrics.space4
            anchors.verticalCenter: parent.verticalCenter
            spacing: 0

            Text {
                objectName: "commandButtonLabel"
                width: parent.width
                text: control.displayLabel
                color: control.interactive ? Design.Theme.textPrimary : Design.Theme.textDisabled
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
