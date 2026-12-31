import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design

GridLayout {
    id: root

    required property LobbyModel lobby
    required property bool compact
    property string copied_address: ""
    signal chat_dismissed

    function copy_invite(text) {
        if (!lobby.session || !text)
            return;
        if (lobby.session.copy_to_clipboard)
            lobby.session.copy_to_clipboard(text);
        copied_address = text;
        copy_reset_timer.restart();
    }

    Timer {
        id: copy_reset_timer
        interval: 2200
        repeat: false
        onTriggered: root.copied_address = ""
    }

    Layout.fillWidth: root.compact
    Layout.fillHeight: !root.compact
    Layout.preferredWidth: root.compact ? -1 : Design.A11y.scaled(300)
    Layout.maximumWidth: root.compact ? Number.POSITIVE_INFINITY : Design.A11y.scaled(320)
    Layout.preferredHeight: root.compact ? Design.A11y.scaled(190) : -1
    columns: root.compact ? 2 : 1
    columnSpacing: Design.Metrics.space16
    rowSpacing: Design.Metrics.space12

    // Invite / Connection Card
    Design.IronWell {
        Layout.fillWidth: true
        Layout.alignment: Qt.AlignTop
        implicitHeight: invite_col.implicitHeight + Design.Metrics.space16 * 2

        ColumnLayout {
            id: invite_col
            anchors.fill: parent
            anchors.margins: Design.Metrics.space16
            spacing: Design.Metrics.space8

            RowLayout {
                Layout.fillWidth: true

                LobbySectionLabel {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    text: lobby.hosting ? qsTranslate("MultiplayerPanel", "INVITE COMMANDERS") : qsTranslate("MultiplayerPanel", "CONNECTION")
                }

                Design.IronBadge {
                    text: qsTranslate("MultiplayerPanel", "PORT %1").arg(lobby.info.port || 0)
                    tone: lobby.hosting ? Design.Theme.rubric : Design.Theme.success
                }
            }

            LobbyCaption {
                Layout.fillWidth: true
                visible: lobby.hosting
                font.pixelSize: Design.Typography.caption
                text: qsTranslate("MultiplayerPanel", "Share an address below with players on your network:")
            }

            Repeater {
                model: lobby.hosting ? (lobby.info.local_addresses || []) : []

                delegate: Design.IronWell {
                    required property string modelData
                    readonly property string full_invite: modelData + ":" + String(lobby.info.port || 0)
                    readonly property bool is_copied: root.copied_address === full_invite

                    Layout.fillWidth: true
                    implicitHeight: Design.Metrics.controlHeight
                    ruled: true
                    edge: is_copied ? Design.Theme.success : Design.Theme.line
                    edgeWidth: is_copied ? Design.Metrics.borderFocus : Design.Metrics.borderThin

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Design.Metrics.space4
                        anchors.rightMargin: Design.Metrics.space4
                        spacing: Design.Metrics.space4

                        Label {
                            Layout.fillWidth: true
                            text: full_invite
                            color: Design.Theme.ink
                            font.family: Design.Typography.family
                            font.pixelSize: Design.Typography.caption
                            fontSizeMode: Text.HorizontalFit
                            minimumPixelSize: Design.Typography.minimumSize
                            elide: Text.ElideRight
                        }

                        Design.IronButton {
                            implicitWidth: contentItem.implicitWidth + leftPadding + rightPadding
                            leftPadding: Design.Metrics.space8
                            rightPadding: Design.Metrics.space8
                            implicitHeight: Design.Metrics.compactControlHeight + 2
                            text: is_copied ? qsTranslate("MultiplayerPanel", "Copied") : qsTranslate("MultiplayerPanel", "Copy")
                            tone: is_copied ? "primary" : "secondary"
                            onClicked: root.copy_invite(full_invite)
                        }
                    }
                }
            }

            LobbyCaption {
                Layout.fillWidth: true
                visible: !lobby.hosting
                font.pixelSize: Design.Typography.caption
                text: qsTranslate("MultiplayerPanel", "Connected to %1 on port %2.").arg(lobby.info.address || qsTranslate("MultiplayerPanel", "host")).arg(lobby.info.port || 0)
            }
        }
    }

    Design.IronWell {
        Layout.fillWidth: true
        Layout.fillHeight: true

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: Design.Metrics.space12
            spacing: Design.Metrics.space8

            LobbySectionLabel {
                text: qsTranslate("MultiplayerPanel", "WAR COUNCIL CHAT")
            }

            ChatPanel {
                objectName: "multiplayerChat"
                Layout.fillWidth: true
                Layout.fillHeight: true
                session: lobby.session
                // Esc leaves the message line, not the lobby.
                onDismissed: root.chat_dismissed()
            }
        }
    }
}
