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
        color: Design.Theme.textSecondary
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
                    color: Design.Theme.textPrimary
                    font.family: Design.Typography.displayFamily
                    font.pixelSize: Design.Typography.bodyLarge
                    font.weight: Design.Typography.bold
                    wrapMode: Text.Wrap
                    Accessible.role: Accessible.StaticText
                    Accessible.name: text
                }

                Text {
                    objectName: "contributorLogin" + credit.index
                    Layout.fillWidth: true
                    visible: credit.modelData.login !== "" && credit.modelData.login !== credit.modelData.name
                    text: "@" + credit.modelData.login
                    textFormat: Text.PlainText
                    color: Design.Theme.accent
                    font.family: Design.Typography.family
                    font.pixelSize: Design.Typography.label
                    wrapMode: Text.Wrap
                    Accessible.role: Accessible.StaticText
                    Accessible.name: text
                }
            }
        }
    }
}
