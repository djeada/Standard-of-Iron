import QtQuick 2.15
import QtQuick.Layouts 1.15
import StandardOfIron.Design 1.0 as Design

Design.IronPanel {
    id: root

    property var convoy: ({})
    property int engagedPhase: 0
    property int totalPhases: 0

    readonly property var wagons: convoy.wagons || []
    readonly property bool active: wagons.length > 0
    readonly property bool holding: convoy.holding === true
    readonly property bool hasReliefEta: convoy.relief_eta !== undefined

    readonly property bool signal: holding && convoy.signal === true
    readonly property real signalTime: Number(convoy.signal_seconds || 0)
    readonly property real held: Number(convoy.signal_held || 0)
    readonly property int available: Number(convoy.available || 0)
    readonly property int needed: Number(convoy.required || 0)

    function pace_order() {
        if (root.holding)
            return "";
        if (root.convoy.pace === "halt")
            return qsTr("Halted · call the advance to roll on");
        if (root.convoy.pace === "hurry")
            return qsTr("At a trot · the axles are wearing");
        return "";
    }

    function signal_order() {
        if (!root.signal)
            return "";
        if (!root.convoy.signal_ready)
            return qsTr("Defend the wagons · Signal ready in %1 s").arg(root.convoy.signal_eta || 1);
        if (root.held > 0)
            return qsTr("Stay by the fire · %1 s").arg(Math.ceil(root.signalTime - root.held));
        return root.convoy.can_repair ? qsTr("Win to repair, or hold the fire for %1 s to press on").arg(root.signalTime) : qsTr("Defeat the raiders, or hold the fire for %1 s").arg(root.signalTime);
    }

    objectName: "convoyTracker"
    accessibleName: qsTr("Supply convoy")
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

            Design.IronStandard {
                Layout.preferredHeight: Design.Metrics.space24
                Layout.preferredWidth: Math.round(Design.Metrics.space24 * 0.8)
            }

            Text {
                Layout.fillWidth: true
                text: qsTr("Convoy")
                elide: Text.ElideRight
                color: Design.Theme.textPrimary
                font.family: Design.Typography.displayFamily
                font.pixelSize: Design.Typography.body
                font.weight: Design.Typography.bold
            }

            Text {
                text: root.needed && !root.convoy.delivered ? qsTr("%1 left · %2 needed").arg(root.available).arg(root.needed) : qsTr("%1 delivered").arg(root.convoy.delivered || 0)
                color: root.available <= root.needed ? Design.Theme.warning : Design.Theme.accent
                font.family: Design.Typography.family
                font.pixelSize: Design.Typography.caption
            }
        }

        Text {
            Layout.fillWidth: true
            text: root.holding ? qsTr("Ambush at %1").arg(root.convoy.destination || "") : qsTr("Onward to %1").arg(root.convoy.destination || "")
            elide: Text.ElideRight
            color: root.holding ? Design.Theme.danger : Design.Theme.textSecondary
            font.family: Design.Typography.family
            font.pixelSize: Design.Typography.caption
            font.weight: Design.Typography.medium
        }

        Rectangle {
            id: road

            Layout.fillWidth: true
            Layout.preferredHeight: Design.Metrics.space4
            color: Design.Theme.backgroundDeep

            Rectangle {
                anchors.left: parent.left
                height: parent.height
                width: parent.width * Math.max(0, Math.min(1, Number(root.convoy.fraction) || 0))

                color: root.holding ? Design.Theme.danger : Design.Theme.accent
            }

            Repeater {
                model: root.convoy.checkpoints || []

                Rectangle {
                    required property real modelData

                    width: Design.Metrics.space8
                    height: width
                    rotation: 45
                    x: Math.round(road.width * modelData - width / 2)
                    anchors.verticalCenter: parent.verticalCenter
                    color: modelData <= root.convoy.fraction ? Design.Theme.accent : Design.Theme.backgroundDeep
                    border.color: Design.Theme.accent
                    border.width: Design.Metrics.borderThin
                }
            }
        }

        Repeater {
            model: root.wagons

            delegate: RowLayout {
                id: wagon

                required property var modelData
                readonly property bool safe: modelData.state === "safe"
                readonly property bool lost: modelData.state === "lost"
                readonly property bool hit: modelData.under_fire === true && !safe && !lost
                readonly property real health: Math.max(0, Math.min(1, Number(modelData.health) || 0))
                readonly property color conditionColor: safe ? Design.Theme.success : (hit || lost || health <= 0.33 ? Design.Theme.danger : Design.Theme.accent)

                Layout.fillWidth: true
                spacing: Design.Metrics.space8

                Design.IronVectorIcon {
                    objectName: "convoyCargo_" + (wagon.modelData.cargo || "supplies")
                    Layout.preferredWidth: Design.Metrics.iconSmall
                    Layout.preferredHeight: Design.Metrics.iconSmall
                    iconId: {
                        switch (wagon.modelData.cargo) {
                        case "medicine":
                            return "heal";
                        case "tools":
                            return "repair";
                        case "grain":
                            return "harvest_grain";
                        default:
                            return "deliver";
                        }
                    }
                    tint: wagon.modelData.cargo === "medicine" ? Design.Theme.success : Design.Theme.textPrimary
                    timber: Design.Theme.accent
                    opacity: wagon.lost ? 0.35 : 1
                }

                Text {
                    Layout.fillWidth: true
                    text: wagon.modelData.name
                    elide: Text.ElideRight
                    color: wagon.lost ? Design.Theme.textSecondary : Design.Theme.textPrimary
                    font.family: Design.Typography.family
                    font.pixelSize: Design.Typography.caption
                }

                Rectangle {
                    Layout.preferredWidth: Design.A11y.scaled(72)
                    Layout.preferredHeight: Design.Metrics.space4
                    visible: !wagon.safe && !wagon.lost
                    color: Design.Theme.backgroundDeep

                    Rectangle {
                        anchors.left: parent.left
                        width: parent.width * wagon.health
                        height: parent.height

                        color: wagon.conditionColor
                    }
                }

                Text {
                    text: wagon.safe ? qsTr("Safe") : (wagon.lost ? qsTr("Lost") : (wagon.hit ? qsTr("Hit") : qsTr("%1%").arg(Math.ceil(wagon.health * 100))))
                    color: wagon.conditionColor
                    font.family: Design.Typography.family
                    font.pixelSize: Design.Typography.caption
                    font.weight: Design.Typography.medium
                }
            }
        }

        Text {
            Layout.fillWidth: true
            visible: root.hasReliefEta || (root.holding && root.totalPhases > 0)
            text: root.hasReliefEta ? qsTr("%1 in %2 s").arg(root.convoy.relief_name).arg(root.convoy.relief_eta) : qsTr("Ambush %1 of %2").arg(root.convoy.phase || root.engagedPhase).arg(root.totalPhases)
            elide: Text.ElideRight
            color: root.hasReliefEta ? Design.Theme.success : Design.Theme.textSecondary
            font.family: Design.Typography.family
            font.pixelSize: Design.Typography.caption
        }

        Text {
            objectName: "convoyPace"
            Layout.fillWidth: true
            visible: text.length > 0
            text: root.pace_order()
            elide: Text.ElideRight
            color: root.convoy.pace === "hurry" ? Design.Theme.warning : Design.Theme.textSecondary
            font.family: Design.Typography.family
            font.pixelSize: Design.Typography.caption
        }

        Text {
            Layout.fillWidth: true
            visible: root.signal
            text: root.signal_order()
            wrapMode: Text.WordWrap
            color: root.held > 0 ? Design.Theme.success : Design.Theme.accent
            font.family: Design.Typography.family
            font.pixelSize: Design.Typography.caption
            font.weight: Design.Typography.medium
        }

        Rectangle {
            visible: root.held > 0
            Layout.fillWidth: true
            Layout.preferredHeight: Design.Metrics.space4
            color: Design.Theme.backgroundDeep

            Rectangle {
                width: parent.width * root.held / Math.max(0.01, root.signalTime)
                height: parent.height
                color: Design.Theme.success
            }
        }
    }
}
