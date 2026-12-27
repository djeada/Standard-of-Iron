import QtQuick 2.15
import QtQuick.Controls 2.15
import ".." as Design

TabBar {
    id: root

    property var tabs: []

    padding: Design.Metrics.space2

    Connections {
        function onCurrentIndexChanged() {
            Design.UiSound.tabSwitch();
        }

        target: root
    }

    background: Item {
        Design.IronDivider {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
        }
    }

    Repeater {
        model: root.tabs

        delegate: Design.IronTab {
            required property var modelData

            text: modelData && modelData.text !== undefined ? modelData.text : modelData
        }
    }
}
