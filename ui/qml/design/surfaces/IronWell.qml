import QtQuick 2.15
import ".." as Design

// A recess for content to sit in: a list, a field, a portrait, a map. The one
// sunken surface; IronInlay cuts the same well a rim's width inside a frame.
Design.IronPlate {
    fill: Design.Theme.highContrast ? Design.Theme.backgroundDeep : Qt.darker(Design.Theme.backgroundRaised, 1.15)
    recessed: true
    grain: 0
    bevel: 0
    chamfer: Design.Metrics.chamferSmall
}
