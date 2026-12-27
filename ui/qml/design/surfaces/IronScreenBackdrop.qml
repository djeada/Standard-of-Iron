import QtQuick 2.15
import ".." as Design

// What lies behind a page: a painting of the war, or the battle that waits.
Item {
    id: root

    property url art: ""
    property bool overBattle: false
    property real artOpacity: 1

    readonly property bool showsArt: !root.overBattle && root.art.toString().length > 0 && !Design.Theme.highContrast

    anchors.fill: parent
    clip: true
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
        color: root.overBattle && !Design.Theme.highContrast ? Qt.alpha(Design.Theme.night, 0.45) : Design.Theme.night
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

    // The painting steps back behind what is written before it.
    Rectangle {
        anchors.fill: parent
        visible: root.showsArt
        color: Design.Theme.night
        opacity: 0.42
    }
}
