import QtQuick 2.15
import ".." as Design

Item {
    id: root

    property string objectiveState: "active"
    property string objectiveText: ""
    property string detail: ""

    property real progress: -1
    property bool inlineOrder: false

    readonly property string marker: objectiveState === "complete" ? "✓" : objectiveState === "failed" ? "✕" : objectiveState === "current" ? "▶" : objectiveState === "optional" ? Design.Icons.objective : objectiveState === "risk" ? "!" : "◇"
    readonly property color tone: objectiveState === "complete" ? Design.Theme.success : objectiveState === "failed" ? Design.Theme.danger : objectiveState === "optional" ? Design.Theme.inkMuted : objectiveState === "risk" ? Design.Theme.warning : objectiveState === "active" ? Design.Theme.ink : Design.Theme.rubric

    implicitHeight: body.implicitHeight + (inlineOrder ? Design.Metrics.space8 : Design.Metrics.space16)
    implicitWidth: Design.Metrics.space24 * 10

    Accessible.role: Accessible.StaticText
    Accessible.name: root.objectiveText
    Accessible.description: root.objectiveState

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
                color: Design.Theme.ink
                font.family: Design.Typography.family
                font.pixelSize: Design.Typography.label
                font.strikeout: root.objectiveState === "complete"
                wrapMode: Text.WordWrap
            }

            Text {
                width: parent.width
                visible: root.detail !== ""
                text: root.detail
                color: Design.Theme.inkMuted
                font.family: Design.Typography.family
                font.pixelSize: Design.Typography.caption
                wrapMode: Text.WordWrap
            }

            Design.IronProgressBar {
                width: parent.width
                visible: root.progress >= 0
                value: Math.max(0, Math.min(1, root.progress))
                fillColor: root.tone
            }
        }
    }
}
