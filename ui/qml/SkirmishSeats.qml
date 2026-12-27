import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0
import "skirmish_rules.js" as Rules

Item {
    id: root

    required property SkirmishRoster roster
    required property bool narrow
    required property bool stack_seat_controls
    required property int seat_height
    required property int roster_height
    property alias economy_only: economy_check.checked

    // Detach delegates while their roster still exists. The screen owns
    // the model and can destroy it before the list releases its rows.
    Component.onDestruction: players_list.model = null

    ColumnLayout {
        visible: root.roster.selected_map_data !== null
        anchors.fill: parent
        spacing: Theme.spacingSmall

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingSmall

            Label {
                text: root.economy_only ? qsTranslate("MapSelect", "Settlement") : qsTranslate("MapSelect", "Order of Battle")
                color: Design.Theme.ink
                font.pixelSize: Design.Typography.subheading
                font.bold: true
                font.family: Design.Typography.displayFamily
            }

            Label {
                id: hint

                readonly property string both_ways: qsTranslate("MapSelect", "Click any chip to change it • pick a base on the map for the highlighted seat")

                TextMetrics {
                    id: both_ways_metrics

                    font: hint.font
                    text: hint.both_ways
                }

                text: root.economy_only ? economy_check.description : root.roster.bases.map_bases.length > 1 && both_ways_metrics.advanceWidth < width * 1.8 ? both_ways : qsTranslate("MapSelect", "Click any chip to change it")
                color: Design.Theme.inkMuted
                font.pixelSize: Design.Typography.caption
                font.italic: true
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }

            Design.IronCheckBox {
                id: economy_check

                objectName: "economyOnly"
                text: qsTranslate("MapSelect", "Economy only")
                description: qsTranslate("MapSelect", "No enemies or victory conditions.")
                ToolTip.visible: hovered
                ToolTip.text: description
                ToolTip.delay: Design.Metrics.tooltipDelay
            }

            StyledButton {
                id: add_cpu_button

                visible: !root.economy_only

                readonly property bool allowed: root.roster.count < root.roster.map_slots.length

                text: qsTranslate("MapSelect", "+ Add CPU")
                button_style: "small"
                blocked: !allowed
                disabledReason: qsTranslate("MapSelect", "Every slot on this battlefield is taken")
                ToolTip.visible: hovered && allowed
                ToolTip.text: qsTranslate("MapSelect", "Add an AI opponent")
                ToolTip.delay: Design.Metrics.tooltipDelay
                onClicked: root.roster.add_cpu()
            }
        }

        ListView {
            id: players_list

            objectName: "skirmishRoster"
            Layout.fillWidth: true
            Layout.fillHeight: true
            model: root.roster
            spacing: root.economy_only ? 0 : Theme.spacingSmall
            clip: true
            boundsBehavior: Flickable.StopAtBounds

            ScrollBar.vertical: Design.IronScrollBar {
                id: roster_scroll
            }

            delegate: SkirmishSeat {
                roster: root.roster
                narrow: root.narrow
                stack_seat_controls: root.stack_seat_controls
                seat_height: root.seat_height
                width: players_list.width - (roster_scroll.overflowing ? roster_scroll.thickness + Theme.spacingTiny : 0)
            }
        }

        Design.IronWell {
            id: dossier

            Layout.fillWidth: true
            Layout.preferredHeight: dossier_column.implicitHeight + Theme.spacingMedium * 2
            visible: !root.economy_only && Rules.field(root.roster.human_seat, "commanderName") !== "" && root.height >= Layout.preferredHeight + root.roster_height + Design.A11y.scaled(96)

            ColumnLayout {
                id: dossier_column

                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.margins: Theme.spacingMedium
                spacing: Theme.spacingTiny

                // A plain row: a layout keeps the width a name had while it was hidden.
                Row {
                    Layout.fillWidth: true
                    spacing: Theme.spacingSmall

                    Label {
                        id: commander_name

                        text: Design.Icons.commander + " " + Rules.field(root.roster.human_seat, "commanderName")
                        color: Design.Theme.ink
                        font.pixelSize: Design.Typography.body
                        font.bold: true
                        font.family: Design.Typography.displayFamily
                    }

                    Design.IronBadge {
                        anchors.baseline: commander_name.baseline
                        text: Rules.field(root.roster.human_seat, "nationName")
                        tone: Design.Theme.inkMuted
                    }
                }

                Label {
                    text: Rules.field(root.roster.human_seat, "commanderRole")
                    visible: Rules.field(root.roster.human_seat, "commanderRole") !== ""
                    color: Design.Theme.inkMuted
                    font.pixelSize: Design.Typography.caption
                    font.italic: true
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }

                Label {
                    text: Rules.field(root.roster.human_seat, "commanderBonus")
                    visible: Rules.field(root.roster.human_seat, "commanderBonus") !== ""
                    color: Design.Theme.inkMuted
                    font.pixelSize: Design.Typography.caption
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }

                Label {
                    text: Rules.field(root.roster.human_seat, "commanderAura") !== "" ? Design.Icons.aura + " " + Rules.field(root.roster.human_seat, "commanderAura") : ""
                    visible: Rules.field(root.roster.human_seat, "commanderAura") !== ""
                    color: Design.Theme.inkMuted
                    font.pixelSize: Design.Typography.caption
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }

                Label {
                    text: Rules.field(root.roster.human_seat, "commanderRally") !== "" ? Design.Icons.rally + " " + Rules.field(root.roster.human_seat, "commanderRally") : ""
                    visible: Rules.field(root.roster.human_seat, "commanderRally") !== ""
                    color: Design.Theme.inkMuted
                    font.pixelSize: Design.Typography.caption
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
            }
        }
    }
}
