import QtQuick 2.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design

Rectangle {
    required property var panel
    property bool has_farm_selected: (panel.selection_tick, (panel.production && panel.production.has_selected_type && panel.production.has_selected_type("farm")))

    width: parent.width
    height: farmContent.height + 16
    color: "transparent"
    visible: has_farm_selected

    Design.IronInlay {
        anchors.fill: parent
        rimWidth: 0
    }

    Column {
        id: farmContent

        property var farm_state: (panel.selection_tick, (panel.production && panel.production.selected_farm_state) ? panel.production.selected_farm_state() : ({
                    "has_farm": false,
                    "growth": 0,
                    "ripe": false,
                    "seconds_to_ripe": 0,
                    "cycle_seconds": 60,
                    "yield": 0,
                    "harvests": 0,
                    "claimed": false
                }))

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.margins: 8
        spacing: 8
        width: parent.width - 16

        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 6

            Image {
                id: farmHeaderIcon

                width: Design.Metrics.iconSmall
                height: width
                source: panel.unit_icon_source("farm", farmContent.farm_state.nation_id)
                fillMode: Image.PreserveAspectFit
                smooth: true
                visible: status === Image.Ready
            }

            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: farmHeaderIcon.visible ? qsTr("FARM") : Design.Icons.unitGlyph("farm") + " " + qsTr("FARM")
                color: Design.Theme.borderStrong
                font.pixelSize: Design.Typography.caption
                font.bold: true
            }
        }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("Grain ripens every %1s and a builder reaps %2 food from it").arg(Math.round(farmContent.farm_state.cycle_seconds || 0)).arg(farmContent.farm_state.yield || 0)
            color: Design.Theme.textSecondary
            font.pixelSize: Design.Typography.caption
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter
            width: parent.width
        }

        Design.IronProgressBar {
            width: parent.width - 20
            anchors.horizontalCenter: parent.horizontalCenter
            value: farmContent.farm_state.growth || 0
            fillColor: farmContent.farm_state.ripe ? Design.Theme.accent : panel.workFill
            label: farmContent.farm_state.ripe ? qsTr("Ripe") : qsTr("%1% grown \u00b7 %2s").arg(Math.round((farmContent.farm_state.growth || 0) * 100)).arg(Math.ceil(farmContent.farm_state.seconds_to_ripe || 0))
        }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: {
                if (!farmContent.farm_state.has_farm)
                    return qsTr("Select your farm to see its crop.");
                if (farmContent.farm_state.claimed)
                    return qsTr("A builder is on its way to harvest.");
                if (farmContent.farm_state.ripe)
                    return qsTr("Send a builder with Collect, or leave Auto Gather running.");
                return qsTr("Harvested %1 times so far.").arg(farmContent.farm_state.harvests || 0);
            }
            color: farmContent.farm_state.ripe ? Design.Theme.accent : Design.Theme.textPrimary
            font.pixelSize: Design.Typography.caption
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter
            width: parent.width
        }
    }
}
