import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// The stand at the bridge: the time left to get ready, the Warden's strength, and the
// road south for the civilians.
Item {
    id: root

    required property var waves
    required property var projector
    property bool canPan: true
    property bool paused: false
    property real topMargin: 0
    property real sideMargin: 0
    readonly property alias controls: panel
    readonly property var facts: waves && waves.bridge ? waves.bridge : ({})
    readonly property bool breached: !!facts.gate_breached
    readonly property bool preparing: !!facts.preparing
    readonly property bool rescuing: breached && facts.evacuation_waiting > 0
    readonly property bool warden: facts.warden_health > 0
    readonly property bool warned: warden && facts.breath_tenths > 0
    readonly property bool gathering: !!facts.warning && facts.current === facts.total
    readonly property bool motion: !Design.A11y.reducedMotion
    readonly property bool tracking: visible && rescuing
    property bool witnessedGate: false

    visible: !!facts.bridge
    onFactsChanged: {
        if (!facts.bridge) {
            witnessedGate = false;
            breach.stop();
            return;
        }
        // Loading a breached save restores the damage without stealing the camera.
        if (facts.gate_breached && witnessedGate) {
            if (canPan && motion && projector.camera)
                projector.camera.look_at_world(facts.gate_x, facts.gate_z);
            breach.restart();
        }
        witnessedGate = !facts.gate_breached;
    }

    // The light goes as the last portals stir.
    Rectangle {
        anchors.fill: parent
        color: Design.Theme.night
        opacity: root.gathering ? 0.13 : 0
        visible: opacity > 0

        Behavior on opacity  {
            NumberAnimation {
                duration: root.motion ? 1800 : 0
            }
        }
    }

    Lime {
        id: cry

        anchors.horizontalCenter: parent.horizontalCenter
        y: parent.height * 0.3
        visible: opacity > 0
        opacity: 0
        text: qsTr("The gate is down! Hold the camp!")
        color: Design.Theme.ochre
        font.pixelSize: Design.Typography.subheading

        SequentialAnimation {
            id: breach

            paused: running && root.paused

            NumberAnimation {
                target: cry
                property: "opacity"
                from: 0
                to: 1
                duration: root.motion ? 220 : 0
            }

            PauseAnimation {
                duration: 2600
            }

            NumberAnimation {
                target: cry
                property: "opacity"
                to: 0
                duration: root.motion ? 500 : 0
            }
        }
    }

    MissionWaymark {
        active: root.rescuing
        projector: root.projector
        target: root.rescuing ? {
            "signal": true,
            "name": qsTr("South road · safety"),
            "world_x": root.facts.evacuation_x,
            "world_z": root.facts.evacuation_z
        } : null
    }

    Design.IronPanel {
        id: panel

        anchors.horizontalCenter: parent.horizontalCenter
        y: root.topMargin + Design.Metrics.space8
        visible: root.preparing || root.warden || root.rescuing
        width: Math.max(Design.A11y.scaled(220), Math.min(Design.A11y.scaled(root.warden ? 380 : 320), root.width - 2 * root.sideMargin - Design.Metrics.space24))
        height: rows.height + 2 * contentPadding
        contentPadding: Design.Metrics.space12
        accessibleName: heading.text

        Column {
            id: rows

            width: parent.width
            spacing: Design.Metrics.space8

            Text {
                id: heading

                width: parent.width
                visible: root.preparing || root.warden
                text: root.warden ? qsTr("Cinder Warden · %1 / %2").arg(root.facts.warden_health || 0).arg(root.facts.warden_max || 0) : qsTr("Prepare the bridge · %1 s").arg(root.facts.seconds_until_next || 0)
                color: Design.Theme.rubric
                font.family: Design.Typography.displayFamily
                font.pixelSize: Design.Typography.body
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
            }

            Text {
                width: parent.width
                visible: root.preparing && root.facts.best_run > 0
                text: qsTr("Longest stand: %1 waves").arg(root.facts.best_run || 0)
                color: Design.Theme.ink
                font.family: Design.Typography.family
                font.pixelSize: Design.Typography.label
                horizontalAlignment: Text.AlignHCenter
            }

            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: root.preparing
                spacing: Design.Metrics.space8

                Design.IronButton {
                    objectName: "startBridgeAssault"
                    text: qsTr("Start now")
                    compact: true
                    tone: "primary"
                    onClicked: root.waves.start_assault(false)
                }

                Design.IronButton {
                    objectName: "startBridgeEndless"
                    visible: !!root.facts.endless_unlocked
                    text: qsTr("Start endless")
                    compact: true
                    onClicked: root.waves.start_assault(true)
                }
            }

            Design.IronProgressBar {
                width: parent.width
                visible: root.warden
                to: Math.max(1, root.facts.warden_max || 1)
                value: root.facts.warden_health || 0
                fillColor: Design.Theme.pigment
            }

            Text {
                width: parent.width
                visible: root.warden
                text: root.warned ? qsTr("Breath in %1 s · Clear the marked ground!").arg((root.facts.breath_tenths / 10).toFixed(1)) : root.facts.warden_phase === 3 ? qsTr("III · Frenzy") : root.facts.warden_phase === 2 ? qsTr("II · Lingering fire") : qsTr("I · High passes")
                color: root.warned ? Design.Theme.danger : Design.Theme.ink
                font.family: Design.Typography.family
                font.pixelSize: Design.Typography.label
                font.weight: root.warned ? Design.Typography.bold : Design.Typography.regular
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
            }

            Design.IronButton {
                objectName: "showSouthRoad"
                width: parent.width
                visible: root.rescuing
                text: root.facts.evacuation_failed ? qsTr("South road · safety") : qsTr("South road · %1/%2 safe · +%3 pts").arg(root.facts.evacuation_safe || 0).arg(root.facts.evacuation_total || 0).arg(root.facts.evacuation_reward || 0)
                accessibleName: qsTr("Show evacuation destination")
                compact: true
                onClicked: root.projector.camera.look_at_world(root.facts.evacuation_x, root.facts.evacuation_z)
            }
        }
    }
}
