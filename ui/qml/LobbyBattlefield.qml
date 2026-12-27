import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design

ScrollView {
    id: dossier_scroll

    required property LobbyModel lobby
    required property bool compact
    required property real panel_height
    readonly property var gold_choices: [-1, 250, 500, 1000, 2000, 5000, 10000]

    function gold_label(gold) {
        return gold < 0 ? qsTranslate("MultiplayerPanel", "Map default") : qsTranslate("MultiplayerPanel", "%1 gold").arg(Design.Numerals.grouped(gold));
    }

    Layout.fillHeight: !dossier_scroll.compact
    Layout.fillWidth: dossier_scroll.compact
    Layout.preferredWidth: dossier_scroll.compact ? -1 : Design.A11y.scaled(340)
    Layout.maximumWidth: dossier_scroll.compact ? 9999 : Design.A11y.scaled(380)
    Layout.preferredHeight: dossier_scroll.compact ? dossier.implicitHeight : -1
    clip: true
    contentWidth: availableWidth
    ScrollBar.vertical: Design.IronScrollBar {
        parent: dossier_scroll
        x: dossier_scroll.mirrored ? 0 : dossier_scroll.width - width
        y: dossier_scroll.topPadding
        height: dossier_scroll.availableHeight
    }

    ColumnLayout {
        id: dossier

        width: dossier_scroll.availableWidth - Design.Metrics.scrollBarThickness - Design.Metrics.space4
        spacing: Design.Metrics.space12

        // Battlefield & Rules Card
        Design.IronPlate {
            Layout.fillWidth: true
            implicitHeight: dossier_col.implicitHeight + Design.Metrics.space16 * 2

            ColumnLayout {
                id: dossier_col

                anchors.fill: parent
                anchors.margins: Design.Metrics.space16
                spacing: Design.Metrics.space12

                LobbySectionLabel {
                    text: qsTranslate("MultiplayerPanel", "BATTLEFIELD & RULES")
                }

                MapPreview {
                    id: lobby_preview

                    objectName: "multiplayerPreview"
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(width, Math.max(Design.A11y.scaled(180), Math.round(dossier_scroll.panel_height * 0.26)))
                    map_path: lobby.lobby_map_path
                    player_configs: lobby.preview_configs
                    bases: lobby.map_bases
                    bases_interactive: lobby.map_bases.length > 1
                    base_owners: lobby.base_owners
                    focused_base_key: lobby.focused_seat ? (lobby.focused_seat.base || "") : ""
                    placing: lobby.focused_seat ? lobby.seat_summary(lobby.focused_seat) : null
                    onBase_activated: key => lobby.claim_base(key)
                }

                LobbyCaption {
                    Layout.fillWidth: true
                    visible: lobby.map_bases.length > 1
                    font.pixelSize: Design.Typography.caption
                    text: lobby.hosting ? qsTranslate("MultiplayerPanel", "Pick a side in the roster, then click a base on the map to place it.") : qsTranslate("MultiplayerPanel", "Click a free base on the map to place your army.")
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Design.Metrics.space4

                    LobbyFieldLabel {
                        text: qsTranslate("MultiplayerPanel", "MAP")
                    }

                    Label {
                        visible: !lobby.hosting
                        Layout.fillWidth: true
                        text: lobby.map_name
                        color: Design.Theme.textPrimary
                        font.family: Design.Typography.displayFamily
                        font.pixelSize: Design.Typography.bodyLarge
                        font.bold: true
                        elide: Text.ElideRight
                    }

                    Design.IronDropdown {
                        visible: lobby.hosting
                        Layout.fillWidth: true
                        accessibleName: qsTranslate("MultiplayerPanel", "Battlefield")
                        model: lobby.maps
                        currentIndex: lobby.map_index
                        labelFor: function (data) {
                            return data ? data.name : "";
                        }
                        displayText: lobby.map_name
                        onActivated: function (index) {
                            lobby.session.set_map(lobby.maps[index].path);
                        }
                    }

                    LobbyCaption {
                        Layout.fillWidth: true
                        visible: text.length > 0
                        font.pixelSize: Design.Typography.caption
                        maximumLineCount: 2
                        elide: Text.ElideRight
                        text: lobby.lobby_map_entry ? (lobby.lobby_map_entry.description || "") : ""
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Design.Metrics.space4

                    LobbyFieldLabel {
                        text: qsTranslate("MultiplayerPanel", "STARTING TREASURY")
                    }

                    Label {
                        visible: !lobby.hosting
                        text: dossier_scroll.gold_label(lobby.starting_gold)
                        color: Design.Theme.focus
                        font.pixelSize: Design.Typography.body
                        font.bold: true
                    }

                    Design.IronDropdown {
                        visible: lobby.hosting
                        Layout.fillWidth: true
                        accessibleName: qsTranslate("MultiplayerPanel", "Starting gold")
                        model: dossier_scroll.gold_choices
                        currentIndex: dossier_scroll.gold_choices.indexOf(lobby.starting_gold)
                        labelFor: function (data) {
                            return dossier_scroll.gold_label(data);
                        }
                        displayText: dossier_scroll.gold_label(lobby.starting_gold)
                        onActivated: function (index) {
                            lobby.session.set_starting_gold(dossier_scroll.gold_choices[index]);
                        }
                    }
                }
            }
        }
    }
}
