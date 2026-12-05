import QtQuick 2.15
import QtQuick.Layouts 1.15
import ".." as Design

// The head of a screen: where you are (eyebrow), what it is (title), what to
// do here (subtitle), and the way out on the right. Every screen says these in
// the same voice and the same place, so the eye finds them without looking.
ColumnLayout {
    id: root

    property string eyebrow: ""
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

            Text {
                objectName: "screenHeaderEyebrow"
                Layout.fillWidth: true
                visible: root.eyebrow.length > 0
                text: root.eyebrow
                color: Design.Theme.accent
                font.family: Design.Typography.family
                font.pixelSize: Design.Typography.eyebrow
                font.weight: Design.Typography.bold
                font.capitalization: Font.AllUppercase
                font.letterSpacing: Design.Typography.trackingEyebrow
                elide: Text.ElideRight
            }

            Text {
                objectName: "screenHeaderTitle"
                Layout.fillWidth: true
                text: root.title
                color: Design.Theme.textPrimary
                font.family: Design.Typography.titleFamily
                font.pixelSize: root.compact ? Design.Typography.heading : Design.Typography.title
                font.weight: Design.Typography.bold
                font.capitalization: Font.AllUppercase
                font.letterSpacing: Design.Typography.trackingTitle
                font.hintingPreference: Design.Typography.titleHinting
                font.kerning: true
                elide: Text.ElideRight
                Accessible.role: Accessible.Heading
                Accessible.name: root.title
            }

            Text {
                objectName: root.subtitleObjectName
                Layout.fillWidth: true
                Layout.topMargin: Design.Metrics.space2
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
