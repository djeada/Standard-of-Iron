import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

Item {
    Design.IronShadow {
        chamfer: Design.Metrics.chamferMedium
    }

    Design.IronPlate {
        anchors.fill: parent
        fill: Design.Theme.backgroundRaised
        fillOpacity: 0.94
        chamfer: Design.Metrics.chamferMedium
    }
}
