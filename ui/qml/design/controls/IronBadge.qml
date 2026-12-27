import QtQuick 2.15
import ".." as Design


// A word beside a name, in the colour of what it says.
Text {
    id: root

    property color tone: Design.Theme.rubric
    property alias pixelSize: root.font.pixelSize

    textFormat: Text.PlainText
    color: tone
    font.family: Design.Typography.family
    font.pixelSize: Design.Typography.caption
    font.weight: Design.Typography.bold
    verticalAlignment: Text.AlignVCenter
}
