import QtQuick 2.15
import QtQuick.Layouts 1.15
import StandardOfIron.Design 1.0 as Design

ColumnLayout {
    id: root

    property string heading: ""
    property color heading_color: Design.Theme.accent
    property string marker: Design.Icons.objective
    property var lines: []

    spacing: Design.Metrics.space4
    visible: root.lines && root.lines.length > 0

    Text {
        Layout.fillWidth: true
        text: root.heading
        color: root.heading_color
        font.family: Design.Typography.family
        font.pixelSize: Design.Typography.eyebrow
        font.weight: Design.Typography.bold
        font.capitalization: Font.AllUppercase
        font.letterSpacing: Design.Typography.trackingEyebrow
        wrapMode: Text.WordWrap
    }

    Repeater {
        model: root.lines

        RowLayout {
            Layout.fillWidth: true
            spacing: Design.Metrics.space8

            Text {
                Layout.alignment: Qt.AlignTop
                Layout.preferredWidth: Design.Metrics.iconSmall
                text: root.marker
                color: root.heading_color
                font.family: Design.Typography.family
                font.pixelSize: Design.Typography.body
                horizontalAlignment: Text.AlignHCenter
            }

            Text {
                Layout.fillWidth: true
                text: modelData
                color: Design.Theme.textPrimary
                font.family: Design.Typography.family
                font.pixelSize: Design.Typography.body
                wrapMode: Text.WordWrap
            }
        }
    }
}
