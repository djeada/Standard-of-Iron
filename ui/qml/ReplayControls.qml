import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import StandardOfIron.Core 1.0
import StandardOfIron.Design 1.0 as Design

Design.IronPanel {
    id: root

    required property var engine
    required property var replay
    required property bool paused
    property var playback: ({})
    signal pause_requested
    signal seek_requested(real tick)
    signal exit_requested

    function refresh() {
        playback = replay.status();
        if (!timeline.pressed)
            timeline.value = playback.tick || 0;
    }

    objectName: "replayControls"
    height: controls.implicitHeight + contentPadding * 2
    // What was recorded is read, like a dispatch.
    paper: true
    accessibleName: qsTr("Replay controls")
    onVisibleChanged: {
        if (visible)
            refresh();
    }

    Timer {
        interval: 150
        repeat: true
        running: root.visible
        onTriggered: root.refresh()
    }

    ColumnLayout {
        id: controls

        anchors.fill: parent
        spacing: Design.Metrics.space4

        RowLayout {
            Layout.fillWidth: true
            spacing: Design.Metrics.space8

            Label {
                text: qsTr("Tick %1 / %2").arg(root.playback.tick || 0).arg(root.playback.last_tick || 0)
                color: Design.Theme.ink
            }

            Slider {
                id: timeline

                objectName: "replayTimeline"
                Layout.fillWidth: true
                to: root.playback.last_tick || 1
                stepSize: 1
                enabled: (root.playback.last_tick || 0) > 0
                Accessible.name: qsTr("Replay position")
                onPressedChanged: {
                    if (!pressed && Math.round(value) !== root.playback.tick)
                        root.seek_requested(Math.round(value));
                }
                onMoved: {
                    if (!pressed)
                        root.seek_requested(Math.round(value));
                }
            }
        }

        Flow {
            Layout.fillWidth: true
            spacing: Design.Metrics.space8

            Design.IronButton {
                objectName: "replayPauseButton"
                text: root.paused ? qsTr("Play") : qsTr("Pause")
                enabled: !root.playback.finished && !root.playback.error
                onClicked: root.pause_requested()
            }

            Design.IronButton {
                text: qsTr("Rewind")
                enabled: (root.playback.tick || 0) > 0
                onClicked: root.seek_requested(0)
            }

            Design.IronDropdown {
                accessibleName: qsTr("Playback speed")
                model: GameSpeeds.labels()
                currentIndex: GameSpeeds.index_of(root.engine.time_scale)
                onActivated: function (index) {
                    root.engine.set_game_speed(GameSpeeds.options[index]);
                }
            }

            Design.IronButton {
                text: root.replay.following_view ? qsTr("Free camera") : qsTr("Follow recorded view")
                visible: !!root.playback.has_view
                onClicked: root.replay.set_following_view(!root.replay.following_view)
            }

            Design.IronButton {
                objectName: "exitReplayButton"
                text: qsTr("Exit playback")
                onClicked: root.exit_requested()
            }
        }

        Label {
            Layout.fillWidth: true
            visible: text.length > 0
            text: root.playback.error || (root.playback.finished ? (root.playback.recovered ? qsTr("Reached the last complete tick") : qsTr("Playback complete")) : !root.playback.has_view ? qsTr("Free camera · no recorded view") : "")
            wrapMode: Text.WordWrap
            color: root.playback.error ? Design.Theme.rubric : Design.Theme.inkMuted
        }
    }
}
