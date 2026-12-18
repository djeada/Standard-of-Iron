import QtQuick 2.15
import ".." as Design

// Keep the skyline at the head of the page and let it fade into the reading
// area. Over a live game the same space is occupied by the paused battlefield.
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
        color: root.overBattle && !Design.Theme.highContrast ? Qt.alpha(Design.Theme.backgroundDeep, 0.90) : Design.Theme.backgroundDeep
    }

    Image {
        y: -Math.round(height * 0.14)
        height: parent.height
        width: parent.width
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
                color: Qt.alpha(Design.Theme.backgroundDeep, 0.13)
            }
            GradientStop {
                position: 0.09
                color: Qt.alpha(Design.Theme.backgroundDeep, 0.47)
            }
            GradientStop {
                position: 0.21
                color: Qt.alpha(Design.Theme.backgroundDeep, 0.89)
            }
            GradientStop {
                position: 0.55
                color: Qt.alpha(Design.Theme.backgroundDeep, 0.95)
            }
            GradientStop {
                position: 0.85
                color: Design.Theme.backgroundDeep
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        visible: root.showsArt
        transform: Scale {
            origin.x: root.width / 2
            xScale: Design.Icons.mirrored ? -1 : 1
        }
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop {
                position: 0
                color: Qt.alpha(Design.Theme.backgroundDeep, 0.84)
            }
            GradientStop {
                position: 0.30
                color: Qt.alpha(Design.Theme.backgroundDeep, 0.61)
            }
            GradientStop {
                position: 0.72
                color: Qt.alpha(Design.Theme.backgroundDeep, 0.05)
            }
            GradientStop {
                position: 1
                color: Qt.alpha(Design.Theme.backgroundDeep, 0.47)
            }
        }
    }
}
