import QtQuick 2.15
import ".." as Design

Item {
    id: root

    property string faction: ""

    onFactionChanged: Design.FactionTheme.activeFaction = faction

    Rectangle {
        anchors.fill: parent
        color: Design.Theme.backgroundDeep
        gradient: Gradient {
            GradientStop {
                position: 0.0
                color: Design.Theme.backgroundRaised
            }
            GradientStop {
                position: 1.0
                color: Design.Theme.backgroundDeep
            }
        }
    }
}
