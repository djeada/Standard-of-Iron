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
    required property bool maps_loading
    readonly property bool has_selection: roster.selected_map_data !== null
    readonly property int starting_gold: typeof game !== "undefined" && game.setup ? game.setup.starting_gold : 500

    function cycle_treasury() {
        if (typeof game === "undefined" || !game.setup)
            return;
        const tiers = [250, 500, 1000, 2000];
        game.setup.starting_gold = tiers[(tiers.indexOf(starting_gold) + 1) % tiers.length];
    }

    function treasury_label(gold) {
        return qsTranslate("MapSelect", "%1 gold").arg(gold);
    }

    RowLayout {
        anchors.fill: parent
        spacing: Theme.spacingMedium
        visible: root.has_selection

        MapPreview {
            id: map_preview

            Layout.preferredWidth: Math.min(320, root.width * 0.35, Math.max(192, root.height))
            Layout.fillHeight: true
            map_path: root.roster.selected_map_path
            player_configs: root.roster.player_configs
            bases: root.roster.bases.map_bases
            bases_interactive: root.roster.bases.map_bases.length > 1
            base_owners: root.roster.base_owner_map()
            focused_base_key: root.roster.focused_seat_base()
            placing: root.roster.focused_seat_summary()
            onBase_activated: key => root.roster.claim_base(key)
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: Theme.spacingSmall

            Label {
                text: Rules.field(root.roster.selected_map_data, "name")
                textFormat: Text.PlainText
                color: Design.Theme.textPrimary
                font.pixelSize: Design.Typography.heading
                font.bold: true
                font.family: Design.Typography.displayFamily
                elide: Text.ElideRight
                Layout.fillWidth: true
            }

            Label {
                text: Rules.field(root.roster.selected_map_data, "description")
                textFormat: Text.PlainText
                color: Design.Theme.textSecondary
                font.pixelSize: Design.Typography.label
                wrapMode: Text.WordWrap
                maximumLineCount: root.height < Design.A11y.scaled(212) ? 2 : 4
                elide: Text.ElideRight
                lineHeight: 1.25
                Layout.fillWidth: true
                Layout.fillHeight: true
            }

            RowLayout {
                spacing: root.narrow ? Design.Metrics.space2 : Theme.spacingSmall
                Layout.fillWidth: true

                SkirmishChip {
                    Layout.preferredWidth: 58
                    Layout.fillWidth: true
                    caption: qsTranslate("MapSelect", "Slots")
                    value: Design.Numerals.grouped(root.roster.map_slots.length)
                    tooltip_text: qsTranslate("MapSelect", "Player slots this battlefield was authored for")
                }

                SkirmishChip {
                    Layout.preferredWidth: 58
                    Layout.fillWidth: true
                    caption: qsTranslate("MapSelect", "In play")
                    value: Design.Numerals.grouped(root.roster.player_configs.length)
                    outline: root.roster.validation_error === "" ? Design.Theme.borderStrong : Design.Theme.danger
                    tooltip_text: qsTranslate("MapSelect", "Players that will take the field")
                }

                SkirmishChip {
                    readonly property int sides: root.roster.sides
                    visible: !root.roster.economy_only

                    Layout.preferredWidth: 58
                    Layout.fillWidth: true
                    caption: qsTranslate("MapSelect", "Sides")
                    value: Design.Numerals.grouped(sides)
                    outline: (sides >= 2 || root.roster.solo_playable) ? Design.Theme.borderStrong : Design.Theme.danger
                    tooltip_text: qsTranslate("MapSelect", "Distinct teams among the players in play")
                }

                SkirmishChip {
                    Layout.preferredWidth: 110
                    Layout.fillWidth: true
                    visible: !root.roster.economy_only
                    caption: qsTranslate("MapSelect", "Opposition")
                    value: root.roster.solo_playable ? qsTranslate("MapSelect", "Built-in foes") : root.roster.sides >= 2 ? qsTranslate("MapSelect", "Rival players") : qsTranslate("MapSelect", "Needs a rival")
                    tooltip_text: root.roster.solo_playable ? qsTranslate("MapSelect", "This battlefield brings its own enemies, so you can start alone") : qsTranslate("MapSelect", "This battlefield needs at least two opposing players")
                }

                SkirmishChip {
                    Layout.preferredWidth: 98
                    Layout.fillWidth: true
                    caption: qsTranslate("MapSelect", "Treasury")
                    value: root.treasury_label(root.starting_gold)
                    interactive: true
                    tooltip_text: qsTranslate("MapSelect", "Gold every side starts with — click to change")
                    onActivated: root.cycle_treasury()
                }
            }
        }
    }

    ColumnLayout {
        anchors.centerIn: parent
        spacing: Theme.spacingSmall
        visible: !root.has_selection

        Text {
            Layout.alignment: Qt.AlignHCenter
            text: Design.Icons.map
            font.pixelSize: Design.Typography.glyph
            color: Design.Theme.textDisabled
        }

        Text {
            Layout.alignment: Qt.AlignHCenter
            text: maps_loading ? qsTranslate("MapSelect", "Loading maps...") : qsTranslate("MapSelect", "Select a battlefield to continue")
            color: Design.Theme.textDisabled
            font.pixelSize: Design.Typography.label
            font.italic: true
        }
    }
}
