import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import StandardOfIron.Design 1.0 as Design
import "contributors.js" as Credits

ColumnLayout {
    spacing: Design.Metrics.space16

    Design.IronSectionHeading {
        Layout.fillWidth: true
        text: qsTr("Contributors")
    }

    Label {
        Layout.fillWidth: true
        text: qsTr("Thank you to everyone who helped build Standard of Iron.")
        color: Design.Theme.inkMuted
        font.family: Design.Typography.family
        font.pixelSize: Design.Typography.body
        wrapMode: Text.WordWrap
    }

    GridLayout {
        Layout.fillWidth: true
        columns: Math.max(1, Math.min(3, Math.floor(width / Design.A11y.scaled(222))))
        columnSpacing: Design.Metrics.space16
        rowSpacing: Design.Metrics.space16

        Repeater {
            model: Credits.people

            delegate: ColumnLayout {
                id: credit

                required property var modelData
                required property int index

                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.minimumWidth: 0
                Layout.alignment: Qt.AlignTop
                spacing: Design.Metrics.space4

                Text {
                    objectName: "contributorName" + credit.index
                    Layout.fillWidth: true
                    text: credit.modelData.name
                    textFormat: Text.PlainText
                    color: Design.Theme.ink
                    font.family: Design.Typography.displayFamily
                    font.pixelSize: Design.Typography.bodyLarge
                    font.weight: Design.Typography.bold
                    wrapMode: Text.Wrap
                    Accessible.role: Accessible.StaticText
                    Accessible.name: text
                }

                Text {
                    id: workLink

                    readonly property string workUrl: credit.modelData.workUrl

                    function openWork() {
                        Qt.openUrlExternally(workUrl);
                    }

                    objectName: "contributorLogin" + credit.index
                    Layout.maximumWidth: credit.width
                    visible: workUrl !== ""
                    text: "@" + credit.modelData.login
                    textFormat: Text.PlainText
                    color: activeFocus || pointer.containsMouse ? Design.Theme.ink : Design.Theme.rubric
                    font.family: Design.Typography.family
                    font.pixelSize: Design.Typography.label
                    font.underline: true
                    wrapMode: Text.Wrap
                    activeFocusOnTab: true
                    Accessible.role: Accessible.Link
                    Accessible.name: text
                    Accessible.description: workUrl
                    Accessible.onPressAction: openWork()
                    Keys.onReturnPressed: openWork()
                    Keys.onEnterPressed: openWork()
                    Keys.onSpacePressed: openWork()

                    MouseArea {
                        id: pointer

                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: workLink.openWork()
                    }
                }
            }
        }
    }
}
