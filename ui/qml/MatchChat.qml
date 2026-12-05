import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import StandardOfIron.Design 1.0 as Design

// Chat over a shared battle. Closed it shows new lines for a while and a way to
// open it; open it holds the keyboard until the message is sent or dropped.
Item {
    id: root

    required property var session
    property string shortcut_hint: ""
    property int line_lifetime: 10000
    property bool open: false

    readonly property var lines: session && session.chat ? session.chat : []
    readonly property var recent_lines: lines.slice(Math.max(0, lines.length - 5))
    property bool showing_recent: false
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

    function note_lines() {
        if (root.heard_id < 0)
            return;
        var newest = newest_id();
        if (newest > root.heard_id) {
            root.showing_recent = true;
            fade_timer.restart();
        }
        root.heard_id = newest;
    }

    objectName: "matchChat"
    implicitWidth: Design.A11y.scaled(420)
    implicitHeight: column.implicitHeight
    // What was said in the lobby is history by the time the battle shows.
    Component.onCompleted: root.heard_id = root.newest_id()
    onLinesChanged: root.note_lines()
    onVisibleChanged: {
        if (!visible)
            root.close_chat();
    }

    Timer {
        id: fade_timer

        interval: root.line_lifetime
        onTriggered: root.showing_recent = false
    }

    ColumnLayout {
        id: column

        width: parent.width
        spacing: Design.Metrics.space8

        Rectangle {
            objectName: "matchChatRecent"
            Layout.fillWidth: true
            visible: !root.open && root.showing_recent && root.recent_lines.length > 0
            implicitHeight: recent_column.implicitHeight + Design.Metrics.space8 * 2
            radius: Design.Metrics.radiusSmall
            color: Qt.rgba(Design.Theme.backgroundDeep.r, Design.Theme.backgroundDeep.g, Design.Theme.backgroundDeep.b, 0.8)

            ColumnLayout {
                id: recent_column

                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: Design.Metrics.space8
                spacing: Design.Metrics.space4

                Repeater {
                    model: root.recent_lines

                    delegate: ChatLine {
                        required property var modelData

                        Layout.fillWidth: true
                        line: modelData
                    }
                }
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
                placeholder: qsTr("Message — Enter sends, Esc closes")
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
