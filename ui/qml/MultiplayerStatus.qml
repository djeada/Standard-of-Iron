import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import StandardOfIron.Design 1.0 as Design

// What a shared match is waiting for, shown over the battle only while there is
// something to say.
Item {
    id: root

    required property var session

    readonly property var info: session ? session.state : ({})
    readonly property string phase: info.phase || "idle"
    readonly property bool ended: phase === "ended"
    readonly property bool has_warning: ended || info.desync_tick >= 0 || has_disconnected_player
    readonly property bool has_disconnected_player: {
        var players = info.players || [];
        for (var i = 0; i < players.length; ++i) {
            if (!players[i].connected)
                return true;
        }
        return false;
    }

    readonly property string headline: {
        if (ended)
            return qsTr("Match Ended");
        if (info.desync_tick >= 0)
            return qsTr("Synchronization Notice");
        if (has_disconnected_player)
            return qsTr("Connection Interrupted");
        if (info.waiting)
            return qsTr("Synchronizing Commanders");
        if (info.paused)
            return qsTr("Battle Paused");
        return qsTr("Pause Requested");
    }

    readonly property var lines: {
        if (ended)
            return [info.error || qsTr("The match is over.")];
        if (phase !== "playing")
            return [];
        var result = [];
        var asking = [];
        var players = info.players || [];
        for (var i = 0; i < players.length; ++i) {
            var player = players[i];
            if (!player.connected)
                result.push(qsTr("%1 lost the connection. Their seat is kept.").arg(player.name));
            else if (player.wants_pause && player.owner !== info.seat)
                asking.push(player.name);
        }
        if (info.desync_tick >= 0)
            result.push(qsTr("A player's game no longer agreed with yours and left the match."));
        if (info.waiting)
            result.push(qsTr("Waiting for every player to load…"));
        else if (info.paused)
            result.push(qsTr("The match resumes when any commander unpauses."));
        else if (info.pause_vote)
            result.push(qsTr("You asked to pause. Waiting for the other players."));
        else if (asking.length > 0)
            result.push(qsTr("%1 asks to pause. Press Pause to agree.").arg(asking.join(", ")));
        return result;
    }

    signal rejoin_requested
    signal leave_requested

    objectName: "multiplayerStatus"
    visible: lines.length > 0
    implicitWidth: panel.width
    implicitHeight: panel.height

    Design.IronPanel {
        id: panel

        width: Design.A11y.scaled(480)
        height: column.implicitHeight + Design.Metrics.space16 * 2
        raised: true
        translucent: true
        contentPadding: 0
        border.color: root.has_warning ? Design.Theme.warning : Design.Theme.borderStrong

        // Left status accent stripe
        Rectangle {
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: 4
            radius: 2
            color: root.ended ? Design.Theme.danger : (root.has_warning ? Design.Theme.warning : Design.Theme.accent)
        }

        ColumnLayout {
            id: column

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.leftMargin: Design.Metrics.space24
            anchors.rightMargin: Design.Metrics.space16
            anchors.topMargin: Design.Metrics.space16
            spacing: Design.Metrics.space8

            RowLayout {
                Layout.fillWidth: true
                spacing: Design.Metrics.space8

                Rectangle {
                    width: 8
                    height: 8
                    radius: 4
                    color: root.ended ? Design.Theme.danger : (root.has_warning ? Design.Theme.warning : Design.Theme.accent)
                }

                Label {
                    Layout.fillWidth: true
                    text: root.headline.toUpperCase()
                    color: root.ended ? Design.Theme.danger : (root.has_warning ? Design.Theme.warning : Design.Theme.focus)
                    font.family: Design.Typography.family
                    font.pixelSize: Design.Typography.scaled(11)
                    font.bold: true
                    font.letterSpacing: 1.6
                }
            }

            Repeater {
                model: root.lines

                delegate: Label {
                    required property string modelData

                    Layout.fillWidth: true
                    text: modelData
                    textFormat: Text.PlainText
                    color: Design.Theme.textPrimary
                    font.family: Design.Typography.family
                    font.pixelSize: Design.Typography.label
                    wrapMode: Text.WordWrap
                }
            }

            RowLayout {
                Layout.alignment: Qt.AlignRight
                Layout.topMargin: Design.Metrics.space4
                visible: root.ended
                spacing: Design.Metrics.space8

                Design.IronButton {
                    visible: root.info.can_rejoin === true
                    text: qsTr("Rejoin Battle")
                    tone: "primary"
                    onClicked: root.rejoin_requested()
                }

                Design.IronButton {
                    text: qsTr("Leave Match")
                    tone: "secondary"
                    onClicked: root.leave_requested()
                }
            }
        }
    }
}
