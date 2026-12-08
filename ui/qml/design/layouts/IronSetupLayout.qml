import QtQuick 2.15
import QtQuick.Layouts 1.15
import ".." as Design

// The shape of a screen that sets a battle up: what can be picked on the left,
// the pick itself on the stage, and below them the options and the way in. Only
// the frame is boxed; the parts are told apart by space and a single rule.
Item {
    id: root

    property url art: ""
    property string eyebrow: ""
    property string title: ""
    property string subtitle: ""
    property string accessibleName: title
    property string listTitle: ""
    property string listCount: ""
    property color listCountColor: Design.Theme.accent
    property string listCountObjectName: "setupListCount"

    readonly property bool compact: width < Design.A11y.scaled(1080)
    readonly property bool shallow: height < Design.A11y.scaled(720)
    readonly property int frameMargin: Math.max(Design.Metrics.space12, Math.min(Design.Metrics.space32, Math.round(Math.min(width, height) * 0.032)))
    readonly property int gap: root.shallow ? Design.Metrics.space12 : Design.Metrics.space24
    readonly property real frameWidth: frame.width

    property alias list: listSlot.data
    default property alias stage: stageSlot.data
    property alias options: optionRow.data
    property alias actions: actionRow.data

    signal back

    anchors.fill: parent

    Design.IronScreenBackdrop {
        art: root.art
    }

    Design.IronScreenFrame {
        id: frame

        width: Math.max(Design.A11y.scaled(420), Math.min(parent.width - root.frameMargin * 2, Design.A11y.scaled(1560)))
        height: Math.max(Design.A11y.scaled(460), Math.min(parent.height - root.frameMargin * 2, Design.A11y.scaled(980)))
        anchors.centerIn: parent
        framePadding: root.shallow ? Design.Metrics.space16 : Design.Metrics.space24
        accessibleName: root.accessibleName

        ColumnLayout {
            anchors.fill: parent
            spacing: root.shallow ? Design.Metrics.space12 : Design.Metrics.space16

            Design.IronScreenHeader {
                Layout.fillWidth: true
                eyebrow: root.eyebrow
                title: root.title
                subtitle: root.subtitle
                compact: root.shallow

                Design.IronButton {
                    objectName: "setupBackButton"
                    uiSound: "none"
                    text: qsTr("← Back")
                    accessibleName: qsTr("Back")
                    onClicked: root.back()
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: root.gap

                ColumnLayout {
                    Layout.fillHeight: true
                    Layout.preferredWidth: Math.max(Design.A11y.scaled(232), Math.min(Design.A11y.scaled(360), Math.round(frame.width * (root.compact ? 0.32 : 0.26))))
                    Layout.maximumWidth: Layout.preferredWidth
                    spacing: Design.Metrics.space8

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: Design.Metrics.space12
                        Layout.rightMargin: Design.Metrics.space16
                        spacing: Design.Metrics.space8

                        Text {
                            Layout.fillWidth: true
                            text: root.listTitle
                            color: Design.Theme.textSecondary
                            font.family: Design.Typography.family
                            font.pixelSize: Design.Typography.eyebrow
                            font.weight: Design.Typography.bold
                            font.capitalization: Font.AllUppercase
                            font.letterSpacing: Design.Typography.trackingEyebrow
                            elide: Text.ElideRight
                        }

                        Text {
                            objectName: root.listCountObjectName
                            visible: root.listCount.length > 0
                            text: root.listCount
                            color: root.listCountColor
                            font.family: Design.Typography.family
                            font.pixelSize: Design.Typography.caption
                            font.weight: Design.Typography.bold
                        }
                    }

                    Item {
                        id: listSlot

                        Layout.fillWidth: true
                        Layout.fillHeight: true
                    }
                }

                Rectangle {
                    Layout.fillHeight: true
                    Layout.preferredWidth: Design.Metrics.borderThin
                    color: Design.Theme.borderSubtle
                }

                Item {
                    id: stageSlot

                    Layout.fillWidth: true
                    Layout.fillHeight: true
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: Design.Metrics.borderThin
                color: Design.Theme.borderSubtle
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: root.gap

                RowLayout {
                    id: optionRow

                    Layout.fillWidth: true
                    spacing: root.gap
                }

                RowLayout {
                    id: actionRow

                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    spacing: Design.Metrics.space12
                }
            }
        }
    }
}
