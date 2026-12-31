import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// Two spear points flank a name. On stone they only take up space the letters
// have left over. Field labels can give them room without shrinking the text.
Lime {
    id: label

    property bool carved: false
    property bool adorned: true
    readonly property int em: font.pixelSize
    readonly property real fullWidth: implicitWidth + 2 * em
    readonly property int margin: Math.floor((width - contentWidth) / 2)
    readonly property bool flanked: adorned && margin >= 0.8 * em && text !== "" && lineCount === 1 && !truncated

    textFormat: Text.PlainText
    horizontalAlignment: Text.AlignHCenter
    width: fullWidth
    font.family: carved ? Design.Typography.family : Design.Typography.displayFamily
    style: carved ? Text.Raised : Text.Outline
    styleColor: carved ? Qt.alpha(Design.Theme.limewash, 0.55) : Design.Theme.limewashEdge

    component Spear: Rectangle {
        required property int side

        visible: label.flanked
        anchors.verticalCenter: parent.verticalCenter
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.horizontalCenterOffset: side * Math.round(label.contentWidth / 2 + label.em * 0.35 + width / 2)
        width: Math.max(0, Math.min(label.em, label.margin - Math.ceil(label.em * 0.5)))
        height: Math.max(1, Math.round(label.em / 14)) + 2 * border.width
        color: label.carved ? Qt.alpha(label.color, 0.7) : Design.Theme.ochre
        border.width: label.carved ? 0 : 1
        border.color: Design.Theme.limewashEdge

        Rectangle {
            anchors.centerIn: parent
            anchors.horizontalCenterOffset: -parent.side * Math.floor(parent.width / 2)
            width: Math.max(3, Math.round(label.em * 0.2)) + 2 * border.width
            height: width
            rotation: 45
            color: parent.color
            border.width: parent.border.width
            border.color: parent.border.color
        }
    }

    Spear {
        side: -1
    }
    Spear {
        side: 1
    }
}
