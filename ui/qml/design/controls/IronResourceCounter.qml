import QtQuick 2.15
import QtQuick.Controls 2.15
import ".." as Design

Row {
    id: root

    property alias iconId: art.iconId
    property string iconText: ""

    property string label: ""
    property int amount: 0

    property string amountText: ""

    property int trend: 0

    property string status: "default"

    property string tooltipText: ""

    // A counter the player can click, such as the idle builder badge.
    property bool clickable: false

    signal clicked

    readonly property string effectiveTooltip: root.tooltipText !== "" ? root.tooltipText : (root.label !== "" ? root.label + ": " + root.displayText : "")

    readonly property string displayText: amountText !== "" ? amountText : amount.toString()
    readonly property color valueColor: Design.Theme.written(root, root.status === "default" ? Design.Theme.accent : Design.Theme.statusColor(root.status))

    spacing: Design.Metrics.space4

    Accessible.role: root.clickable ? Accessible.Button : Accessible.StaticText
    Accessible.name: root.label
    Accessible.description: root.displayText

    ToolTip.visible: hover.hovered && root.effectiveTooltip !== ""
    ToolTip.delay: Design.Metrics.tooltipDelay
    ToolTip.text: root.effectiveTooltip

    HoverHandler {
        id: hover

        cursorShape: root.clickable ? Qt.PointingHandCursor : Qt.ArrowCursor
    }

    TapHandler {
        enabled: root.clickable
        onTapped: root.clicked()
    }

    Design.IronHudIcon {
        id: art

        anchors.verticalCenter: parent.verticalCenter
    }

    Text {
        anchors.verticalCenter: parent.verticalCenter
        visible: !art.available
        width: Design.Metrics.iconMedium
        horizontalAlignment: Text.AlignHCenter
        text: root.iconText !== "" ? root.iconText : Design.Icons.objective
        color: Design.Theme.written(root, Design.Theme.accent)
        font.family: Design.Typography.family
        font.pixelSize: Design.Metrics.iconMedium
    }

    Text {
        anchors.verticalCenter: parent.verticalCenter
        text: root.displayText
        color: root.valueColor
        font.family: Design.Typography.family
        font.pixelSize: Design.Typography.body
        font.weight: Design.Typography.bold
    }

    Text {
        anchors.verticalCenter: parent.verticalCenter
        visible: root.trend !== 0
        text: (root.trend > 0 ? "+" : "") + root.trend
        color: Design.Theme.written(root, root.trend >= 0 ? Design.Theme.success : Design.Theme.danger)
        font.family: Design.Typography.family
        font.pixelSize: Design.Typography.caption
    }
}
