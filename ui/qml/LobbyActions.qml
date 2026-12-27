import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design

RowLayout {
    id: root

    required property LobbyModel lobby
    readonly property bool in_lobby: lobby.phase === "lobby"
    readonly property string guidance: {
        if (!lobby.hosting)
            return lobby.ready ? qsTranslate("MultiplayerPanel", "You are ready. Waiting for the host to launch the battle.") : qsTranslate("MultiplayerPanel", "Choose your nation above, then mark yourself Ready.");
        if (lobby.can_start)
            return qsTranslate("MultiplayerPanel", "All forces are ready for deployment.");
        if (lobby.info.waiting_for_ready === true && !lobby.ready)
            return qsTranslate("MultiplayerPanel", "Mark yourself Ready when the battle is set up as you want it.");
        return lobby.info.blocker || "";
    }

    Layout.fillWidth: true
    visible: root.in_lobby || lobby.info.can_rejoin === true
    spacing: Design.Metrics.space16

    // Live readiness / blocker guidance
    RowLayout {
        Layout.fillWidth: true
        spacing: Design.Metrics.space8
        visible: root.in_lobby

        Rectangle {
            implicitWidth: 10
            implicitHeight: 10
            radius: 5
            color: {
                if (lobby.hosting)
                    return lobby.can_start ? Design.Theme.success : Design.Theme.warning;
                return lobby.ready ? Design.Theme.success : Design.Theme.accent;
            }
        }

        LobbyCaption {
            Layout.fillWidth: true
            color: (lobby.hosting && lobby.can_start) ? Design.Theme.success : Design.Theme.textSecondary
            text: root.guidance
        }
    }

    Design.IronButton {
        objectName: "multiplayerReadyButton"
        visible: root.in_lobby
        implicitHeight: Design.Metrics.controlHeight + 6
        implicitWidth: 180
        text: lobby.ready ? qsTranslate("MultiplayerPanel", "Cancel Ready") : qsTranslate("MultiplayerPanel", "Mark Ready")
        tone: lobby.ready ? "secondary" : "primary"
        onClicked: lobby.session.set_ready(!lobby.ready)
    }

    Design.IronButton {
        objectName: "multiplayerStartButton"
        visible: root.in_lobby && lobby.hosting
        implicitHeight: Design.Metrics.controlHeight + 6
        implicitWidth: 200
        text: qsTranslate("MultiplayerPanel", "Start Battle")
        tone: "primary"
        enabled: lobby.can_start
        onClicked: lobby.session.start()
    }

    Design.IronButton {
        visible: lobby.info.can_rejoin === true
        implicitHeight: Design.Metrics.controlHeight + 6
        text: qsTranslate("MultiplayerPanel", "Rejoin Battle")
        tone: "primary"
        onClicked: lobby.session.rejoin()
    }
}
