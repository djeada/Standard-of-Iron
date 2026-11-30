import QtQuick 2.15
import QtQuick.Layouts 1.15
import StandardOfIron.Design 1.0 as Design

Design.IronPanel {
    id: header

    required property var structure
    property string detail: ""
    readonly property string title: structure.display_name || EconomyGuide.item_label(structure.building_type)

    objectName: "productionBuildingHeader"
    width: parent.width
    height: identity.implicitHeight + contentPadding * 2
    contentPadding: Design.Metrics.space4
    raised: true
    shieldsWheel: false
    accessibleName: title

    RowLayout {
        id: identity

        anchors.fill: parent
        spacing: Design.Metrics.space8

        Item {
            Layout.preferredWidth: Design.A11y.scaled(40)
            Layout.preferredHeight: Layout.preferredWidth
            Layout.alignment: Qt.AlignTop

            Image {
                id: portrait

                objectName: "productionBuildingPortrait"
                anchors.fill: parent
                source: Design.Icons.unit(header.structure.building_type, header.structure.nation_id)
                fillMode: Image.PreserveAspectFit
                smooth: true
                visible: status === Image.Ready
            }

            Text {
                anchors.centerIn: parent
                visible: !portrait.visible
                text: Design.Icons.unitGlyph(header.structure.building_type)
                font.pixelSize: Design.Typography.glyphSmall
                color: Design.Theme.accent
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: Design.Metrics.space2

            Text {
                Layout.fillWidth: true
                text: header.title
                color: Design.Theme.textPrimary
                font.family: Design.Typography.family
                font.pixelSize: Design.Typography.label
                font.bold: true
                wrapMode: Text.WordWrap
            }

            Text {
                Layout.fillWidth: true
                visible: (header.structure.max_health || 0) > 0
                text: qsTr("%1 / %2 health").arg(header.structure.health || 0).arg(header.structure.max_health || 0)
                color: Design.Theme.textSecondary
                font.pixelSize: Design.Typography.caption
            }

            Text {
                Layout.fillWidth: true
                visible: text !== ""
                text: header.detail
                color: Design.Theme.textSecondary
                font.pixelSize: Design.Typography.caption
                wrapMode: Text.WordWrap
            }
        }
    }
}
