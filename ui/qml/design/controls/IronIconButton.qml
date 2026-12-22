import QtQuick 2.15
import QtQuick.Controls 2.15
import ".." as Design

Design.IronButton {
    id: control

    property string iconText: ""
    property alias iconId: symbol.iconId
    property string tooltip: ""

    text: symbol.available ? "" : iconText
    implicitWidth: Math.max(Design.Metrics.controlHeight, Design.Metrics.minTouchTarget)
    accessibleName: tooltip
    ToolTip.text: enabled ? tooltip : (disabledReason !== "" ? disabledReason : tooltip)
    ToolTip.visible: hovered && ToolTip.text.length > 0
    ToolTip.delay: Design.Metrics.tooltipDelay

    Design.IronHudIcon {
        id: symbol

        anchors.centerIn: parent
        opacity: control.interactive ? 1 : 0.5
    }
}
