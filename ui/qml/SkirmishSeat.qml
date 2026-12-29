import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0

Rectangle {
    id: root

    required property int index
    required property var model
    required property SkirmishRoster roster
    required property bool narrow
    required property bool stack_seat_controls
    required property int seat_height
    readonly property var difficulty_presets: typeof game !== "undefined" && game.setup ? game.setup.difficulty_presets : []

    function nation_emblem_for(nationId) {
        if (!nationId || !Theme.nationEmblems)
            return "";
        let emblem = Theme.nationEmblems[nationId];
        if (emblem === undefined || emblem === null)
            return "";
        return String(emblem);
    }

    readonly property string scouting: {
        switch (root.model.commanderTroop) {
        case "roman_legion_organizer":
            return qsTranslate("MapSelect", "Cautious • Fortifies early");
        case "roman_veteran_consul":
            return qsTranslate("MapSelect", "Aggressive • Hunts armies");
        case "roman_field_commander":
            return qsTranslate("MapSelect", "Bold • Rushes barracks");
        case "carthage_spear_commander":
            return qsTranslate("MapSelect", "Patient • Builds wealth");
        case "carthage_bow_commander":
            return qsTranslate("MapSelect", "Mobile • Raids workers");
        case "carthage_sword_commander":
            return qsTranslate("MapSelect", "Aggressive • Mass attacks");
        default:
            return root.model.commanderRole || "";
        }
    }

    readonly property bool seated: root.roster.in_play(model)
    readonly property bool reserve_cpu_controls: !root.model.isHuman || (!root.roster.economy_only && !root.stack_seat_controls)
    readonly property bool focused: root.roster.focused_player_index === index && seated

    objectName: "rosterSeatCard"
    height: !root.roster.economy_only || root.model.isHuman ? root.seat_height : 0
    visible: height > 0
    color: "transparent"
    opacity: seated ? 1 : 0.55

    Design.IronRowFace {
        objectName: "rosterSeatFace"
        anchors.fill: parent
        selected: root.focused
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton
        onClicked: root.roster.focus_player(index)
    }

    RowLayout {
        anchors.fill: parent
        anchors.margins: root.narrow ? Design.Metrics.space4 : Theme.spacingSmall
        spacing: root.narrow ? Design.Metrics.space4 : Theme.spacingSmall

        Design.IronCheckBox {
            visible: !root.roster.economy_only
            checked: root.model.isEnabled
            ToolTip.visible: hovered
            ToolTip.text: root.model.isEnabled ? qsTranslate("MapSelect", "Leave this slot empty") : qsTranslate("MapSelect", "Bring this slot into the battle")
            ToolTip.delay: Design.Metrics.tooltipDelay
            onToggled: root.roster.toggle_player_enabled(index)
        }

        Rectangle {
            Layout.preferredWidth: Design.Metrics.space4
            visible: !root.narrow
            Layout.preferredHeight: root.height - Theme.spacingMedium
            color: root.model.colorHex || Design.Theme.inkFaint
        }

        Label {
            Layout.preferredWidth: Theme.spacingMedium
            text: root.focused ? "▸" : ""
            color: Design.Theme.focus
            font.pixelSize: Design.Typography.body
            font.bold: true
            visible: !root.narrow && root.roster.bases.map_bases.length > 1
            horizontalAlignment: Text.AlignHCenter
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.preferredWidth: root.narrow ? 86 : 146
            Layout.minimumWidth: root.narrow ? 64 : 92
            spacing: 0

            Label {
                text: root.model.playerName || ""
                color: root.model.isHuman ? Design.Theme.focus : Design.Theme.ink
                font.pixelSize: Design.Typography.body
                font.bold: true
                elide: Text.ElideRight
                Layout.fillWidth: true
            }

            Label {
                id: slot_words

                readonly property string said: root.model.isHuman ? qsTranslate("MapSelect", "Slot %1 • click to move seat").arg(Design.Numerals.roman(root.model.player_id)) : qsTranslate("MapSelect", "Slot %1 • AI").arg(Design.Numerals.roman(root.model.player_id))

                // Where two lines are not enough, the tooltip says the rest.
                text: !root.model.isHuman && root.scouting !== "" ? root.scouting : slot_metrics.advanceWidth < width * 1.8 ? said : said.split(" • ")[0]
                color: Design.Theme.inkMuted
                font.pixelSize: Design.Typography.caption
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: Design.Typography.minimumSize
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
                Layout.fillWidth: true

                TextMetrics {
                    id: slot_metrics

                    text: slot_words.said
                    font: slot_words.font
                }

                ToolTip.visible: slot_mouse.containsMouse && slot_words.text !== slot_words.said
                ToolTip.text: slot_words.said
                ToolTip.delay: Design.Metrics.tooltipDelay

                MouseArea {
                    id: slot_mouse

                    anchors.fill: parent
                    enabled: (root.model.isHuman === true) && root.roster.map_slots.length > 1
                    hoverEnabled: enabled
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        Design.UiSound.toggle();
                        root.roster.cycle_human_slot();
                    }
                }
            }
        }

        GridLayout {
            Layout.fillWidth: true
            columns: root.stack_seat_controls ? 3 : 6
            columnSpacing: root.narrow ? Design.Metrics.space4 : Theme.spacingSmall
            rowSpacing: Design.Metrics.space4

            SkirmishChip {
                Layout.fillWidth: true
                Layout.preferredWidth: 84
                Layout.minimumWidth: root.narrow ? 48 : 64
                caption: qsTranslate("MapSelect", "Colour")
                value: root.model.colorName || qsTranslate("MapSelect", "Colour")
                outline: root.model.colorHex || Design.Theme.line
                interactive: true
                tooltip_text: qsTranslate("MapSelect", "Player colour — click to change")
                onActivated: root.roster.cycle_player_color(index)
            }

            SkirmishChip {
                Layout.fillWidth: true
                Layout.preferredWidth: 118
                Layout.minimumWidth: root.narrow ? 48 : 72
                caption: qsTranslate("MapSelect", "Base")
                value: root.model.baseName || qsTranslate("MapSelect", "None")
                value_color: root.model.baseName ? Design.Theme.ink : Design.Theme.danger
                outline: root.focused ? Design.Theme.focus : Design.Theme.line
                interactive: root.roster.bases.map_bases.length > 1
                visible: root.roster.bases.map_bases.length > 0
                tooltip_text: qsTranslate("MapSelect", "Starting base — click for the next free one, or pick it on the map")
                onActivated: {
                    root.roster.focus_player(index);
                    root.roster.bases.cycle_player_base(index);
                }
            }

            SkirmishChip {
                Layout.fillWidth: true
                Layout.preferredWidth: 184
                Layout.minimumWidth: root.narrow ? 70 : 100
                caption: qsTranslate("MapSelect", "Nation")
                value: root.model.nationName || qsTranslate("MapSelect", "Nation")
                emblem_source: root.nation_emblem_for(root.model.nationId)
                interactive: root.roster.city_nation_for(root.model.player_id) === ""
                tooltip_text: interactive ? qsTranslate("MapSelect", "Nation — click to change") : qsTranslate("MapSelect", "This side holds the map's city, so it always plays %1").arg(root.model.nationName)
                onActivated: root.roster.cycle_player_nation(index)
            }

            SkirmishChip {
                Layout.fillWidth: true
                Layout.preferredWidth: 204
                Layout.minimumWidth: root.narrow ? 86 : 116
                visible: !root.roster.economy_only
                caption: qsTranslate("MapSelect", "Commander")
                value: root.model.commanderName || qsTranslate("MapSelect", "Commander")
                interactive: true
                tooltip_text: (!root.model.isHuman && root.scouting ? root.scouting + "\n" : "") + (root.model.commanderRole !== "" ? qsTranslate("MapSelect", "%1 — click to change commander").arg(root.model.commanderRole) : qsTranslate("MapSelect", "Commander — click to change"))
                onActivated: root.roster.cycle_player_commander(index)
            }

            SkirmishChip {
                Layout.fillWidth: true
                Layout.preferredWidth: 146
                Layout.minimumWidth: root.narrow ? 60 : 92
                // On one line the player's own seat keeps the empty place,
                // so every column stands under its neighbour.
                visible: root.reserve_cpu_controls
                opacity: root.model.isHuman ? 0 : 1
                enabled: !root.model.isHuman
                objectName: "skirmishDifficulty"
                caption: DifficultyCatalog.label
                value: DifficultyCatalog.name_for(root.model.difficulty)
                value_color: DifficultyCatalog.accent_for(root.model.difficulty)
                vector_icon: DifficultyCatalog.icon_for(root.model.difficulty)
                vector_accent: DifficultyCatalog.accent_for(root.model.difficulty)
                interactive: true
                tooltip_text: DifficultyCatalog.quip_for(root.model.difficulty) + "\n" + DifficultyCatalog.summary_for(root.difficulty_presets, root.model.difficulty) + "\n" + qsTranslate("MapSelect", "Click to change this opponent's difficulty")
                onActivated: root.roster.cycle_player_difficulty(index)
            }

            SkirmishChip {
                Layout.fillWidth: true
                Layout.preferredWidth: 86
                Layout.minimumWidth: root.narrow ? 52 : 66
                visible: !root.roster.economy_only
                objectName: "skirmishTeam"
                caption: root.model.teamIcon || Theme.teamIcons[1]
                value: qsTranslate("MapSelect", "Team %1").arg(Design.Numerals.roman(root.model.team_id + 1))
                interactive: true
                tooltip_text: qsTranslate("MapSelect", "Team — click to change sides")
                onActivated: root.roster.cycle_player_team(index)
            }
        }

        Design.IronIconButton {
            iconText: Design.Icons.close
            tooltip: qsTranslate("MapSelect", "Remove this opponent")
            visible: root.reserve_cpu_controls
            opacity: root.model.isHuman ? 0 : 1
            enabled: !root.model.isHuman
            tone: "destructive"
            onClicked: root.roster.remove_player(index)
        }
    }

    Behavior on opacity  {
        NumberAnimation {
            duration: Design.Motion.fast
        }
    }
}
