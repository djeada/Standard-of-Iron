import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

Design.IronPlate {
    required property int edgeSize
    property color tone: "transparent"

    anchors.fill: parent
    fill: Design.Theme.backgroundRaised
    fillOpacity: 0.9
    chamfer: Design.Metrics.chamferSmall
    edge: tone
    edgeWidth: tone.a > 0 ? Math.max(1, edgeSize) : 0
}
