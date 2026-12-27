import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// Words in limewash, written straight over the field: beside the pointer, beside a
// building site, over the wall.
Text {
    property bool refused: false

    color: refused ? "#ffd0bd" : Design.Theme.limewash
    style: Text.Outline
    styleColor: Design.Theme.limewashEdge
    font.family: Design.Typography.family
    font.pixelSize: Design.Typography.label
    font.bold: true
}
