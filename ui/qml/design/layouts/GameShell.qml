import QtQuick 2.15
import ".." as Design

Item {
    id: root

    property string faction: ""

    onFactionChanged: Design.FactionTheme.activeFaction = faction

    Rectangle {
        anchors.fill: parent
        color: Design.Theme.night
    }
}
