import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design

Design.IronPlate {
    required property LobbyModel lobby
    required property bool compact

    Layout.fillWidth: true
    Layout.fillHeight: true
    Layout.preferredHeight: compact ? Design.A11y.scaled(380) : -1

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Design.Metrics.space16
        spacing: Design.Metrics.space12

        ColumnLayout {
            Layout.fillWidth: true
            spacing: Design.Metrics.space4

            LobbySectionLabel {
                text: qsTranslate("MultiplayerPanel", "COMMAND ROSTER")
            }

            LobbyHeading {
                Layout.fillWidth: true
                elide: Text.ElideRight
                text: qsTranslate("MultiplayerPanel", "Forces & Alliances")
            }

            RowLayout {
                spacing: Design.Metrics.space8

                Design.IronBadge {
                    text: qsTranslate("MultiplayerPanel", "%1 / %2 SEATS").arg(lobby.filled_seat_count).arg(lobby.open_seats.length)
                    tone: Design.Theme.accent
                }

                Design.IronBadge {
                    visible: lobby.players.length > 0
                    text: qsTranslate("MultiplayerPanel", "%1 / %2 READY").arg(lobby.ready_human_count).arg(lobby.players.length)
                    tone: lobby.ready_human_count === lobby.players.length ? Design.Theme.success : Design.Theme.warning
                }
            }
        }

        ScrollView {
            id: seats_scroll

            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth
            ScrollBar.vertical: Design.IronScrollBar {
                parent: seats_scroll
                x: seats_scroll.mirrored ? 0 : seats_scroll.width - width
                y: seats_scroll.topPadding
                height: seats_scroll.availableHeight
            }

            ColumnLayout {
                width: seats_scroll.availableWidth - Design.Metrics.scrollBarThickness - Design.Metrics.space4
                spacing: Design.Metrics.space8

                Repeater {
                    model: lobby.seats.length

                    delegate: LobbySeatCard {
                        required property int index

                        Layout.fillWidth: true
                        session: lobby.session
                        seat: lobby.seats[index] || ({})
                        hosting: lobby.hosting
                        focused: !!lobby.focused_seat && lobby.focused_seat.owner === seat.owner && lobby.map_bases.length > 1
                        nations: lobby.nations
                        commanders: lobby.commander_lists[seat.nation] || []
                        taken_colors: lobby.taken_colors
                        base_name: lobby.base_name(seat.base)
                        team_count: lobby.seats.length
                        onFocus_requested: lobby.focused_owner = seat.owner
                    }
                }
            }
        }
    }
}
