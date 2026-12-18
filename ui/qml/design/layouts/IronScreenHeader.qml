import QtQuick 2.15
import QtQuick.Layouts 1.15
import ".." as Design

ColumnLayout {
    id: root

    property string title: ""
    property string subtitle: ""
    property bool compact: false
    property bool ruled: true
    property int subtitleLines: 2
    property int subtitleSize: Design.Typography.label
    property bool showSubtitle: !compact
    // A screen that already answers to a name for its description keeps it.
    property string subtitleObjectName: "screenHeaderSubtitle"
    default property alias actions: actionRow.data

    spacing: root.compact ? Design.Metrics.space8 : Design.Metrics.space12

    RowLayout {
        Layout.fillWidth: true
        spacing: Design.Metrics.space16

        ColumnLayout {
            Layout.fillWidth: true
            spacing: Design.Metrics.space2

            Item {
                Layout.fillWidth: true
                implicitHeight: heading.implicitHeight

                Design.IronHeading {
                    id: heading

                    captionObjectName: "screenHeaderTitle"
                    width: Math.min(implicitWidth, parent.width)
                    height: implicitHeight
                    text: root.title
                    pixelSize: root.compact ? Design.Typography.heading : Design.Typography.title
                }
            }

            Text {
                objectName: root.subtitleObjectName
                Layout.fillWidth: true
                Layout.topMargin: Design.Metrics.space8
                visible: root.subtitle.length > 0 && root.showSubtitle
                text: root.subtitle
                color: Design.Theme.textSecondary
                font.family: Design.Typography.family
                font.pixelSize: root.subtitleSize
                wrapMode: Text.WordWrap
                maximumLineCount: root.subtitleLines
                elide: Text.ElideRight
            }
        }

        RowLayout {
            id: actionRow

            Layout.alignment: Qt.AlignTop
            spacing: Design.Metrics.space12
        }
    }

    Design.IronRule {
        Layout.fillWidth: true
        visible: root.ruled
    }
}
