import QtQuick 2.15
import ".." as Design

Item {
    id: root

    property string objectiveState: "active"
    property string objectiveText: ""
    property string detail: ""

    property real progress: -1
    property bool inlineOrder: false
    property bool paper: false

    readonly property string marker: objectiveState === "complete" ? "✓" : objectiveState === "failed" ? "✕" : objectiveState === "current" ? "▶" : objectiveState === "optional" ? Design.Icons.objective : objectiveState === "risk" ? "!" : "◇"
    readonly property color tone: paper ? (objectiveState === "complete" ? Design.Theme.ink : Design.Theme.rubric) : objectiveState === "complete" ? Design.Theme.success : objectiveState === "failed" ? Design.Theme.danger : objectiveState === "risk" ? Design.Theme.warning : objectiveState === "current" || objectiveState === "optional" ? Design.Theme.accent : Design.Theme.textSecondary

    implicitHeight: body.implicitHeight + (inlineOrder ? Design.Metrics.space8 : Design.Metrics.space16)
    implicitWidth: Design.Metrics.space24 * 10

    Accessible.role: Accessible.StaticText
    Accessible.name: root.objectiveText
    Accessible.description: root.objectiveState

    Design.IronPlate {
        anchors.fill: parent
        visible: !root.inlineOrder && !root.paper
        fill: Design.Theme.panelIron
        chamfer: Design.Metrics.chamferSmall
        recessed: root.objectiveState === "complete"
        edge: root.objectiveState === "current" || root.objectiveState === "failed" ? Qt.alpha(root.tone, 0.6) : "transparent"
        edgeWidth: root.objectiveState === "current" || root.objectiveState === "failed" ? 1 : 0
        opacity: root.objectiveState === "complete" ? 0.7 : 1
    }

    Row {
        id: body

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        anchors.leftMargin: root.inlineOrder ? 0 : Design.Metrics.space8
        anchors.rightMargin: root.inlineOrder ? 0 : Design.Metrics.space8
        spacing: Design.Metrics.space8

        Text {
            width: Design.Metrics.iconSmall
            horizontalAlignment: Text.AlignHCenter
            text: root.marker
            color: root.tone
            font.family: Design.Typography.family
            font.pixelSize: Design.Typography.body
            font.weight: Design.Typography.bold
        }

        Column {
            width: Math.max(0, body.width - Design.Metrics.iconSmall - Design.Metrics.space8)
            spacing: Design.Metrics.space2

            Text {
                width: parent.width
                text: root.objectiveText
                color: root.paper ? Design.Theme.ink : root.objectiveState === "failed" ? Design.Theme.danger : Design.Theme.textPrimary
                font.family: Design.Typography.family
                font.pixelSize: Design.Typography.label
                font.strikeout: root.objectiveState === "complete"
                wrapMode: Text.WordWrap
            }

            Text {
                width: parent.width
                visible: root.detail !== ""
                text: root.detail
                color: root.paper ? Design.Theme.inkMuted : Design.Theme.textSecondary
                font.family: Design.Typography.family
                font.pixelSize: Design.Typography.caption
                wrapMode: Text.WordWrap
            }

            Design.IronProgressBar {
                width: parent.width
                visible: root.progress >= 0
                value: Math.max(0, Math.min(1, root.progress))
                paper: root.paper
                fillColor: root.tone
            }
        }
    }
}
