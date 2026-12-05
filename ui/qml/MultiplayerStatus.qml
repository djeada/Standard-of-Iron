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
            result.push(qsTr("Paused. The match resumes when anyone unpauses."));
        else if (info.pause_vote)
            result.push(qsTr("You asked to pause. Waiting for the other players."));
        else if (asking.length > 0)
            result.push(qsTr("%1 asks to pause. Pause to agree.").arg(asking.join(", ")));
        return result;
    }

    signal rejoin_requested
    signal leave_requested

    objectName: "multiplayerStatus"
    visible: lines.length > 0
    implicitWidth: panel.width
    implicitHeight: panel.height

    Rectangle {
        id: panel

        width: 520
        height: column.implicitHeight + Design.Metrics.space12 * 2
        color: Design.Theme.panelIron
        border.color: root.ended ? Design.Theme.warning : Design.Theme.borderStrong
        radius: Design.Metrics.radiusSmall

        ColumnLayout {
            id: column

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: Design.Metrics.space12
            spacing: Design.Metrics.space4

            Repeater {
                model: root.lines

                delegate: Label {
                    required property string modelData

                    Layout.fillWidth: true
                    text: modelData
                    textFormat: Text.PlainText
                    color: Design.Theme.textPrimary
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                }
            }

            RowLayout {
                Layout.alignment: Qt.AlignHCenter
                visible: root.ended
                spacing: Design.Metrics.space8

                Design.IronButton {
                    visible: root.info.can_rejoin === true
                    text: qsTr("Rejoin")
                    tone: "primary"
                    onClicked: root.rejoin_requested()
                }

                Design.IronButton {
                    text: qsTr("Leave match")
                    onClicked: root.leave_requested()
                }
            }
        }
    }
}
