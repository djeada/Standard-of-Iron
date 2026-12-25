import QtQuick 2.15
import QtQuick.Controls 2.15
import ".." as Design

Item {
    id: root

    property string title: ""
    property string summary: ""
    property string factionId: ""
    property var victoryConditions: []
    property var defeatConditions: []
    property var optionalObjectives: []
    property var stages: []
    property bool stagesAreVictoryConditions: false
    property string victoryMode: "any"

    readonly property bool hasObjectives: stages.length > 0 || victoryConditions.length > 0 || defeatConditions.length > 0 || optionalObjectives.length > 0
    readonly property bool requiresAllVictoryConditions: victoryMode === "all"
    readonly property string victoryHeading: root.headingForVictoryCount(victoryConditions.length)
    readonly property string stagesHeading: root.stagesAreVictoryConditions ? root.headingForVictoryCount(stages.length) : qsTr("Mission Steps — in order")

    readonly property real contentHeight: briefingColumn.implicitHeight

    function headingForVictoryCount(count) {
        if (count <= 1)
            return qsTr("Victory Conditions");
        return root.requiresAllVictoryConditions ? qsTr("Victory Conditions — complete all") : qsTr("Victory Conditions — complete any");
    }

    implicitWidth: Design.Metrics.space24 * 20
    implicitHeight: Design.Metrics.space24 * 16

    component OrderSection: Column {
        id: section

        required property string heading
        required property string kind
        required property var entries
        required property string fallback

        spacing: Design.Metrics.space4
        visible: entries.length > 0

        Text {
            width: parent.width
            text: section.heading
            color: Design.Theme.written(root, section.kind === "risk" ? Design.Theme.warning : Design.Theme.textPrimary)
            font.family: Design.Typography.displayFamily
            font.pixelSize: Design.Typography.bodyLarge
            font.weight: Design.Typography.bold
            wrapMode: Text.WordWrap
        }

        Repeater {
            model: section.entries

            delegate: Design.IronObjectiveRow {
                required property var modelData

                objectName: "briefingOrder_" + section.kind
                width: section.width
                inlineOrder: true
                objectiveText: modelData.description || section.fallback
                objectiveState: modelData.state || section.kind
                detail: modelData.detail || ""
                progress: modelData.progress === undefined ? -1 : modelData.progress
            }
        }
    }

    ScrollView {
        id: scroller

        anchors.fill: parent
        clip: true
        contentWidth: availableWidth
        contentHeight: root.contentHeight

        ScrollBar.vertical: Design.IronScrollBar {
            parent: scroller
            x: scroller.mirrored ? 0 : scroller.width - width
            height: scroller.availableHeight
        }

        Column {
            id: briefingColumn

            width: Math.max(0, scroller.availableWidth - Design.Metrics.scrollBarThickness)
            spacing: Design.Metrics.space16

            Row {
                width: parent.width
                spacing: Design.Metrics.space12
                visible: root.title !== ""

                Text {
                    id: factionGlyph

                    width: Math.max(Design.Metrics.iconMedium, implicitWidth)
                    anchors.top: parent.top
                    anchors.topMargin: Math.max(0, missionTitle.baselineOffset - baselineOffset)
                    text: Design.FactionTheme.glyphFor(root.factionId)
                    color: Design.Theme.written(root, Design.Theme.textSecondary)
                    font.family: Design.Typography.displayFamily
                    font.pixelSize: Design.Typography.body
                }

                Column {
                    width: Math.max(0, parent.width - factionGlyph.width - Design.Metrics.space12)
                    spacing: Design.Metrics.space4

                    Text {
                        id: missionTitle

                        width: parent.width
                        text: root.title
                        color: Design.Theme.written(root, Design.Theme.textPrimary)
                        font.family: Design.Typography.displayFamily
                        font.pixelSize: Design.Typography.heading
                        font.weight: Design.Typography.bold
                        wrapMode: Text.WordWrap
                    }

                    Text {
                        width: parent.width
                        visible: root.summary !== ""
                        text: root.summary
                        color: Design.Theme.written(root, Design.Theme.textSecondary)
                        font.family: Design.Typography.family
                        font.pixelSize: Design.Typography.body
                        wrapMode: Text.WordWrap
                    }
                }
            }

            Design.IronDivider {
                width: parent.width
                visible: root.title !== "" && root.hasObjectives
            }

            Column {
                width: briefingColumn.width
                spacing: Design.Metrics.space4
                visible: root.stages.length > 0

                Text {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    text: root.stagesHeading
                    color: Design.Theme.written(root, Design.Theme.textPrimary)
                    font.family: Design.Typography.displayFamily
                    font.pixelSize: Design.Typography.bodyLarge
                    font.weight: Design.Typography.bold
                }

                Repeater {
                    model: root.stages

                    delegate: Design.IronObjectiveRow {
                        id: stageRow

                        required property var modelData

                        readonly property int stageRequired: modelData.required === undefined ? 1 : modelData.required
                        readonly property int stageProgress: modelData.progress === undefined ? 0 : modelData.progress

                        width: briefingColumn.width
                        inlineOrder: true
                        objectiveText: modelData.title || modelData.description || qsTr("Next step")
                        objectiveState: modelData.complete ? "complete" : (modelData.active ? "current" : "pending")
                        detail: {
                            var parts = [];
                            if (modelData.description && modelData.description !== modelData.title)
                                parts.push(modelData.description);
                            if (modelData.detail)
                                parts.push(modelData.detail);
                            else if (stageRequired > 1)
                                parts.push(qsTr("%1 of %2").arg(stageProgress).arg(stageRequired));
                            return parts.join(" · ");
                        }
                        progress: modelData.fraction !== undefined && (stageRequired > 1 || modelData.detail) ? modelData.fraction : (stageRequired > 1 ? stageProgress / stageRequired : -1)
                    }
                }
            }

            Design.IronDivider {
                width: parent.width
                visible: root.stages.length > 0 && ((!root.stagesAreVictoryConditions && root.victoryConditions.length > 0) || root.defeatConditions.length > 0)
            }

            // Keep the orders and their risks in view together at normal sizes.
            // Smaller windows and larger type use a single scrolling column.
            Grid {
                id: conditions

                readonly property bool split: width >= Design.A11y.scaled(720) && orders.visible && risks.visible
                readonly property real columnWidth: split ? Math.floor((width - columnSpacing) / 2) : width

                width: parent.width
                columns: split ? 2 : 1
                rowSpacing: Design.Metrics.space16
                columnSpacing: Design.Metrics.space32

                Column {
                    id: orders

                    width: conditions.columnWidth
                    visible: victory.entries.length > 0 || optional.entries.length > 0
                    spacing: Design.Metrics.space16

                    OrderSection {
                        id: victory

                        width: parent.width
                        heading: root.victoryHeading
                        kind: "active"
                        entries: root.stagesAreVictoryConditions ? [] : root.victoryConditions
                        fallback: qsTr("Complete the objective")
                    }

                    OrderSection {
                        id: optional

                        width: parent.width
                        heading: qsTr("Optional Objectives")
                        kind: "optional"
                        entries: root.optionalObjectives
                        fallback: qsTr("Optional objective")
                    }
                }

                OrderSection {
                    id: risks

                    width: conditions.columnWidth
                    heading: qsTr("Defeat Conditions")
                    kind: "risk"
                    entries: root.defeatConditions
                    fallback: qsTr("Avoid this condition")
                }
            }

            Item {
                width: parent.width
                height: Design.Metrics.space24
                visible: !root.hasObjectives
            }

            Design.IronEmptyState {
                width: parent.width
                visible: !root.hasObjectives
                glyph: Design.Icons.objective
                text: qsTr("No mission objectives available.\nThis may be a skirmish, or objectives have not been configured.")
            }
        }
    }
}
