import QtQuick 2.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0

Item {
    id: emptyHintRoot

    required property var panel
    readonly property var hs: StyleGuide.historical
    property real viewportHeight: 0
    property int owned_barracks: 0

    function refresh_owned_barracks() {
        var count = (typeof game !== "undefined" && game.orders && game.orders.owned_building_count) ? game.orders.owned_building_count("barracks") : 0;
        if (count >= 0)
            owned_barracks = count;
    }

    objectName: "productionEmptyHint"
    visible: !panel.has_content
    width: parent.width
    height: Math.max(emptyProductionHint.implicitHeight, viewportHeight)

    Column {
        id: emptyProductionHint

        anchors.centerIn: parent
        width: Math.max(0, parent.width - Design.Metrics.space16)
        spacing: 4

        Text {
            width: parent.width
            text: Design.Icons.unitGlyph("defense_tower")
            color: Design.Theme.borderSubtle
            font.pixelSize: Design.Typography.glyphSmall
            horizontalAlignment: Text.AlignHCenter
        }

        Text {
            width: parent.width
            text: owned_barracks > 0 ? qsTr("Barracks") : qsTr("No Barracks")
            color: Design.Theme.textSecondary
            font.pixelSize: Design.Typography.label
            font.bold: true
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
        }

        Text {
            width: parent.width
            text: qsTr("Select a barracks to recruit units")
            color: Theme.textSubLite
            font.pixelSize: Design.Typography.caption
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
        }

        Design.IronButton {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: owned_barracks > 0
            text: qsTr("Go to Barracks")
            tone: "primary"
            onClicked: {
                if (typeof game !== "undefined" && game.orders && game.orders.focus_owned_building)
                    game.orders.focus_owned_building("barracks");
            }
        }
    }

    Timer {
        interval: 1000
        repeat: true
        triggeredOnStart: true
        running: emptyHintRoot.visible

        onTriggered: emptyHintRoot.refresh_owned_barracks()
    }
}
