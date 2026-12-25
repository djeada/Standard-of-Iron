import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// Words in limewash, written straight over the field: beside the pointer, beside a
// building site, over the wall.
Text {
    property bool refused: false

    color: refused ? "#ffd0bd" : "#fbf4e2"
    style: Text.Outline
    styleColor: "#c02a1810"
    font.family: Design.Typography.family
    font.pixelSize: Design.Typography.label
    font.bold: true
}
