import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import StandardOfIron.Design 1.0 as Design

// What the players of a shared game have said, and a line to answer on. The
// lobby and the battle both show this one.
Item {
    id: root

    required property var session
    property string placeholder: qsTr("Message…")
    property string send_hint: ""

    readonly property var lines: session && session.chat ? session.chat : []
    readonly property bool input_active: input.activeFocus

    signal sent
    signal dismissed

    function focus_input() {
        input.forceActiveFocus();
    }

    function send() {
        var text = input.text.trim();
        if (text.length > 0 && session)
            session.say(text);
        input.clear();
        root.sent();
    }

    objectName: "chatPanel"
    implicitWidth: column.implicitWidth
    implicitHeight: column.implicitHeight

    ColumnLayout {
        id: column

        anchors.fill: parent
        spacing: Design.Metrics.space8

        ListView {
            id: history

            objectName: "chatHistory"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: Design.A11y.scaled(40)
            clip: true
            spacing: Design.Metrics.space4
            boundsBehavior: Flickable.StopAtBounds
            model: root.lines
            ScrollBar.vertical: Design.IronScrollBar {
            }
            // A new line replaces the model, which would otherwise show the top.
            onModelChanged: Qt.callLater(history.positionViewAtEnd)
            onHeightChanged: Qt.callLater(history.positionViewAtEnd)

            delegate: ChatLine {
                required property var modelData

                width: history.width - Design.Metrics.space12
                line: modelData
            }

            Label {
                anchors.centerIn: parent
                width: parent.width
                visible: history.count === 0
                text: qsTr("No messages yet.")
                textFormat: Text.PlainText
                horizontalAlignment: Text.AlignHCenter
                color: Design.Theme.inkFaint
                font.family: Design.Typography.family
                font.pixelSize: Design.Typography.caption
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Design.Metrics.space8

            Design.IronTextField {
                id: input

                objectName: "chatInput"
                Layout.fillWidth: true
                maximumLength: 200
                font.pixelSize: Design.Typography.label
                placeholderText: root.placeholder
                Accessible.name: qsTr("Message to the other players")
                // Consumed here so that neither key reaches the screen behind.
                Keys.onReturnPressed: root.send()
                Keys.onEnterPressed: root.send()
                Keys.onEscapePressed: root.dismissed()
            }

            Design.IronButton {
                objectName: "chatSendButton"
                text: qsTr("Send")
                tone: "secondary"
                enabled: input.text.trim().length > 0
                ToolTip.visible: hovered && root.send_hint !== ""
                ToolTip.text: root.send_hint
                ToolTip.delay: Design.Metrics.tooltipDelay
                onClicked: root.send()
            }
        }
    }
}
