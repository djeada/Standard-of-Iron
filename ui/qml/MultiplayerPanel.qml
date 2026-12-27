import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design

FocusScope {
    id: root

    required property var session
    required property var setup
    readonly property alias phase: lobby_model.phase
    readonly property alias hosting: lobby_model.hosting
    readonly property alias ready_human_count: lobby_model.ready_human_count
    property alias focused_owner: lobby_model.focused_owner
    readonly property bool shallow: height < Design.A11y.scaled(820)
    readonly property bool compact: width < Design.A11y.scaled(980)
    readonly property bool narrow: width < Design.A11y.scaled(720)
    readonly property int frame_margin: Math.max(Design.Metrics.space12, Math.min(Design.Metrics.space32, Math.round(Math.min(width, height) * 0.032)))

    signal cancelled

    LobbyModel {
        id: lobby_model

        session: root.session
        setup: root.setup
    }

    function claim_base(key) {
        lobby_model.claim_base(key);
    }

    function leave() {
        if (session && phase !== "idle")
            session.leave();
        else
            cancelled();
    }

    objectName: "multiplayerPanel"
    onVisibleChanged: {
        if (visible && setup) {
            setup.refresh_maps();
            if (phase === "idle")
                connection.focus_name();
        }
    }
    Keys.onEscapePressed: root.leave()

    Design.IronScreenBackdrop {
        art: StyleGuide.backdrops[1]
        z: -2
    }

    Design.IronScreenFrame {
        id: frame

        anchors.centerIn: parent
        width: Math.min(parent.width - root.frame_margin * 2, Design.A11y.scaled(1240))
        height: Math.min(parent.height - root.frame_margin * 2, Design.A11y.scaled(860))
        framePadding: root.shallow ? Design.Metrics.space16 : Design.Metrics.space24
        accessibleName: qsTr("Multiplayer")

        ColumnLayout {
            anchors.fill: parent
            spacing: root.shallow ? Design.Metrics.space8 : Design.Metrics.space16

            Design.IronScreenHeader {
                Layout.fillWidth: true
                title: root.phase === "lobby" ? lobby_model.map_name : qsTr("Multiplayer")
                subtitle: {
                    if (root.phase === "lobby")
                        return lobby_model.hosting ? qsTr("You are hosting this battle.") : qsTr("You have joined this battle.");
                    if (root.phase === "idle")
                        return qsTr("Host a war room or join a commander over LAN or direct IP. All players must run the same version and OS.");
                    return "";
                }
                compact: root.narrow
                showSubtitle: true

                // Commander callsign badge in lobby
                Design.IronWell {
                    visible: root.phase === "lobby" && lobby_model.local_seat && lobby_model.local_seat.name
                    Layout.alignment: Qt.AlignTop
                    implicitWidth: callsign_row.implicitWidth + Design.Metrics.space16 * 2
                    implicitHeight: Design.Metrics.controlHeight

                    RowLayout {
                        id: callsign_row
                        anchors.centerIn: parent
                        spacing: Design.Metrics.space8

                        Label {
                            text: qsTr("COMMANDER")
                            color: Design.Theme.inkFaint
                            font.pixelSize: Design.Typography.scaled(10)
                            font.bold: true
                            font.letterSpacing: 1.2
                        }

                        Label {
                            text: lobby_model.local_seat ? (lobby_model.local_seat.name || "") : ""
                            color: Design.Theme.ink
                            font.family: Design.Typography.displayFamily
                            font.pixelSize: Design.Typography.label
                            font.bold: true
                        }
                    }
                }

                Design.IronButton {
                    objectName: "multiplayerBackButton"
                    Layout.alignment: Qt.AlignTop
                    text: root.phase === "idle" ? qsTr("← Back") : qsTr("Leave Lobby")
                    tone: "secondary"
                    onClicked: root.leave()
                }
            }

            // ── ERROR ALERT BANNER ─────────────────────────────────────
            Design.IronWell {
                Layout.fillWidth: true
                visible: (lobby_model.info.error || "").length > 0
                implicitHeight: error_row.implicitHeight + Design.Metrics.space12 * 2
                ruled: true
                edge: Design.Theme.danger
                edgeWidth: Design.Metrics.borderFocus

                RowLayout {
                    id: error_row
                    anchors.fill: parent
                    anchors.margins: Design.Metrics.space12
                    spacing: Design.Metrics.space12

                    Label {
                        text: "!"
                        color: Design.Theme.danger
                        font.pixelSize: Design.Typography.bodyLarge
                        font.bold: true
                    }

                    Label {
                        objectName: "multiplayerError"
                        Layout.fillWidth: true
                        text: lobby_model.info.error || ""
                        textFormat: Text.PlainText
                        color: Design.Theme.ink
                        font.pixelSize: Design.Typography.label
                        wrapMode: Text.WordWrap
                    }
                }
            }

            MultiplayerConnect {
                id: connection

                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: root.phase === "idle"
                session: root.session
                maps: lobby_model.maps
                compact: root.compact
                narrow: root.narrow
                shallow: root.shallow
            }

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: root.phase === "connecting" || root.phase === "starting"

                Design.IronWell {
                    anchors.centerIn: parent
                    width: Math.min(parent.width, Design.A11y.scaled(480))
                    height: status_card_col.implicitHeight + Design.Metrics.space32 * 2

                    ColumnLayout {
                        id: status_card_col
                        anchors.centerIn: parent
                        width: parent.width - Design.Metrics.space32 * 2
                        spacing: Design.Metrics.space16

                        Label {
                            Layout.alignment: Qt.AlignHCenter
                            text: root.phase === "connecting" ? "◈" : "⚔"
                            color: Design.Theme.rubric
                            font.pixelSize: Design.Typography.glyph

                            SequentialAnimation on opacity  {
                                running: (root.phase === "connecting" || root.phase === "starting") && Design.Motion.allowAmbientLoops
                                loops: Animation.Infinite

                                NumberAnimation {
                                    from: 0.35
                                    to: 1.0
                                    duration: 900
                                    easing.type: Easing.InOutSine
                                }

                                NumberAnimation {
                                    from: 1.0
                                    to: 0.35
                                    duration: 900
                                    easing.type: Easing.InOutSine
                                }
                            }
                        }

                        LobbyHeading {
                            Layout.alignment: Qt.AlignHCenter
                            text: root.phase === "connecting" ? qsTr("Connecting to War Room…") : qsTr("Marshaling Forces…")
                        }

                        LobbyCaption {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            text: root.phase === "connecting" ? qsTr("Reaching %1 on port %2").arg(lobby_model.info.address || "").arg(lobby_model.info.port || 0) : qsTr("Synchronizing battlefield %1 with all commanders.").arg(lobby_model.map_name)
                        }
                    }
                }
            }

            // ── PHASE 3: LOBBY WAR TABLE (BATTLEFIELD, ROSTER, CHAT) ───
            GridLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: root.phase === "lobby"
                columns: root.compact ? 1 : 2
                columnSpacing: Design.Metrics.space16
                rowSpacing: Design.Metrics.space12

                ScrollView {
                    id: lobby_scroll

                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    contentWidth: availableWidth
                    contentHeight: lobby_grid.height
                    ScrollBar.vertical: Design.IronScrollBar {
                        parent: lobby_scroll
                        x: lobby_scroll.mirrored ? 0 : lobby_scroll.width - width
                        y: lobby_scroll.topPadding
                        height: lobby_scroll.availableHeight
                    }

                    GridLayout {
                        id: lobby_grid

                        width: lobby_scroll.availableWidth
                        height: root.compact ? implicitHeight : lobby_scroll.availableHeight
                        columns: root.compact ? 1 : 2
                        columnSpacing: Design.Metrics.space16
                        rowSpacing: Design.Metrics.space16

                        LobbyBattlefield {
                            lobby: lobby_model
                            compact: root.compact
                            panel_height: root.height
                        }

                        LobbyRoster {
                            lobby: lobby_model
                            compact: root.compact
                        }
                    }
                }

                LobbyCouncil {
                    lobby: lobby_model
                    compact: root.compact
                    onChat_dismissed: root.forceActiveFocus()
                }
            }

            Rectangle {
                Layout.fillWidth: true
                visible: actions.visible
                height: 1
                color: Design.Theme.lineFaint
                opacity: 0.85
            }

            LobbyActions {
                id: actions
                lobby: lobby_model
            }
        }
    }
}
