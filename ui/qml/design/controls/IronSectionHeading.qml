import QtQuick 2.15
import QtQuick.Layouts 1.15
import ".." as Design

// The title of a block inside a screen - a settings group, a list, a detail
// pane. Serif, with the count or status it carries on the right and a quiet
// rule under it.
ColumnLayout {
    id: root

    property string text: ""
    property string note: ""
    property bool ruled: true
    default property alias trailing: trailingRow.data

    spacing: Design.Metrics.space8

    RowLayout {
        Layout.fillWidth: true
        spacing: Design.Metrics.space12

        Text {
            objectName: "sectionHeadingText"
            Layout.fillWidth: root.note.length === 0
            text: root.text
            color: Design.Theme.textPrimary
            font.family: Design.Typography.displayFamily
            font.pixelSize: Design.Typography.subheading
            font.weight: Design.Typography.bold
            elide: Text.ElideRight
            Accessible.role: Accessible.Heading
            Accessible.name: root.text
        }

        Text {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignBaseline
            visible: root.note.length > 0
            text: root.note
            color: Design.Theme.textSecondary
            font.family: Design.Typography.family
            font.pixelSize: Design.Typography.caption
            elide: Text.ElideRight
        }

        RowLayout {
            id: trailingRow

            spacing: Design.Metrics.space8
        }
    }

    Design.IronRule {
        Layout.fillWidth: true
        visible: root.ruled
        strong: false
    }
}
