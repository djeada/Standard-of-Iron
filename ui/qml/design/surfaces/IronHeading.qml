import QtQuick 2.15
import ".." as Design

// The title and its standard share a baseline on every page. Fit the letters
// inside the space left by the actions, especially with larger UI scales.
Item {
    id: root

    property string text: ""
    property int pixelSize: Design.Typography.title
    property int padding: Math.round(root.pixelSize * 0.40)
    property alias label: caption
    property alias captionObjectName: caption.objectName

    implicitHeight: Math.round(root.pixelSize * 1.62)
    implicitWidth: caption.implicitWidth + root.padding + standard.width
    Accessible.role: Accessible.Heading
    Accessible.name: root.text

    Design.IronStandard {
        id: standard

        anchors.left: parent.left
        anchors.verticalCenter: parent.verticalCenter
        height: parent.height
        width: Math.round(height * 0.8)
    }

    Text {
        id: caption

        anchors.left: standard.right
        anchors.leftMargin: root.padding
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        anchors.verticalCenterOffset: Math.round(root.pixelSize * 0.03)
        text: root.text
        color: Design.Theme.textPrimary
        style: Design.Theme.highContrast ? Text.Normal : Text.Raised
        styleColor: Qt.alpha(Design.Theme.backgroundDeep, 0.9)
        font.family: Design.Typography.titleFamily
        font.pixelSize: root.pixelSize
        font.weight: Design.Typography.bold
        font.capitalization: Font.AllUppercase
        font.letterSpacing: Design.Typography.trackingTitle
        font.hintingPreference: Design.Typography.titleHinting
        font.kerning: true
        fontSizeMode: Text.HorizontalFit
        minimumPixelSize: Math.min(root.pixelSize, Design.Typography.minimumSize)
        elide: Text.ElideRight
        Accessible.ignored: true
    }
}
