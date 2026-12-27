import QtQuick 2.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0

Rectangle {
    objectName: "boot_screen"

    anchors.fill: parent
    clip: true
    color: Design.Theme.night

    Image {
        anchors.fill: parent
        source: StyleGuide.backdrops[0]
        asynchronous: false
        fillMode: Image.PreserveAspectCrop
        horizontalAlignment: Image.AlignHCenter
        verticalAlignment: Image.AlignVCenter
    }

    Design.IronWall {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        width: words.width + 2 * Design.Metrics.space32
        height: words.height + 2 * Design.Metrics.space24
    }

    Design.IronHeading {
        id: words

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Design.Metrics.space24
        text: qsTranslate("LoadScreen", "Loading...")
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        hoverEnabled: true
    }
}
