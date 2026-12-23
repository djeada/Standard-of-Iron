import QtQuick 2.15
import QtQuick.Layouts 1.15
import StandardOfIron.Design 1.0 as Design

// The job a commander is on, or the next one the city has for him.
Design.IronPanel {
    id: root

    property var errands: []
    readonly property var errand: errands.find(function (job) {
            return job.running;
        }) || errands[0] || null
    readonly property bool active: errand !== null
    readonly property int seconds: active && errand.running ? errand.seconds : 0

    objectName: "errandTracker"
    accessibleName: qsTr("City errand")
    implicitWidth: Design.A11y.scaled(274)
    implicitHeight: content.implicitHeight + contentPadding * 2
    plateColor: Design.Theme.backgroundRaised
    translucent: true
    still: true
    visible: active

    ColumnLayout {
        id: content

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        spacing: Design.Metrics.space4

        RowLayout {
            Layout.fillWidth: true
            spacing: Design.Metrics.space8

            Text {
                objectName: "errandName"
                Layout.fillWidth: true
                text: root.active ? root.errand.name : ""
                elide: Text.ElideRight
                color: Design.Theme.textPrimary
                font.family: Design.Typography.displayFamily
                font.pixelSize: Design.Typography.body
                font.weight: Design.Typography.bold
            }

            Text {
                objectName: "errandClock"
                text: root.seconds > 0 ? Math.floor(root.seconds / 60) + ":" + String(root.seconds % 60).padStart(2, "0") : qsTr("Bonus")
                color: root.seconds > 0 && root.seconds <= 10 ? Design.Theme.danger : Design.Theme.accent
                font.family: Design.Typography.family
                font.pixelSize: Design.Typography.caption
                font.weight: Design.Typography.bold
            }
        }

        Text {
            objectName: "errandBrief"
            Layout.fillWidth: true
            text: root.active ? root.errand.brief : ""
            wrapMode: Text.WordWrap
            color: Design.Theme.textSecondary
            font.family: Design.Typography.family
            font.pixelSize: Design.Typography.caption
        }
    }
}
