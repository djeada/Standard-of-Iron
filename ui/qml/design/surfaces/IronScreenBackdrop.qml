import QtQuick 2.15
import ".." as Design

// What a full-window screen stands on. Out of a battle that is the camp at
// night, dimmed until the frame in front of it reads first; over a running
// battle it is a scrim, so the field stays in view behind the panel. Either
// way the screen keeps the clicks and the wheel from reaching what is below.
Item {
    id: root

    property url art: ""
    property bool overBattle: false
    property real artOpacity: 0.34

    readonly property bool showsArt: !root.overBattle && root.art.toString().length > 0 && !Design.Theme.highContrast

    anchors.fill: parent
    Accessible.ignored: true

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        hoverEnabled: true
        onWheel: function (wheel) {
            wheel.accepted = true;
        }
    }

    Rectangle {
        anchors.fill: parent
        color: root.overBattle ? Design.Theme.scrim : Design.Theme.backgroundDeep
    }

    Image {
        anchors.fill: parent
        visible: root.showsArt
        source: root.showsArt ? root.art : ""
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        smooth: true
        mipmap: false
        opacity: root.artOpacity
    }

    Rectangle {
        anchors.fill: parent
        visible: root.showsArt

        gradient: Gradient {
            GradientStop {
                position: 0
                color: Qt.alpha(Design.Theme.backgroundDeep, 0.72)
            }

            GradientStop {
                position: 0.45
                color: Qt.alpha(Design.Theme.backgroundDeep, 0.84)
            }

            GradientStop {
                position: 1
                color: Qt.alpha(Design.Theme.backgroundDeep, 0.97)
            }
        }
    }
}
