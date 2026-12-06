import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import StandardOfIron.Design 1.0 as Design

// Chat between the players over a shared battle. Closed, the newest message
// stays on screen and fresh ones are shown whole; reading back and typing take
// opening it. It sits apart from the computer commanders' portrait messages and
// looks nothing like them.
Item {
    id: root

    required property var session
    property string shortcut_hint: ""
    property int line_lifetime: 10000
    property bool in_battle: true
    property bool open: false

    readonly property var lines: session && session.chat ? session.chat : []
    // What was said in this battle; the lobby's talk is history by now.
    readonly property var battle_lines: lines.filter(line => line.id > root.history_id)
    readonly property var shown_lines: battle_lines.slice(Math.max(0, battle_lines.length - Math.max(1, Math.min(fresh_count, 3))))
    readonly property bool fresh: fresh_count > 0
    property int fresh_count: 0
    property real history_id: 0
    // Newest line already announced; negative until the first look.
    property real heard_id: -1

    signal closed

    function open_chat() {
        if (root.open)
            return;
        root.open = true;
        panel.focus_input();
    }

    function close_chat() {
        if (!root.open)
            return;
        root.open = false;
        root.closed();
    }

    function newest_id() {
        return root.lines.length > 0 ? root.lines[root.lines.length - 1].id : 0;
    }

    function start_battle() {
        root.history_id = newest_id();
        root.heard_id = root.history_id;
        root.fresh_count = 0;
        fade_timer.stop();
    }

    function note_lines() {
        if (root.heard_id < 0)
            return;
        var newest = newest_id();
        if (newest > root.heard_id) {
            root.fresh_count += newest - root.heard_id;
            fade_timer.restart();
        }
        root.heard_id = newest;
    }

    objectName: "matchChat"
    implicitWidth: Design.A11y.scaled(460)
    implicitHeight: column.implicitHeight
    Component.onCompleted: root.start_battle()
    onIn_battleChanged: {
        if (in_battle)
            root.start_battle();
    }
    onLinesChanged: root.note_lines()
    onVisibleChanged: {
        if (!visible)
            root.close_chat();
    }

    Timer {
        id: fade_timer

        interval: root.line_lifetime
        onTriggered: root.fresh_count = 0
    }

    ColumnLayout {
        id: column

        width: parent.width
        spacing: Design.Metrics.space8

        Rectangle {
            objectName: "matchChatRecent"
            Layout.fillWidth: true
            visible: !root.open && root.shown_lines.length > 0
            implicitHeight: recent_column.implicitHeight + Design.Metrics.space8 * 2
            radius: Design.Metrics.radiusSmall
            color: Qt.rgba(Design.Theme.backgroundDeep.r, Design.Theme.backgroundDeep.g, Design.Theme.backgroundDeep.b, root.fresh ? 0.88 : 0.62)
            border.width: Design.Metrics.borderThin
            border.color: root.fresh ? Design.Theme.accent : Design.Theme.borderSubtle

            ColumnLayout {
                id: recent_column

                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: Design.Metrics.space8
                spacing: Design.Metrics.space4

                Repeater {
                    model: root.shown_lines

                    delegate: ChatLine {
                        required property var modelData

                        Layout.fillWidth: true
                        line: modelData
                        single_line: !root.fresh
                    }
                }
            }

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: root.open_chat()
            }
        }

        Design.IronButton {
            objectName: "matchChatButton"
            visible: !root.open
            text: root.shortcut_hint.length > 0 ? qsTr("Chat (%1)").arg(root.shortcut_hint) : qsTr("Chat")
            tone: "secondary"
            onClicked: root.open_chat()
        }

        Design.IronPanel {
            Layout.fillWidth: true
            Layout.preferredHeight: Design.A11y.scaled(240)
            visible: root.open
            raised: true
            translucent: true
            contentPadding: 0

            // Keeps clicks and the wheel off the battlefield underneath.
            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.AllButtons
                onWheel: function (wheel) {
                    wheel.accepted = true;
                }
            }

            ChatPanel {
                id: panel

                anchors.fill: parent
                anchors.margins: Design.Metrics.space12
                session: root.session
                placeholder: qsTr("To all players — Enter sends, Esc closes")
                onSent: root.close_chat()
                onDismissed: root.close_chat()
                // A click on the battlefield takes the keyboard back.
                onInput_activeChanged: {
                    if (!input_active)
                        Qt.callLater(function () {
                                if (!panel.input_active)
                                    root.open = false;
                            });
                }
            }
        }
    }
}
