import QtQuick 2.15
import QtQuick.Layouts 1.15
import StandardOfIron.Design 1.0 as Design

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
    readonly property bool rescuing: breached && facts.evacuation_waiting > 0
    readonly property bool warden: facts.warden_health > 0
    readonly property bool gathering: !!facts.warning && facts.current === facts.total
    readonly property bool motion: !Design.A11y.reducedMotion
    readonly property bool tracking: visible && breached
    property bool witnessedGate: false
    property bool sawSky: false

    visible: !!facts.bridge
    onFactsChanged: {
        if (!facts.bridge) {
            witnessedGate = false;
            sawSky = false;
            breach.stop();
            flyover.stop();
            return;
        }
        // Loading a breached save restores the damage without stealing the camera.
        if (facts.gate_breached && witnessedGate) {
            if (canPan && motion && projector.camera)
                projector.camera.look_at_world(facts.gate_x, facts.gate_z);
            breach.restart();
        }
        witnessedGate = !facts.gate_breached;
        if (!facts.warning)
            sawSky = false;
        if (facts.warning && facts.current === facts.total && !sawSky) {
            sawSky = true;
            if (motion)
                flyover.restart();
        }
    }

    Rectangle {
        anchors.fill: parent
        color: Design.Theme.night
        opacity: root.gathering ? 0.13 : 0

        Behavior on opacity  {
            NumberAnimation {
                duration: root.motion ? 1800 : 0
            }
        }
    }

    // One bank across the mist as the final portals stir.
    Canvas {
        id: wing

        visible: flyover.running
        width: Math.min(700, root.width * 0.63)
        height: width * 0.5
        y: root.height * 0.18
        rotation: 19
        opacity: 0.29
        enabled: false
        onPaint: {
            var ctx = getContext("2d");
            ctx.reset();
            ctx.scale(width / 200, height / 100);
            ctx.fillStyle = Design.Theme.night;
            ctx.beginPath();
            ctx.moveTo(0, 0);
            ctx.lineTo(52, 16);
            ctx.lineTo(93, 46);
            ctx.lineTo(100, 8);
            ctx.lineTo(107, 46);
            ctx.lineTo(148, 16);
            ctx.lineTo(200, 0);
            ctx.quadraticCurveTo(168, 28, 180, 43);
            ctx.quadraticCurveTo(143, 38, 148, 60);
            ctx.quadraticCurveTo(122, 49, 108, 61);
            ctx.quadraticCurveTo(104, 87, 118, 100);
            ctx.quadraticCurveTo(96, 93, 92, 61);
            ctx.quadraticCurveTo(78, 49, 52, 60);
            ctx.quadraticCurveTo(57, 38, 20, 43);
            ctx.quadraticCurveTo(32, 28, 0, 0);
            ctx.fill();
        }

        NumberAnimation on x  {
            id: flyover

            running: false
            paused: root.paused
            from: -wing.width * 1.2
            to: root.width + wing.width * 0.2
            duration: 3500
        }
    }

    // The blackened threshold stays in world space after the debris settles.
    Item {
        id: threshold

        readonly property var point: {
            if (!root.tracking)
                return null;
            var tick = root.projector.tick;
            return root.projector.project(root.facts.gate_x, 0.1, root.facts.gate_z);
        }
        readonly property real scaleUnit: {
            if (!point)
                return 0;
            var high = root.projector.project(root.facts.gate_x, 1.1, root.facts.gate_z);
            return high ? Math.min(70, Math.abs(high.y - point.y)) : 0;
        }

        visible: point !== null && scaleUnit > 0
        x: point ? point.x : 0
        y: point ? point.y : 0
        enabled: false

        Repeater {
            model: threshold.visible ? 16 : 0

            Rectangle {
                id: coal

                required property int index
                readonly property real size: threshold.scaleUnit
                readonly property bool lit: index % 4 === 1
                property real drift: 0

                width: size * (lit ? 0.15 : 0.45 + 0.13 * (index % 3))
                height: width * 0.58
                x: size * (Math.cos(index * 2.4) * 1.9 + drift * 0.7)
                y: size * (Math.sin(index * 2.4) * 0.65 - drift * 1.8)
                rotation: index * 71
                color: lit ? Design.Theme.ochre : Design.Theme.night
                opacity: lit ? 0.88 * (1 - drift) : 0.63

                NumberAnimation on drift  {
                    running: root.motion && coal.lit
                    paused: root.paused
                    loops: Animation.Infinite
                    from: 0
                    to: 1
                    duration: 1700 + 83 * coal.index
                }
            }
        }
    }

    Item {
        id: impact

        anchors.fill: parent
        visible: breach.running
        enabled: false

        Rectangle {
            anchors.fill: parent
            color: Design.Theme.ochre
            opacity: root.motion ? 0.25 * (1 - impact.progress) : 0
        }

        property real progress: 0

        SequentialAnimation {
            id: breach

            paused: root.paused

            NumberAnimation {
                target: impact
                property: "progress"
                from: 0
                to: 1
                duration: 480
                easing.type: Easing.OutQuad
            }

            PauseAnimation {
                duration: 1800
            }
        }

        Repeater {
            model: 2

            Rectangle {
                required property int index

                width: impact.width
                height: impact.height * 0.065
                y: index ? impact.height - height : 0
                color: Design.Theme.night
                opacity: 0.88
            }
        }

        Lime {
            anchors.horizontalCenter: parent.horizontalCenter
            y: parent.height * 0.63
            text: qsTr("The gate is down! Hold the camp!")
            color: Design.Theme.ochre
            font.pixelSize: Design.Typography.subheading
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

    Rectangle {
        id: panel

        anchors.horizontalCenter: parent.horizontalCenter
        y: root.topMargin + Design.Metrics.space8
        visible: !!root.facts.preparing || root.warden || root.rescuing
        width: Math.max(220, Math.min(460, root.width - 2 * root.sideMargin - 24))
        height: rows.implicitHeight + Design.Metrics.space16
        color: Qt.alpha(Design.Theme.night, 0.94)
        border.color: Design.Theme.ochre
        radius: Design.Metrics.space4

        ColumnLayout {
            id: rows

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: Design.Metrics.space8
            spacing: Design.Metrics.space4

            Text {
                Layout.fillWidth: true
                visible: !!root.facts.preparing
                text: qsTr("Prepare the bridge · %1 s").arg(root.facts.seconds_until_next || 0)
                color: Design.Theme.limewash
                font.family: Design.Typography.displayFamily
                font.pixelSize: Design.Typography.body
                horizontalAlignment: Text.AlignHCenter
            }

            RowLayout {
                Layout.alignment: Qt.AlignHCenter
                visible: !!root.facts.preparing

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

            Text {
                Layout.fillWidth: true
                visible: root.warden
                text: qsTr("Cinder Warden · %1 / %2").arg(root.facts.warden_health || 0).arg(root.facts.warden_max || 0)
                color: Design.Theme.ochre
                font.family: Design.Typography.displayFamily
                font.pixelSize: Design.Typography.subheading
                horizontalAlignment: Text.AlignHCenter
            }

            Rectangle {
                Layout.fillWidth: true
                visible: root.warden
                height: Design.Metrics.space8
                color: Design.Theme.limewashEdge

                Rectangle {
                    height: parent.height
                    width: parent.width * (root.warden ? Math.min(1, root.facts.warden_health / Math.max(1, root.facts.warden_max)) : 0)
                    color: Design.Theme.limewashBad
                }
            }

            Text {
                Layout.fillWidth: true
                visible: root.warden
                text: root.facts.breath_tenths > 0 ? qsTr("Breath in %1 s · Clear the marked ground!").arg((root.facts.breath_tenths / 10).toFixed(1)) : root.facts.warden_phase === 3 ? qsTr("III · Frenzy") : root.facts.warden_phase === 2 ? qsTr("II · Lingering fire") : qsTr("I · High passes")
                font.family: Design.Typography.family
                font.pixelSize: Design.Typography.body
                horizontalAlignment: Text.AlignHCenter
                color: root.facts.breath_tenths > 0 ? Design.Theme.limewashBad : Design.Theme.limewash
                wrapMode: Text.WordWrap
            }

            Design.IronButton {
                objectName: "showSouthRoad"
                Layout.fillWidth: true
                visible: root.rescuing
                text: root.facts.evacuation_failed ? qsTr("South road · safety") : qsTr("South road · %1/%2 safe · +%3 pts").arg(root.facts.evacuation_safe || 0).arg(root.facts.evacuation_total || 0).arg(root.facts.evacuation_reward || 0)
                accessibleName: qsTr("Show evacuation destination")
                compact: true
                onClicked: root.projector.camera.look_at_world(root.facts.evacuation_x, root.facts.evacuation_z)
            }
        }
    }
}
