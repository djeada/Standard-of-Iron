import QtQuick 2.15
import QtQuick.Controls 2.15
import StandardOfIron.Design 1.0 as Design

Label {
    color: Design.Theme.textSecondary
    font.family: Design.Typography.family
    font.pixelSize: Design.Typography.label
    textFormat: Text.PlainText
    wrapMode: Text.WordWrap
}
