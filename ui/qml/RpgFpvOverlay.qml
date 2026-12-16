import QtQuick 2.15
import QtQuick.Layouts 2.15
import StandardOfIron.Core 1.0
import StandardOfIron.Design 1.0 as Design

Item {
    id: root
    anchors.fill: parent

    property real bottomInset: 0
    property real topInset: 0
    property real topSideInset: 0
    property var status: ({})
    property var projector: null
    // The commander view model, for the equipment panel's orders. Null in
    // tools that only show the overlay.
    property var commander: null
    readonly property var equipment: status_value("equipment", ({}))
    readonly property bool equipmentOpen: equipmentBag.open

    readonly property real reservedBottom: hudBand.height + hudBand.anchors.bottomMargin + root.scaled(12)
    // The field's bearings, plus the way to the objectives in hand.
    function compass_bearings() {
        var found = root.status_value("bearings", []);
        var mission = (typeof game !== 'undefined' && game) ? game.mission : null;
        if (!mission || root.status_value("self_valid", false) !== true)
            return found;
        var stages = mission.stages || [];
        var selfX = Number(root.status_value("self_x", 0));
        var selfZ = Number(root.status_value("self_z", 0));
        var yaw = Number(root.status_value("view_yaw", 0));
        var marked = [];
        for (var i = 0; i < found.length; ++i)
            marked.push(found[i]);
        for (var s = 0; s < stages.length; ++s) {
            var stage = stages[s];
            if (!stage || stage.complete || !stage.has_target)
                continue;
            if (!mission.stages_mirror_victory_conditions && s !== mission.active_index)
                continue;
            var dx = Number(stage.world_x) - selfX;
            var dz = Number(stage.world_z) - selfZ;
            var turn = Math.atan2(dx, dz) * 180 / Math.PI - yaw;
            turn = ((turn + 180) % 360 + 360) % 360 - 180;
            marked.push({
                    "kind": "objective",
                    "bearing": -turn,
                    "distance": Math.sqrt(dx * dx + dz * dz),
                    "label": ""
                });
        }
        return marked;
    }

    readonly property real reservedTop: controlsStrip.visible ? controlsStrip.y + controlsStrip.height : bearingStrip.y + bearingStrip.height + root.scaled(35)
    readonly property real topWidth: Math.max(0, width - 2 * topSideInset)

    readonly property real resolutionScale: Math.max(0.75, Math.min(2.0, height / 1080))
    readonly property real uiScale: Math.max(0.75, Math.min(4.0, root.resolutionScale * Design.A11y.uiScale))

    function scaled(value) {
        return Math.round(value * root.uiScale);
    }

    function fontSize(rung) {
        return Math.max(Design.Typography.minimumSize, Math.round(rung * root.resolutionScale));
    }

    function shade(base, alpha) {
        return Qt.rgba(base.r, base.g, base.b, alpha);
    }

    readonly property color ember: Design.Theme.danger
    readonly property color bronze: Design.Theme.accent
    readonly property color bronzeBright: Design.Theme.focus
    readonly property color bone: Design.Theme.parchment
    readonly property color iron: Design.Theme.backgroundDeep
    readonly property color steel: Qt.rgba(0.63, 0.69, 0.75, 1.0)

    property real pulsePhase

    NumberAnimation on pulsePhase  {
        running: root.visible && Design.Motion.allowAmbientLoops
        from: 0.0
        to: 1.0
        duration: 1000
        loops: Animation.Infinite
    }

    readonly property real slowPulse: 0.5 + 0.5 * Math.sin(pulsePhase * 2 * Math.PI)

    readonly property bool bowStance: String(status_value("weapon_stance", "melee")) === "bow"
    readonly property bool bowDrawing: bowStance && status_value("bow_drawing", false) === true
    readonly property bool bowFullDraw: bowStance && status_value("bow_full_draw", false) === true
    readonly property bool bowStrained: bowDrawing && status_value("bow_hold_strained", false) === true
    readonly property real bowDrawProgress: Math.max(0.0, Math.min(1.0, Number(status_value("bow_draw_progress", 0.0))))

    readonly property real verticalFovDegrees: Math.max(20.0, Math.min(110.0, Number(status_value("camera_fov_degrees", 68.0))))

    readonly property real focalPixels: (root.height * 0.5) / Math.tan(verticalFovDegrees * Math.PI / 360.0)

    readonly property real bowSpreadPixels: bowStance ? Math.min(root.height * 0.24, focalPixels * Math.tan(Math.min(28.0, Number(status_value("bow_spread_degrees", 0.0))) * Math.PI / 180.0)) : 0.0

    readonly property real healthRatio: Math.max(0.0, Math.min(1.0, Number(status_value("health_ratio", 1.0))))
    readonly property real staminaRatio: Math.max(0.0, Math.min(1.0, Number(status_value("stamina_ratio", 1.0))))
    readonly property real postureRatio: Math.max(0.0, Math.min(1.0, Number(status_value("posture_ratio", 0.0))))
    readonly property int comboStep: Number(status_value("combo_step", 0))
    readonly property bool finisherReady: status_value("finisher_ready", false) === true
    readonly property bool punishActive: status_value("punish_active", false) === true
    readonly property bool guardBroken: status_value("guard_broken", false) === true
    readonly property bool lockedOn: status_value("focus_marker_locked", false) === true
    readonly property bool skirmishContext: String(status_value("fight_context", "none")) === "skirmish"

    readonly property real targetRatio: Math.max(0.0, Math.min(1.0, Number(status_value("focus_target_hp_ratio", 0.0))))
    readonly property bool targetStaggered: status_value("focus_target_staggered", false) === true
    readonly property bool targetGuardBroken: status_value("focus_target_guard_broken", false) === true
    readonly property bool targetPunishable: targetStaggered || targetGuardBroken

    function status_value(key, fallback) {
        if (!status || status[key] === undefined || status[key] === null) {
            return fallback;
        }
        return status[key];
    }

    // Keys the game view hands over while the equipment panel is open.
    function equipment_key(command, dx, dy) {
        if (!equipmentBag.open)
            return false;
        if (command === "navigate")
            equipmentBag.navigate(dx, dy);
        else if (command === "equip")
            equipmentBag.equip_selected();
        else if (command === "drop")
            equipmentBag.drop_selected();
        return true;
    }

    function key_for(actionId) {
        var revision = InputBindings.revision;
        var label = InputBindings.display_shortcut_for(actionId);
        return label && label.length > 0 ? label : "?";
    }

    function cooldown_ratio(remainingKey, totalKey) {
        var total = Number(status_value(totalKey, 0.0));
        if (total <= 0.0) {
            return 0.0;
        }
        return Math.max(0.0, Math.min(1.0, Number(status_value(remainingKey, 0.0)) / total));
    }

    function attack_sweep_rotation(direction) {
        switch (Number(direction)) {
        case 0:
            return -28;
        case 1:
            return 28;
        case 2:
            return -90;
        case 3:
            return 0;
        case 4:
            return 90;
        default:
            return 0;
        }
    }

    function vitality_color(ratio) {
        if (ratio <= 0.3) {
            return root.ember;
        }
        if (ratio <= 0.6) {
            return Qt.tint(root.ember, root.shade(Design.Theme.warning, 0.35));
        }
        return root.ember;
    }

    property bool focusProjected: false
    property real focusScreenX: 0
    property real focusScreenY: 0
    property real focusScreenHeight: 0

    property bool selfProjected: false
    property real selfScreenX: 0
    property real selfScreenY: 0

    function refresh_self_projection() {
        if (root.projector === null || !root.projector.ready || root.status_value("self_valid", false) !== true || String(root.status_value("fight_context", "none")) === "none") {
            root.selfProjected = false;
            return;
        }
        var head = root.projector.project(Number(root.status_value("self_x", 0)), Number(root.status_value("self_y", 0)) + 2.25, Number(root.status_value("self_z", 0)));
        if (head === null) {
            root.selfProjected = false;
            return;
        }
        root.selfProjected = true;
        root.selfScreenX = head.x;
        root.selfScreenY = head.y;
    }

    function refresh_focus_projection() {
        if (root.projector === null || !root.projector.ready || root.status_value("focus_marker_valid", false) !== true) {
            root.focusProjected = false;
            return;
        }
        var wx = Number(root.status_value("focus_marker_x", 0));
        var wy = Number(root.status_value("focus_marker_y", 0));
        var wz = Number(root.status_value("focus_marker_z", 0));
        var chest = root.projector.project(wx, wy + 1.15, wz);
        var feet = root.projector.project(wx, wy, wz);
        if (chest === null || feet === null) {
            root.focusProjected = false;
            return;
        }
        root.focusProjected = true;
        root.focusScreenX = chest.x;
        root.focusScreenY = chest.y;
        root.focusScreenHeight = Math.abs(feet.y - chest.y) * (1.8 / 1.15);
    }

    Connections {
        target: root.visible ? root.projector : null

        function onTickChanged() {
            root.refresh_focus_projection();
            root.refresh_self_projection();
        }
    }

    // Where the last blow came from. The lit edge sits on the side of the
    // screen the blow arrived from: ahead is the top, behind is the bottom.
    // Damage nobody struck (fire, poison) has no side and lights every edge.
    Item {
        id: damageVignette

        property real bearing: 0.0
        property bool sided: true
        property color tint: root.ember
        // How far in from the edge the light reaches, as a share of the way to
        // the centre. A blow from one side may reach deep; light on every edge
        // at once has to stay thin or it covers the fight.
        readonly property real depth: sided ? 0.48 : 0.26
        readonly property real reach: Math.sqrt(width * width + height * height)

        // Lights the edge for a hit of `strength` 0..1. The newest blow always
        // shows, because where the danger is now matters most. Damage nobody
        // struck only shows when it is the stronger, so the tick of a burn
        // cannot wipe out where the blow before it came from.
        function flash(fromOneSide, fromBearing, colour, strength) {
            var level = Math.min(1.0, strength) * Design.A11y.screenEffectIntensity;
            if (level <= 0.0 || (!fromOneSide && level < opacity))
                return;
            sided = fromOneSide;
            bearing = fromBearing;
            tint = colour;
            opacity = level;
            damageDecay.restart();
        }

        // How far the screen's edge lies from its centre along a bearing, as a
        // share of `reach`.
        function edge(angle) {
            var radians = angle * Math.PI / 180;
            var up = Math.abs(Math.cos(radians));
            var across = Math.abs(Math.sin(radians));
            return Math.min(up > 0.001 ? height / 2 / up : reach, across > 0.001 ? width / 2 / across : reach) / reach;
        }

        objectName: "rpgBlowVignette"
        anchors.fill: parent
        opacity: 0.0
        visible: opacity > 0.0
        clip: true

        Repeater {
            model: damageVignette.sided ? [0] : [0, 90, 180, 270]

            delegate: Rectangle {
                id: litEdge

                required property int modelData
                readonly property real edge: damageVignette.edge(rotation)

                objectName: "rpgBlowVignetteEdge"
                anchors.centerIn: parent
                width: damageVignette.reach
                height: damageVignette.reach
                rotation: damageVignette.bearing + modelData
                gradient: Gradient {
                    GradientStop {
                        position: 0.0
                        color: root.shade(damageVignette.tint, 0.72)
                    }
                    GradientStop {
                        position: 0.5 - litEdge.edge
                        color: root.shade(damageVignette.tint, 0.72)
                    }
                    GradientStop {
                        position: 0.5 - litEdge.edge * (1.0 - damageVignette.depth)
                        color: root.shade(damageVignette.tint, 0.0)
                    }
                    GradientStop {
                        position: 1.0
                        color: root.shade(damageVignette.tint, 0.0)
                    }
                }
            }
        }

        Behavior on opacity  {
            NumberAnimation {
                duration: 100
                easing.type: Easing.OutQuad
            }
        }
    }

    Rectangle {
        id: lowHealthPulse
        anchors.fill: parent
        color: "transparent"
        opacity: 0.0
        visible: opacity > 0.0

        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop {
                    position: 0.0
                    color: root.shade(root.ember, 0.42)
                }
                GradientStop {
                    position: 0.45
                    color: "transparent"
                }
                GradientStop {
                    position: 0.55
                    color: "transparent"
                }
                GradientStop {
                    position: 1.0
                    color: root.shade(root.ember, 0.42)
                }
            }
        }

        SequentialAnimation on opacity  {
            running: Design.A11y.screenEffectIntensity > 0.0 && root.healthRatio < 0.3 && root.healthRatio > 0.0
            loops: Animation.Infinite
            NumberAnimation {
                from: 0.0
                to: 0.55 * Design.A11y.screenEffectIntensity
                duration: 600
                easing.type: Easing.InOutSine
            }
            NumberAnimation {
                from: 0.55 * Design.A11y.screenEffectIntensity
                to: 0.0
                duration: 600
                easing.type: Easing.InOutSine
            }
        }
    }

    Rectangle {
        id: guardGlow
        anchors.fill: parent
        color: "transparent"
        visible: root.status_value("guard_active", false) === true && Design.A11y.screenEffectIntensity > 0.0
        opacity: visible ? 0.45 * Design.A11y.screenEffectIntensity : 0.0

        Rectangle {
            anchors.fill: parent
            anchors.margins: -2
            radius: root.scaled(12)
            color: "transparent"
            border.width: Math.max(2, root.scaled(4))
            border.color: root.shade(root.steel, 0.24)
        }

        Behavior on opacity  {
            NumberAnimation {
                duration: Design.Motion.fast
            }
        }
    }

    Item {
        id: perfectGuardFlash
        anchors.centerIn: parent
        width: root.scaled(190)
        height: width
        opacity: root.status_value("perfect_guard_active", false) === true ? 0.25 : 0.0
        visible: opacity > 0.0

        Rectangle {
            anchors.fill: parent
            radius: width / 2
            color: "transparent"
            border.width: Math.max(2, root.scaled(5))
            border.color: root.bone
        }

        Behavior on opacity  {
            NumberAnimation {
                duration: 60
            }
        }
    }

    Item {
        id: combatEntryFlash
        anchors.centerIn: parent
        width: root.scaled(230)
        height: width
        property color accentColor: root.steel
        opacity: 0.0
        visible: opacity > 0.0

        Rectangle {
            anchors.fill: parent
            radius: width / 2
            color: "transparent"
            border.width: Math.max(2, root.scaled(4))
            border.color: combatEntryFlash.accentColor
        }
    }

    Item {
        id: combatFrame
        anchors.fill: parent
        visible: root.lockedOn
        opacity: visible ? (0.55 + Math.min(0.3, root.comboStep * 0.08)) : 0.0

        readonly property color railColor: root.finisherReady ? root.bronzeBright : root.bronze

        Behavior on opacity  {
            NumberAnimation {
                duration: Design.Motion.normal
            }
        }

        Repeater {
            model: [-1, 1]

            delegate: Rectangle {
                required property int modelData

                anchors.left: modelData < 0 ? combatFrame.left : undefined
                anchors.right: modelData > 0 ? combatFrame.right : undefined
                anchors.top: combatFrame.top
                anchors.bottom: combatFrame.bottom
                width: root.scaled(96)
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop {
                        position: 0.0
                        color: modelData < 0 ? root.shade(combatFrame.railColor, 0.3) : "transparent"
                    }
                    GradientStop {
                        position: 1.0
                        color: modelData < 0 ? "transparent" : root.shade(combatFrame.railColor, 0.3)
                    }
                }
            }
        }
    }

    Item {
        id: attackSweep
        anchors.centerIn: parent
        width: root.scaled(240)
        height: width
        opacity: 0.0
        visible: opacity > 0.0

        Rectangle {
            anchors.centerIn: parent
            width: root.scaled(164)
            height: Math.max(2, root.scaled(6))
            radius: height / 2
            rotation: root.attack_sweep_rotation(root.status_value("attack_direction", 0))
            color: root.shade(root.bone, 0.82)
        }

        Rectangle {
            anchors.centerIn: parent
            width: root.scaled(108)
            height: Math.max(1, root.scaled(2))
            radius: height / 2
            rotation: root.attack_sweep_rotation(root.status_value("attack_direction", 0)) + 90
            color: root.shade(root.bronzeBright, 0.6)
        }
    }

    Item {
        id: dodgeTrail
        anchors.fill: parent
        opacity: 0.0
        visible: opacity > 0.0

        Repeater {
            model: [-1, 1]

            delegate: Rectangle {
                required property int modelData

                anchors.left: modelData < 0 ? dodgeTrail.left : undefined
                anchors.right: modelData > 0 ? dodgeTrail.right : undefined
                anchors.leftMargin: root.scaled(72)
                anchors.rightMargin: root.scaled(72)
                anchors.verticalCenter: dodgeTrail.verticalCenter
                width: root.scaled(180)
                height: Math.max(2, root.scaled(6))
                radius: height / 2
                rotation: modelData * 20
                color: root.shade(root.steel, 0.55)
            }
        }
    }

    Item {
        id: guardBreakShock
        anchors.centerIn: parent
        width: root.scaled(260)
        height: width
        opacity: 0.0
        visible: opacity > 0.0

        Rectangle {
            anchors.fill: parent
            radius: width / 2
            color: "transparent"
            border.width: Math.max(2, root.scaled(6))
            border.color: root.ember
        }
    }

    Repeater {
        model: [{
                "side": "left",
                "name": "rpgLeftThreatPip",
                "flag": "threat_left"
            }, {
                "side": "right",
                "name": "rpgRightThreatPip",
                "flag": "threat_right"
            }]

        delegate: Item {
            required property var modelData

            objectName: modelData.name
            anchors.left: modelData.side === "left" ? root.left : undefined
            anchors.right: modelData.side === "right" ? root.right : undefined
            anchors.leftMargin: root.scaled(22)
            anchors.rightMargin: root.scaled(22)
            anchors.verticalCenter: root.verticalCenter
            width: root.scaled(14)
            height: root.scaled(46)
            visible: root.skirmishContext && root.status_value(modelData.flag, false) === true
            opacity: visible ? 0.55 + 0.35 * root.slowPulse : 0.0

            Canvas {
                anchors.fill: parent
                readonly property bool pointsRight: modelData.side === "right"
                readonly property color pipColor: root.bronze

                onPipColorChanged: requestPaint()

                onPaint: {
                    var ctx = getContext("2d");
                    ctx.clearRect(0, 0, width, height);
                    ctx.beginPath();
                    if (pointsRight) {
                        ctx.moveTo(0, 0);
                        ctx.lineTo(width, height / 2);
                        ctx.lineTo(0, height);
                    } else {
                        ctx.moveTo(width, 0);
                        ctx.lineTo(0, height / 2);
                        ctx.lineTo(width, height);
                    }
                    ctx.closePath();
                    ctx.fillStyle = pipColor;
                    ctx.fill();
                }
            }
        }
    }

    Canvas {
        id: selfMarker
        objectName: "rpgSelfMarker"

        readonly property color fill: root.bronzeBright

        width: root.scaled(22)
        height: root.scaled(15)
        x: root.selfScreenX - width / 2
        y: root.selfScreenY - height
        visible: opacity > 0.0
        opacity: root.selfProjected ? 0.92 : 0.0

        onFillChanged: requestPaint()
        onPaint: {
            var ctx = getContext("2d");
            ctx.clearRect(0, 0, width, height);
            ctx.beginPath();
            ctx.moveTo(1, 1);
            ctx.lineTo(width - 1, 1);
            ctx.lineTo(width / 2, height - 1);
            ctx.closePath();
            ctx.fillStyle = fill;
            ctx.fill();
            ctx.lineWidth = Math.max(1.5, width * 0.09);
            ctx.strokeStyle = Qt.rgba(0, 0, 0, 0.8);
            ctx.stroke();
        }

        Behavior on opacity  {
            NumberAnimation {
                duration: Design.Motion.normal
            }
        }
    }

    Item {
        id: lockBrackets

        readonly property int armLength: root.scaled(root.lockedOn ? 20 : 15)
        readonly property int armThickness: Math.max(2, root.scaled(3))
        readonly property color armColor: root.lockedOn ? root.bronzeBright : root.shade(root.bone, 0.8)

        width: Math.max(root.scaled(38), Math.min(root.scaled(220), root.focusScreenHeight * (root.lockedOn ? 0.78 : 0.66)))
        height: width
        x: root.focusProjected ? root.focusScreenX - width / 2 : (parent.width - width) / 2
        y: root.focusProjected ? root.focusScreenY - height / 2 : (parent.height - height) / 2
        visible: root.focusProjected && root.status_value("focus_marker_valid", false) === true
        opacity: visible ? (root.lockedOn ? 0.95 : 0.7) : 0.0

        Behavior on width  {
            NumberAnimation {
                duration: Design.Motion.fast
                easing.type: Easing.OutQuad
            }
        }

        Behavior on opacity  {
            NumberAnimation {
                duration: Design.Motion.fast
            }
        }

        Repeater {
            model: [{
                    "hAnchor": "left",
                    "vAnchor": "top"
                }, {
                    "hAnchor": "right",
                    "vAnchor": "top"
                }, {
                    "hAnchor": "left",
                    "vAnchor": "bottom"
                }, {
                    "hAnchor": "right",
                    "vAnchor": "bottom"
                }]

            delegate: Item {
                required property var modelData

                width: lockBrackets.armLength
                height: lockBrackets.armLength
                anchors.left: modelData.hAnchor === "left" ? lockBrackets.left : undefined
                anchors.right: modelData.hAnchor === "right" ? lockBrackets.right : undefined
                anchors.top: modelData.vAnchor === "top" ? lockBrackets.top : undefined
                anchors.bottom: modelData.vAnchor === "bottom" ? lockBrackets.bottom : undefined

                Rectangle {
                    width: parent.width
                    height: lockBrackets.armThickness
                    radius: height / 2
                    color: lockBrackets.armColor
                    anchors.top: modelData.vAnchor === "top" ? parent.top : undefined
                    anchors.bottom: modelData.vAnchor === "bottom" ? parent.bottom : undefined
                }

                Rectangle {
                    width: lockBrackets.armThickness
                    height: parent.height
                    radius: width / 2
                    color: lockBrackets.armColor
                    anchors.left: modelData.hAnchor === "left" ? parent.left : undefined
                    anchors.right: modelData.hAnchor === "right" ? parent.right : undefined
                }
            }
        }
    }

    Item {
        id: crosshair
        objectName: "rpgCrosshair"

        width: root.scaled(54)
        height: width
        anchors.centerIn: parent
        visible: !equipmentBag.open
        opacity: root.status_value("guard_active", false) === true ? 0.4 : 0.96

        readonly property bool targetInRange: root.status_value("aim_candidate_in_range", false) === true
        readonly property color crossColor: (root.bowFullDraw || root.finisherReady) ? root.bronzeBright : (root.punishActive ? root.ember : (targetInRange || root.lockedOn ? root.bronze : root.shade(root.bone, 0.9)))
        readonly property real crossSize: root.finisherReady ? 1.16 : (targetInRange ? 1.1 : (root.comboStep >= 2 ? 1.06 : 1.0))
        readonly property int tickThickness: Math.max(2, root.scaled(3))
        readonly property int tickLength: root.scaled(15)
        property real tickGap: root.scaled(7) + root.bowSpreadPixels

        scale: crossSize

        Behavior on tickGap  {
            NumberAnimation {
                duration: 90
                easing.type: Easing.OutQuad
            }
        }

        Behavior on scale  {
            NumberAnimation {
                duration: Design.Motion.fast
                easing.type: Easing.OutBack
            }
        }

        Rectangle {
            anchors.centerIn: parent
            width: root.scaled(32)
            height: width
            radius: width / 2
            color: root.shade(root.iron, 0.18)
            border.width: Design.Metrics.borderThin
            border.color: root.shade(crosshair.crossColor, 0.28)
        }

        Rectangle {
            anchors.centerIn: parent
            width: Math.max(3, root.scaled(6))
            height: width
            radius: width / 2
            color: crosshair.crossColor
        }

        Rectangle {
            width: crosshair.tickThickness
            height: crosshair.tickLength
            color: crosshair.crossColor
            opacity: 0.9
            anchors.horizontalCenter: crosshair.horizontalCenter
            anchors.bottom: crosshair.verticalCenter
            anchors.bottomMargin: crosshair.tickGap
        }

        Rectangle {
            width: crosshair.tickThickness
            height: crosshair.tickLength
            color: crosshair.crossColor
            opacity: 0.9
            anchors.horizontalCenter: crosshair.horizontalCenter
            anchors.top: crosshair.verticalCenter
            anchors.topMargin: crosshair.tickGap
        }

        Rectangle {
            width: crosshair.tickLength
            height: crosshair.tickThickness
            color: crosshair.crossColor
            opacity: 0.9
            anchors.verticalCenter: crosshair.verticalCenter
            anchors.right: crosshair.horizontalCenter
            anchors.rightMargin: crosshair.tickGap
        }

        Rectangle {
            width: crosshair.tickLength
            height: crosshair.tickThickness
            color: crosshair.crossColor
            opacity: 0.9
            anchors.verticalCenter: crosshair.verticalCenter
            anchors.left: crosshair.horizontalCenter
            anchors.leftMargin: crosshair.tickGap
        }
    }

    Row {
        id: comboIndicator
        objectName: "rpgComboIndicator"

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.verticalCenter
        anchors.topMargin: root.scaled(44)
        spacing: root.scaled(5)
        opacity: root.comboStep > 0 ? 0.95 : 0.0
        visible: opacity > 0.0

        Behavior on opacity  {
            NumberAnimation {
                duration: Design.Motion.normal
            }
        }

        Repeater {
            model: 4

            delegate: Rectangle {
                required property int index

                readonly property bool lit: index < root.comboStep
                readonly property bool isFinisher: index === 3

                width: root.scaled(isFinisher ? 9 : 7)
                height: width
                anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                rotation: 45
                radius: 1
                color: lit ? (isFinisher ? root.bronzeBright : root.bronze) : root.shade(root.bone, 0.22)
                border.width: 1
                border.color: root.shade(root.iron, 0.6)
                opacity: lit && isFinisher ? (0.6 + 0.4 * root.slowPulse) : 1.0

                Behavior on color  {
                    ColorAnimation {
                        duration: Design.Motion.fast
                    }
                }
            }
        }
    }

    Canvas {
        id: drawRing
        objectName: "rpgBowDrawRing"
        anchors.centerIn: parent
        width: root.scaled(84)
        height: width
        visible: root.bowDrawing
        opacity: visible ? 1.0 : 0.0
        antialiasing: true

        readonly property real progress: root.bowDrawProgress
        readonly property color ringColor: root.bowStrained ? root.ember : (root.bowFullDraw ? root.bronzeBright : root.shade(root.bone, 0.85))

        onProgressChanged: requestPaint()
        onRingColorChanged: requestPaint()
        onVisibleChanged: requestPaint()

        onPaint: {
            var ctx = getContext("2d");
            ctx.reset();
            var cx = width / 2;
            var cy = height / 2;
            var radius = width / 2 - root.scaled(4);
            var start = -Math.PI / 2;
            ctx.lineWidth = Math.max(2, root.scaled(3));
            ctx.strokeStyle = Qt.rgba(0, 0, 0, 0.35);
            ctx.beginPath();
            ctx.arc(cx, cy, radius, 0, 2 * Math.PI);
            ctx.stroke();
            if (progress <= 0.0)
                return;
            ctx.strokeStyle = ringColor;
            ctx.lineCap = "round";
            ctx.beginPath();
            ctx.arc(cx, cy, radius, start, start + progress * 2 * Math.PI);
            ctx.stroke();
        }

        Behavior on opacity  {
            NumberAnimation {
                duration: Design.Motion.fast
            }
        }

        Rectangle {
            anchors.centerIn: parent
            width: parent.width + root.scaled(10)
            height: width
            radius: width / 2
            color: "transparent"
            border.width: Design.Metrics.borderFocus
            border.color: root.bronzeBright
            visible: root.bowFullDraw
            opacity: 0.35 + 0.35 * root.slowPulse
        }
    }

    Item {
        id: combatCallout
        objectName: "rpgCombatCallout"

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.verticalCenter
        anchors.bottomMargin: root.scaled(78)
        width: calloutLabel.implicitWidth + root.scaled(34)
        height: calloutLabel.implicitHeight + root.scaled(12)
        visible: root.guardBroken || root.punishActive || root.finisherReady
        opacity: visible ? 1.0 : 0.0

        readonly property color toneColor: root.guardBroken ? root.ember : (root.punishActive ? Design.Theme.warning : root.bronzeBright)

        Behavior on opacity  {
            NumberAnimation {
                duration: Design.Motion.fast
            }
        }

        Rectangle {
            anchors.fill: parent
            radius: Design.Metrics.radiusSmall
            color: root.shade(root.iron, 0.62)
            border.width: Design.Metrics.borderThin
            border.color: root.shade(combatCallout.toneColor, 0.55)
        }

        Text {
            id: calloutLabel
            anchors.centerIn: parent
            text: root.guardBroken ? qsTr("GUARD BROKEN") : (root.punishActive ? qsTr("PUNISH") : qsTr("FINISHER"))
            color: combatCallout.toneColor
            font.family: Design.Typography.family
            font.pixelSize: root.fontSize(Design.Typography.label)
            font.weight: Design.Typography.bold
            font.letterSpacing: Design.Typography.trackingWide
            style: Text.Outline
            styleColor: root.shade(root.iron, 0.8)
        }
    }

    Item {
        id: modeToast
        objectName: "rpgModeToast"

        property string text: ""

        function show(message) {
            modeToast.text = message;
            modeToastFade.restart();
        }

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.verticalCenter
        anchors.topMargin: root.scaled(74)
        width: toastLabel.implicitWidth + root.scaled(28)
        height: toastLabel.implicitHeight + root.scaled(10)
        opacity: 0.0
        visible: opacity > 0.0

        Rectangle {
            anchors.fill: parent
            radius: Design.Metrics.radiusSmall
            color: root.shade(root.iron, 0.88)
            border.width: Design.Metrics.borderThin
            border.color: root.shade(root.bronzeBright, 0.85)
        }

        Text {
            id: toastLabel
            anchors.centerIn: parent
            text: modeToast.text
            color: root.bone
            font.family: Design.Typography.family
            font.pixelSize: root.fontSize(Design.Typography.label)
            font.weight: Design.Typography.bold
            font.letterSpacing: Design.Typography.trackingWide
            style: Text.Outline
            styleColor: root.shade(root.iron, 0.92)
        }

        SequentialAnimation {
            id: modeToastFade

            NumberAnimation {
                target: modeToast
                property: "opacity"
                to: 1.0
                duration: Design.Motion.fast
            }
            PauseAnimation {
                duration: 1100
            }
            NumberAnimation {
                target: modeToast
                property: "opacity"
                to: 0.0
                duration: Design.Motion.normal
            }
        }
    }

    RpgEquipmentPanel {
        id: equipmentBag
        objectName: "rpgEquipmentBag"

        readonly property real freeTop: root.topInset + root.scaled(24)
        // Above the vitals and ability band, so the panel never covers them.
        readonly property real freeBottom: hudBand.y - root.scaled(14)

        host: root
        equipment: root.equipment
        open: root.status_value("equipment_bag_open", false) === true
        width: Math.min(root.width - root.scaled(48), root.scaled(1180))
        height: Math.max(root.scaled(360), Math.min(freeBottom - freeTop, root.scaled(760)))
        x: (root.width - width) / 2
        y: Math.max(0, Math.min(root.height - height, freeTop + (freeBottom - freeTop - height) / 2))
        z: 50
        onEquipRequested: function (key) {
            if (root.commander !== null && root.commander.equip_item)
                root.commander.equip_item(key);
        }
        onDropRequested: function (key) {
            if (root.commander !== null && root.commander.drop_item)
                root.commander.drop_item(key);
        }
        onCloseRequested: {
            if (root.commander !== null && root.commander.close_equipment_bag)
                root.commander.close_equipment_bag();
        }
    }

    // A weapon on the ground close by: what it is, and the key that takes it
    // once the commander stands over it.
    Item {
        id: takePrompt
        objectName: "rpgTakePrompt"

        // Refreshed only when the weapon or its distance changes; see the
        // equipment panel on why polled objects are not bound directly.
        property var nearby: ({})
        property string nearbySignature: ""
        property var nearbyIcon: ({})
        property string iconSignature: ""

        property bool present: false

        function refresh() {
            var next = root.equipment && root.equipment.nearby ? root.equipment.nearby : ({});
            takePrompt.present = next.name !== undefined && String(next.name).length > 0;
            // Once the weapon is gone the prompt fades on the last one it
            // showed, rather than on an empty record.
            if (!takePrompt.present)
                return;
            var signature = JSON.stringify(next);
            if (signature !== takePrompt.nearbySignature) {
                takePrompt.nearbySignature = signature;
                takePrompt.nearby = next;
                var icon = next.icon !== undefined ? next.icon : ({});
                var iconSignature = JSON.stringify(icon);
                if (iconSignature !== takePrompt.iconSignature) {
                    takePrompt.iconSignature = iconSignature;
                    takePrompt.nearbyIcon = icon;
                }
            }
        }

        Connections {
            target: root
            function onEquipmentChanged() {
                takePrompt.refresh();
            }
        }
        Component.onCompleted: refresh()
        readonly property bool inReach: present && nearby.in_reach === true
        readonly property color tierColor: nearby.tier === "rare" ? equipmentBag.rareColor : (nearby.tier === "improved" ? equipmentBag.improvedColor : equipmentBag.ordinaryColor)

        // Low on the screen, above the vitals band: in third person the
        // weapon itself lies just below the crosshair, and this must not hide it.
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: hudBand.top
        anchors.bottomMargin: root.scaled(18)
        width: takeRow.implicitWidth + root.scaled(28)
        height: takeRow.implicitHeight + root.scaled(14)
        opacity: present && !equipmentBag.open ? (inReach ? 1.0 : 0.78) : 0.0
        visible: opacity > 0.0

        Behavior on opacity  {
            NumberAnimation {
                duration: Design.Motion.fast
            }
        }

        Rectangle {
            anchors.fill: parent
            radius: Design.Metrics.radiusSmall
            color: root.shade(root.iron, 0.78)
            border.width: takePrompt.inReach ? Math.max(1, root.scaled(2)) : Design.Metrics.borderThin
            border.color: root.shade(takePrompt.tierColor, takePrompt.inReach ? 0.65 + 0.35 * root.slowPulse : 0.5)
        }

        Row {
            id: takeRow
            anchors.centerIn: parent
            spacing: root.scaled(10)

            Rectangle {
                visible: takePrompt.inReach
                anchors.verticalCenter: parent.verticalCenter
                width: takeKey.implicitWidth + root.scaled(12)
                height: takeKey.implicitHeight + root.scaled(6)
                radius: root.scaled(3)
                color: root.shade(root.bronzeBright, 0.9)

                Text {
                    id: takeKey
                    anchors.centerIn: parent
                    text: root.key_for("commander.take_weapon")
                    color: root.iron
                    font.family: Design.Typography.family
                    font.pixelSize: root.fontSize(Design.Typography.label)
                    font.weight: Design.Typography.bold
                }
            }

            WeaponIcon {
                anchors.verticalCenter: parent.verticalCenter
                width: root.scaled(34)
                height: root.scaled(34)
                icon: takePrompt.nearbyIcon
            }

            Column {
                anchors.verticalCenter: parent.verticalCenter

                Text {
                    text: takePrompt.inReach ? qsTr("Take %1").arg(takePrompt.nearby.name) : String(takePrompt.nearby.name)
                    color: root.shade(root.bone, 0.97)
                    font.family: Design.Typography.family
                    font.pixelSize: root.fontSize(Design.Typography.label)
                    font.weight: Design.Typography.bold
                }

                Text {
                    text: {
                        var parts = [String(takePrompt.nearby.tier_label), String(takePrompt.nearby.family_label)];
                        if (takePrompt.nearby.magic_label !== undefined && String(takePrompt.nearby.magic_label).length > 0)
                            parts.push(String(takePrompt.nearby.magic_label));
                        if (takePrompt.nearby.reserved === true)
                            parts.push(qsTr("kept for another side"));
                        else if (!takePrompt.inReach)
                            parts.push(qsTr("%1 m away").arg(Number(takePrompt.nearby.distance || 0).toFixed(0)));
                        return parts.join(" \u00b7 ");
                    }
                    color: takePrompt.tierColor
                    font.family: Design.Typography.family
                    font.pixelSize: root.fontSize(Design.Typography.caption)
                    font.weight: Design.Typography.bold
                }
            }
        }
    }

    // Weapons taken since the pack was last opened.
    Rectangle {
        id: newWeaponBadge
        objectName: "rpgNewWeaponBadge"

        readonly property int unseen: root.equipment && root.equipment.unseen !== undefined ? Number(root.equipment.unseen) : 0

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: root.reservedBottom + root.scaled(8)
        width: newWeaponLabel.implicitWidth + root.scaled(26)
        height: newWeaponLabel.implicitHeight + root.scaled(10)
        radius: height / 2
        color: root.shade(root.iron, 0.82)
        border.width: Math.max(1, root.scaled(2))
        border.color: root.shade(root.bronzeBright, 0.55 + 0.45 * root.slowPulse)
        opacity: unseen > 0 && !equipmentBag.open ? 1.0 : 0.0
        visible: opacity > 0.0

        Behavior on opacity  {
            NumberAnimation {
                duration: Design.Motion.normal
            }
        }

        Text {
            id: newWeaponLabel
            anchors.centerIn: parent
            text: newWeaponBadge.unseen === 1 ? qsTr("New weapon in the pack \u00b7 [%1]").arg(root.key_for("commander.equipment_bag")) : qsTr("%1 new weapons in the pack \u00b7 [%2]").arg(newWeaponBadge.unseen).arg(root.key_for("commander.equipment_bag"))
            color: root.shade(root.bronzeBright, 0.98)
            font.family: Design.Typography.family
            font.pixelSize: root.fontSize(Design.Typography.caption)
            font.weight: Design.Typography.bold
            font.letterSpacing: Design.Typography.trackingWide
        }
    }

    RpgBearingStrip {
        id: bearingStrip
        objectName: "rpgBearingStrip"

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.topMargin: root.topInset + root.scaled(26)
        width: Math.min(root.topWidth, root.width * 0.46, root.scaled(760))
        height: root.scaled(36)
        unit: root.uiScale
        fontPixels: root.fontSize(Design.Typography.caption)
        bearings: root.compass_bearings()
        viewYaw: Number(root.status_value("view_yaw", 0))
        visible: width >= root.scaled(120) && root.status_value("has_commander", false) === true
    }

    Item {
        id: controlsStrip
        objectName: "rpgControlsStrip"

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: bearingStrip.bottom
        anchors.topMargin: root.scaled(40)
        width: Math.min(root.topWidth, controlsFlow.childrenRect.width + root.scaled(24))
        height: controlsFlow.childrenRect.height + root.scaled(12)
        opacity: 0.0
        visible: opacity > 0.0 && root.topWidth >= root.scaled(144)

        readonly property var entries: {
            var movement = [root.key_for("commander.move_forward"), root.key_for("commander.strafe_left"), root.key_for("commander.move_back"), root.key_for("commander.strafe_right")].join(" / ");
            var controls = [[movement, qsTr("Move")], [root.key_for("commander.primary_action"), root.bowStance ? qsTr("Draw, release to shoot") : qsTr("Strike")], [root.key_for("commander.secondary_action"), qsTr("Guard")]];
            if (!root.bowStance)
                controls.push([root.key_for("commander.heavy_action"), qsTr("Heavy")]);
            controls.push([root.key_for("commander.cycle_lock_on"), qsTr("Lock on")], [root.key_for("commander.dodge"), qsTr("Dodge")]);
            if (root.status_value("can_switch_weapon", false) === true)
                controls.push([root.key_for("commander.toggle_weapon"), qsTr("Swap weapon")]);
            controls.push([root.key_for("commander.equipment_bag"), qsTr("Equipment")], [root.key_for("global.toggle_control_mode"), qsTr("Army view")], [root.key_for("commander.pause"), qsTr("Pause")]);
            return controls;
        }

        function reveal() {
            controlsStripFade.restart();
        }

        Rectangle {
            anchors.fill: parent
            radius: Design.Metrics.radiusMedium
            color: root.shade(root.iron, 0.55)
            border.width: Design.Metrics.borderThin
            border.color: root.shade(root.bronze, 0.4)
        }

        Flow {
            id: controlsFlow

            anchors.left: parent.left
            anchors.top: parent.top
            anchors.leftMargin: root.scaled(12)
            anchors.topMargin: root.scaled(6)
            width: Math.max(root.scaled(120), root.topWidth - root.scaled(56))
            spacing: root.scaled(14)

            Repeater {
                id: controlsRepeater
                model: controlsStrip.entries

                delegate: Row {
                    required property var modelData

                    spacing: root.scaled(5)

                    Rectangle {
                        width: Math.max(root.scaled(18), keyLabel.implicitWidth + root.scaled(8))
                        height: root.scaled(18)
                        radius: Design.Metrics.radiusSmall
                        color: root.shade(root.bronze, 0.9)
                        anchors.verticalCenter: parent.verticalCenter

                        Text {
                            id: keyLabel
                            anchors.centerIn: parent
                            text: modelData[0]
                            color: root.iron
                            font.family: Design.Typography.family
                            font.pixelSize: root.fontSize(Design.Typography.caption)
                            font.weight: Design.Typography.bold
                        }
                    }

                    Text {
                        text: modelData[1]
                        color: root.shade(root.bone, 0.9)
                        anchors.verticalCenter: parent.verticalCenter
                        font.family: Design.Typography.family
                        font.pixelSize: root.fontSize(Design.Typography.caption)
                    }
                }
            }
        }

        SequentialAnimation {
            id: controlsStripFade

            NumberAnimation {
                target: controlsStrip
                property: "opacity"
                to: 1.0
                duration: Design.Motion.normal
            }
            PauseAnimation {
                duration: 6500
            }
            NumberAnimation {
                target: controlsStrip
                property: "opacity"
                to: 0.0
                duration: Design.Motion.cinematic
            }
        }
    }

    onVisibleChanged: {
        if (root.visible)
            controlsStrip.reveal();
    }

    Item {
        id: hudBand
        objectName: "rpgHudBand"

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.bottomMargin: root.bottomInset + root.scaled(20)
        height: Math.max(vitalsPlate.height, Math.max(abilityColumn.height, targetPlate.height))

        readonly property int edgeMargin: root.scaled(24)

        Item {
            id: vitalsPlate
            objectName: "rpgVitalsPlate"

            anchors.left: parent.left
            anchors.leftMargin: hudBand.edgeMargin
            anchors.bottom: parent.bottom
            width: Math.min(root.scaled(372), root.width * 0.36)
            height: vitalsColumn.implicitHeight + 2 * root.scaled(11)

            Rectangle {
                anchors.fill: parent
                anchors.margins: -root.scaled(3)
                radius: Design.Metrics.radiusLarge
                color: root.shade(root.iron, 0.35)
            }

            Rectangle {
                anchors.fill: parent
                radius: Design.Metrics.radiusMedium
                border.width: Design.Metrics.borderThin
                border.color: root.shade(root.bronze, 0.75)
                gradient: Gradient {
                    GradientStop {
                        position: 0.0
                        color: root.shade(Design.Theme.panelLeather, 0.94)
                    }
                    GradientStop {
                        position: 1.0
                        color: root.shade(root.iron, 0.96)
                    }
                }
            }

            Rectangle {
                anchors.fill: parent
                anchors.margins: Math.max(2, root.scaled(3))
                radius: Design.Metrics.radiusSmall
                color: "transparent"
                border.width: Design.Metrics.borderThin
                border.color: root.shade(root.bone, 0.1)
            }

            Repeater {
                model: [{
                        "h": "left",
                        "v": "top"
                    }, {
                        "h": "right",
                        "v": "top"
                    }, {
                        "h": "left",
                        "v": "bottom"
                    }, {
                        "h": "right",
                        "v": "bottom"
                    }]

                delegate: Rectangle {
                    required property var modelData

                    width: Math.max(2, root.scaled(3))
                    height: width
                    radius: width / 2
                    color: root.shade(root.bronze, 0.8)
                    anchors.left: modelData.h === "left" ? vitalsPlate.left : undefined
                    anchors.right: modelData.h === "right" ? vitalsPlate.right : undefined
                    anchors.top: modelData.v === "top" ? vitalsPlate.top : undefined
                    anchors.bottom: modelData.v === "bottom" ? vitalsPlate.bottom : undefined
                    anchors.margins: root.scaled(6)
                }
            }

            ColumnLayout {
                id: vitalsColumn

                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: root.scaled(11)
                spacing: root.scaled(6)

                RowLayout {
                    Layout.fillWidth: true
                    spacing: root.scaled(8)

                    Text {
                        Layout.fillWidth: true
                        text: String(root.status_value("name", ""))
                        color: root.shade(root.bone, 0.88)
                        elide: Text.ElideRight
                        fontSizeMode: Text.HorizontalFit
                        minimumPixelSize: Math.round(root.fontSize(Design.Typography.caption) * 0.78)
                        font.family: Design.Typography.titleFamily
                        font.pixelSize: root.fontSize(Design.Typography.caption)
                        font.letterSpacing: Design.Typography.trackingNormal
                        font.capitalization: Font.AllUppercase
                        font.hintingPreference: Design.Typography.titleHinting
                        font.kerning: true
                    }

                    // The body, part by part. A part reddens as blows landing
                    // there take health, and turns solid once it is wounded
                    // and its penalty applies.
                    Item {
                        id: woundFigure

                        readonly property var wounds: root.status_value("wounds", [0, 0, 0, 0])
                        readonly property real unit: root.scaled(4)
                        property int struckRegion: -1

                        function flash(region) {
                            struckRegion = region;
                            woundFlashFade.restart();
                        }

                        function tone(region) {
                            var level = Math.min(1.0, Number(wounds[region] || 0));
                            if (region === struckRegion)
                                return root.bone;
                            if (level >= 1.0)
                                return root.ember;
                            return Qt.tint(root.shade(root.bone, 0.38), root.shade(root.ember, level * 0.75));
                        }

                        objectName: "rpgWoundFigure"
                        Layout.alignment: Qt.AlignVCenter
                        Layout.preferredWidth: unit * 5
                        Layout.preferredHeight: unit * 6.5
                        visible: Number(root.status_value("max_health", 0)) > 0

                        Timer {
                            id: woundFlashFade

                            interval: 260
                            onTriggered: woundFigure.struckRegion = -1
                        }

                        Rectangle {
                            objectName: "rpgWoundHead"
                            x: woundFigure.unit * 1.75
                            width: woundFigure.unit * 1.5
                            height: width
                            radius: width / 2
                            color: woundFigure.tone(0)
                        }

                        Rectangle {
                            objectName: "rpgWoundTorso"
                            x: woundFigure.unit * 1.5
                            y: woundFigure.unit * 1.75
                            width: woundFigure.unit * 2
                            height: woundFigure.unit * 2.25
                            radius: woundFigure.unit * 0.3
                            color: woundFigure.tone(1)
                        }

                        Repeater {
                            model: [0.25, 3.75]

                            delegate: Rectangle {
                                required property real modelData

                                objectName: "rpgWoundArm"
                                x: woundFigure.unit * modelData
                                y: woundFigure.unit * 1.75
                                width: woundFigure.unit
                                height: woundFigure.unit * 2.4
                                radius: width / 2
                                color: woundFigure.tone(2)
                            }
                        }

                        Repeater {
                            model: [1.5, 2.6]

                            delegate: Rectangle {
                                required property real modelData

                                objectName: "rpgWoundLeg"
                                x: woundFigure.unit * modelData
                                y: woundFigure.unit * 4.2
                                width: woundFigure.unit * 0.9
                                height: woundFigure.unit * 2.3
                                radius: width / 2
                                color: woundFigure.tone(3)
                            }
                        }
                    }

                    Text {
                        objectName: "rpgHealthValue"
                        Layout.alignment: Qt.AlignVCenter
                        visible: Number(root.status_value("max_health", 0)) > 0
                        text: qsTr("HP %1/%2").arg(Number(root.status_value("health", 0))).arg(Number(root.status_value("max_health", 0)))
                        color: root.shade(root.bone, 0.96)
                        font.family: Design.Typography.family
                        font.pixelSize: root.fontSize(Design.Typography.caption)
                        font.weight: Design.Typography.bold
                    }
                }

                RpgMeter {
                    objectName: "rpgHealthMeter"

                    Layout.fillWidth: true
                    Layout.preferredHeight: root.scaled(19)
                    value: root.healthRatio
                    ghostValue: root.healthRatio
                    ghostDuration: Design.Motion.reducedMotion ? 0 : 620
                    fillColor: Qt.darker(root.ember, 1.18)
                    frameColor: root.bronze
                    frameOpacity: 0.7
                    segments: 4
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: root.scaled(6)

                    RpgMeter {
                        objectName: "rpgStaminaMeter"

                        Layout.fillWidth: true
                        Layout.maximumWidth: vitalsColumn.width * 0.84
                        Layout.preferredHeight: root.scaled(10)
                        value: root.staminaRatio
                        fillColor: Qt.darker(Design.Theme.success, 1.35)
                        frameColor: root.staminaDenied > 0.0 ? root.ember : root.bronze
                        frameOpacity: 0.4 + 0.6 * root.staminaDenied
                        crest: false
                        starved: root.staminaRatio < 0.2
                    }

                    Text {
                        objectName: "rpgStaminaDenied"

                        text: root.staminaDenied > 0.0 ? qsTr("Winded") : qsTr("Stamina")
                        color: root.staminaDenied > 0.0 ? root.ember : root.shade(root.bone, 0.7)
                        elide: Text.ElideRight
                        font.family: Design.Typography.family
                        font.pixelSize: root.fontSize(Design.Typography.caption)
                        font.weight: Design.Typography.bold
                        font.letterSpacing: Design.Typography.trackingWide
                    }
                }

                RowLayout {
                    id: postureBar
                    objectName: "rpgPostureBar"

                    Layout.fillWidth: true
                    spacing: root.scaled(6)
                    opacity: root.postureRatio > 0.05 || root.guardBroken ? 1.0 : 0.0

                    Behavior on opacity  {
                        NumberAnimation {
                            duration: Design.Motion.normal
                        }
                    }

                    RpgMeter {
                        Layout.fillWidth: true
                        Layout.maximumWidth: vitalsColumn.width * 0.66
                        Layout.preferredHeight: root.scaled(8)
                        value: root.postureRatio
                        fillColor: root.postureRatio > 0.75 ? root.ember : Design.Theme.warning
                        frameColor: Design.Theme.warning
                        frameOpacity: 0.35
                        crest: false
                        segments: 6
                    }

                    Text {
                        objectName: "rpgPostureLabel"
                        text: root.guardBroken ? qsTr("Guard broken") : qsTr("Posture")
                        color: root.guardBroken || root.postureRatio > 0.75 ? root.ember : Design.Theme.warning
                        elide: Text.ElideRight
                        font.family: Design.Typography.family
                        font.pixelSize: root.fontSize(Design.Typography.caption)
                        font.weight: Design.Typography.bold
                        font.letterSpacing: Design.Typography.trackingWide
                    }
                }
            }
        }

        Item {
            id: targetPlate
            objectName: "rpgTargetPlate"

            readonly property int sideWidth: Math.max(vitalsPlate.width, abilityColumn.width)
            readonly property int available: root.width - 2 * (sideWidth + hudBand.edgeMargin + root.scaled(16))

            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            width: Math.max(0, Math.min(root.scaled(330), available))
            height: targetColumn.implicitHeight + 2 * root.scaled(10)
            visible: Number(root.status_value("focus_target_max_hp", 0)) > 0 && width >= root.scaled(150)
            opacity: visible ? 1.0 : 0.0

            Behavior on opacity  {
                NumberAnimation {
                    duration: Design.Motion.fast
                }
            }

            Rectangle {
                anchors.fill: parent
                anchors.margins: -root.scaled(3)
                radius: Design.Metrics.radiusLarge
                color: root.shade(root.iron, 0.35)
            }

            Rectangle {
                anchors.fill: parent
                radius: Design.Metrics.radiusMedium
                border.width: Design.Metrics.borderThin
                border.color: root.shade(root.lockedOn ? root.bronze : root.bone, root.lockedOn ? 0.7 : 0.24)
                gradient: Gradient {
                    GradientStop {
                        position: 0.0
                        color: root.shade(Design.Theme.panelLeather, 0.9)
                    }
                    GradientStop {
                        position: 1.0
                        color: root.shade(root.iron, 0.94)
                    }
                }
            }

            ColumnLayout {
                id: targetColumn

                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: root.scaled(10)
                spacing: root.scaled(5)

                RowLayout {
                    Layout.fillWidth: true
                    spacing: root.scaled(6)

                    Rectangle {
                        Layout.alignment: Qt.AlignVCenter
                        Layout.preferredWidth: root.scaled(8)
                        Layout.preferredHeight: root.scaled(8)
                        rotation: 45
                        radius: 1
                        color: root.lockedOn ? root.bronzeBright : root.shade(root.bone, 0.45)
                    }

                    Text {
                        text: qsTr("TARGET")
                        color: root.shade(root.bone, 0.5)
                        font.family: Design.Typography.family
                        font.pixelSize: root.fontSize(Design.Typography.caption)
                        font.weight: Design.Typography.bold
                        font.letterSpacing: Design.Typography.trackingWide
                    }

                    Text {
                        Layout.fillWidth: true
                        text: String(root.status_value("focus_target_name", ""))
                        color: root.shade(root.bone, 0.95)
                        elide: Text.ElideRight
                        fontSizeMode: Text.HorizontalFit
                        minimumPixelSize: Math.round(root.fontSize(Design.Typography.label) * 0.74)
                        horizontalAlignment: Text.AlignRight
                        font.family: Design.Typography.titleFamily
                        font.pixelSize: root.fontSize(Design.Typography.label)
                        font.letterSpacing: Design.Typography.trackingTitle
                        font.capitalization: Font.AllUppercase
                        font.hintingPreference: Design.Typography.titleHinting
                        font.kerning: true
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: root.scaled(6)

                    RpgMeter {
                        objectName: "rpgTargetMeter"

                        Layout.fillWidth: true
                        Layout.preferredHeight: root.scaled(12)
                        value: root.targetRatio
                        fillColor: root.targetPunishable ? root.bronzeBright : root.shade(root.bone, 0.78)
                        frameColor: root.bone
                        frameOpacity: 0.25
                        crest: false
                    }

                    Text {
                        Layout.preferredWidth: root.scaled(38)
                        text: qsTr("%1%").arg(Math.round(root.targetRatio * 100))
                        color: root.shade(root.bone, 0.8)
                        horizontalAlignment: Text.AlignRight
                        font.family: Design.Typography.family
                        font.pixelSize: root.fontSize(Design.Typography.label)
                        font.weight: Design.Typography.bold
                    }
                }

                Text {
                    Layout.fillWidth: true
                    text: root.targetGuardBroken ? qsTr("GUARD BROKEN") : qsTr("STAGGERED")
                    color: Design.Theme.warning
                    elide: Text.ElideRight
                    visible: root.targetPunishable
                    font.family: Design.Typography.family
                    font.pixelSize: root.fontSize(Design.Typography.caption)
                    font.weight: Design.Typography.bold
                    font.letterSpacing: Design.Typography.trackingWide
                }
            }
        }

        Column {
            id: abilityColumn

            anchors.right: parent.right
            anchors.rightMargin: hudBand.edgeMargin
            anchors.bottom: parent.bottom
            spacing: root.scaled(7)

            readonly property int tileSize: root.scaled(70)

            Rectangle {
                id: weaponStanceChip
                objectName: "rpgWeaponStanceChip"

                anchors.right: parent.right
                width: stanceLabel.implicitWidth + root.scaled(18)
                height: root.scaled(22)
                radius: Design.Metrics.radiusSmall
                color: root.shade(root.iron, 0.9)
                border.width: Design.Metrics.borderThin
                border.color: root.shade(root.bronze, 0.6)
                visible: root.status_value("can_switch_weapon", false) === true

                Text {
                    id: stanceLabel
                    anchors.centerIn: parent
                    text: qsTr("%1  ·  %2 to swap").arg(root.bowStance ? qsTr("BOW") : qsTr("BLADE")).arg(root.key_for("commander.toggle_weapon"))
                    color: root.shade(root.bone, 0.85)
                    font.family: Design.Typography.family
                    font.pixelSize: root.fontSize(Design.Typography.caption)
                    font.weight: Design.Typography.bold
                    font.letterSpacing: Design.Typography.trackingWide
                }
            }

            Row {
                id: abilityCooldowns
                objectName: "rpgAbilityCooldowns"

                anchors.right: parent.right
                spacing: root.scaled(9)

                Repeater {
                    model: {
                        var tiles = [{
                                "name": qsTr("SPECIAL"),
                                "action": "commander.special_action",
                                "cdKey": "shield_bash_cooldown_remaining",
                                "totalKey": "shield_bash_cooldown",
                                "readyKey": "shield_bash_ready"
                            }, {
                                "name": qsTr("RUSH"),
                                "action": "commander.ability_vanguard_rush",
                                "cdKey": "vanguard_rush_cooldown_remaining",
                                "totalKey": "vanguard_rush_cooldown",
                                "readyKey": "vanguard_rush_ready"
                            }, {
                                "name": qsTr("WIND"),
                                "action": "commander.ability_second_wind",
                                "cdKey": "second_wind_cooldown_remaining",
                                "totalKey": "second_wind_cooldown",
                                "readyKey": "second_wind_ready"
                            }];
                        if (root.status_value("aura_available", false) === true || root.status_value("aura_active", false) === true)
                            tiles.push({
                                    "name": qsTr("AURA"),
                                    "action": "commander.ability_aura",
                                    "cdKey": "aura_cooldown_remaining",
                                    "totalKey": "aura_cooldown",
                                    "readyKey": "aura_ready",
                                    "activeKey": "aura_active",
                                    "activeRemainingKey": "aura_remaining",
                                    "activeTotalKey": "aura_duration"
                                });
                        tiles.push({
                                "name": qsTr("RALLY"),
                                "action": "commander.rally",
                                "cdKey": "rally_cooldown_remaining",
                                "totalKey": "rally_cooldown",
                                "readyKey": "rally_ready",
                                "activeKey": "rally_in_progress"
                            });
                        return tiles;
                    }

                    delegate: Item {
                        id: abilityTile
                        required property var modelData

                        readonly property real denied: root.deniedAction === abilityTile.modelData.action ? root.deniedPulse : 0.0
                        readonly property bool isActive: abilityTile.modelData.activeKey !== undefined && root.status_value(abilityTile.modelData.activeKey, false) === true
                        readonly property bool isReady: !abilityTile.isActive && root.status_value(abilityTile.modelData.readyKey, true) === true
                        readonly property real cdRatio: abilityTile.isActive ? (abilityTile.modelData.activeRemainingKey !== undefined ? 1.0 - root.cooldown_ratio(abilityTile.modelData.activeRemainingKey, abilityTile.modelData.activeTotalKey) : 0.0) : root.cooldown_ratio(abilityTile.modelData.cdKey, abilityTile.modelData.totalKey)

                        objectName: "rpgAbilityTile_" + abilityTile.modelData.action
                        width: Math.max(abilityColumn.tileSize, tileLabels.implicitWidth + root.scaled(22))
                        height: Math.max(abilityColumn.tileSize, tileLabels.implicitHeight + keycap.height + root.scaled(20))
                        transform: Translate {
                            x: Design.Motion.reducedMotion ? 0 : Math.sin(abilityTile.denied * Math.PI * 6.0) * root.scaled(3) * abilityTile.denied
                        }

                        Rectangle {
                            id: tileFace
                            anchors.fill: parent
                            radius: Design.Metrics.radiusMedium
                            border.color: abilityTile.denied > 0.0 ? root.ember : (abilityTile.isActive ? root.bronzeBright : (abilityTile.isReady ? root.shade(root.bronze, 0.95) : root.shade(root.bone, 0.24)))
                            border.width: abilityTile.isActive || abilityTile.denied > 0.0 ? Design.Metrics.borderFocus : Design.Metrics.borderThin
                            clip: true
                            gradient: Gradient {
                                GradientStop {
                                    position: 0.0
                                    color: root.shade(Design.Theme.panelLeather, 0.94)
                                }
                                GradientStop {
                                    position: 1.0
                                    color: root.shade(root.iron, 0.96)
                                }
                            }

                            Rectangle {
                                anchors.left: parent.left
                                anchors.bottom: parent.bottom
                                width: parent.width * (1.0 - abilityTile.cdRatio)
                                height: Math.max(2, root.scaled(4))
                                visible: !abilityTile.isReady && width > 0
                                color: root.shade(root.bronze, 0.8)

                                Behavior on width  {
                                    NumberAnimation {
                                        duration: Design.Motion.fast
                                    }
                                }
                            }

                            Behavior on border.color  {
                                ColorAnimation {
                                    duration: Design.Motion.normal
                                }
                            }
                        }

                        Rectangle {
                            anchors.fill: parent
                            anchors.margins: Math.max(2, root.scaled(4))
                            radius: Design.Metrics.radiusSmall
                            color: "transparent"
                            border.width: Design.Metrics.borderThin
                            border.color: abilityTile.isReady ? root.shade(root.bone, 0.16) : "transparent"
                        }

                        Rectangle {
                            id: keycap
                            anchors.top: parent.top
                            anchors.right: parent.right
                            anchors.topMargin: root.scaled(6)
                            anchors.rightMargin: root.scaled(6)
                            width: Math.max(root.scaled(17), keycapLabel.implicitWidth + root.scaled(6))
                            height: root.scaled(17)
                            radius: Design.Metrics.radiusSmall
                            color: abilityTile.isReady ? root.shade(root.bronze, 0.95) : root.shade(root.bone, 0.26)

                            Text {
                                id: keycapLabel
                                objectName: "rpgAbilityKey_" + abilityTile.modelData.action
                                anchors.centerIn: parent
                                text: root.key_for(abilityTile.modelData.action)
                                color: abilityTile.isReady ? root.iron : root.shade(root.bone, 0.6)
                                font.family: Design.Typography.family
                                font.pixelSize: root.fontSize(Design.Typography.caption)
                                font.weight: Design.Typography.bold
                            }
                        }

                        Column {
                            id: tileLabels
                            anchors.horizontalCenter: parent.horizontalCenter
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: root.scaled(9)
                            spacing: root.scaled(2)

                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: abilityTile.modelData.name
                                color: abilityTile.isReady ? root.shade(root.bone, 0.96) : root.shade(root.bone, 0.62)
                                font.family: Design.Typography.family
                                font.pixelSize: root.fontSize(Design.Typography.label)
                                font.weight: Design.Typography.bold
                                font.letterSpacing: Design.Typography.trackingTitle
                            }

                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: abilityTile.isActive ? (abilityTile.modelData.activeRemainingKey !== undefined ? qsTr("ON %1").arg(Math.ceil(Number(root.status_value(abilityTile.modelData.activeRemainingKey, 0.0)))) : qsTr("ON")) : (abilityTile.isReady ? qsTr("READY") : Math.ceil(Number(root.status_value(abilityTile.modelData.cdKey, 0.0))).toString())
                                color: abilityTile.isActive ? root.bronzeBright : (abilityTile.isReady ? root.shade(root.bronze, 0.95) : root.shade(root.bone, 0.72))
                                font.family: Design.Typography.family
                                font.pixelSize: root.fontSize(Design.Typography.caption)
                                font.weight: Design.Typography.medium
                                font.letterSpacing: Design.Typography.trackingTitle
                            }
                        }
                    }
                }
            }
        }
    }

    property real staminaDenied: 0.0
    property string deniedAction: ""
    property real deniedPulse: 0.0

    NumberAnimation on deniedPulse  {
        id: deniedPulseFade
        running: false
        from: 1.0
        to: 0.0
        duration: 650
        easing.type: Easing.OutQuad
    }

    function deny(action) {
        if (action === "commander.cycle_lock_on") {
            modeToast.show(qsTr("NO TARGET IN REACH"));
            return;
        }
        root.deniedAction = action;
        deniedPulseFade.restart();
    }

    NumberAnimation on staminaDenied  {
        id: staminaDeniedFade
        running: false
        from: 1.0
        to: 0.0
        duration: 900
        easing.type: Easing.InQuad
    }

    property int _prevCommanderId: 0
    property string _prevCameraMode: ""
    property string _prevWeaponStance: ""
    property real _prevOutcomeAge: -1.0
    property int _prevRefusalSequence: -1
    property real _prevHealth: -1.0
    property int _prevBlowSequence: -1
    property bool _prevAttacking: false
    property bool _prevGuardBroken: false
    property bool _prevPerfectGuard: false
    property bool _prevDodge: false
    property bool _prevLockedTarget: false

    onStatusChanged: {
        var hp = root.healthRatio;
        var attacking = root.status_value("is_attacking", false) === true;
        var guardBroken = root.guardBroken;
        var perfectGuard = root.status_value("perfect_guard_active", false) === true;
        var dodgeActive = root.status_value("dodge_active", false) === true;
        var hasLockedTarget = root.lockedOn;
        var blowSequence = Number(root.status_value("blow_sequence", 0));
        var struck = _prevBlowSequence >= 0 && blowSequence !== _prevBlowSequence;
        var blowOutcome = Number(root.status_value("blow_outcome", 0));
        // Outcomes: 0 hurt, 1 blocked, 2 perfect guard, 3 dodged, 4 guard broken.
        // A parry and a dodge already have flashes of their own.
        var hurt = blowOutcome === 0 || blowOutcome === 4;
        if (struck && (hurt || blowOutcome === 1)) {
            var weight = hurt ? Math.min(1.0, 0.35 + Number(root.status_value("blow_severity", 0.0)) * 8.0) : 0.4;
            damageVignette.flash(true, Number(root.status_value("blow_screen_bearing", 0.0)), hurt ? root.ember : root.bronze, weight * 0.85);
            if (hurt)
                woundFigure.flash(Number(root.status_value("blow_region", 1)));
        } else if (!struck && _prevHealth >= 0.0 && hp < _prevHealth) {
            // Nobody struck this one, so its light follows what it cost and
            // nothing else: the small ticks of a burn stay off the screen.
            damageVignette.flash(false, 0.0, root.ember, (_prevHealth - hp) * 10.0 * 0.5);
        }
        _prevBlowSequence = blowSequence;
        if (attacking && !_prevAttacking) {
            attackSweep.opacity = 0.85;
            attackSweepDecay.restart();
        }
        if (perfectGuard && !_prevPerfectGuard) {
            combatEntryFlash.accentColor = root.bone;
            combatEntryFlash.opacity = 0.24;
            combatEntryDecay.restart();
        }
        if (guardBroken && !_prevGuardBroken) {
            guardBreakShock.opacity = 0.26;
            guardBreakDecay.restart();
        }
        if (dodgeActive && !_prevDodge) {
            dodgeTrail.opacity = 0.42;
            dodgeTrailDecay.restart();
        }
        var hasCommander = root.status_value("has_commander", false) === true;
        var commanderId = hasCommander ? Number(root.status_value("id", 0)) : 0;
        if (!hasCommander || commanderId !== _prevCommanderId) {
            _prevCommanderId = commanderId;
            _prevCameraMode = hasCommander ? String(root.status_value("camera_mode", "")) : "";
            _prevWeaponStance = hasCommander ? String(root.status_value("weapon_stance", "")) : "";
        }
        var cameraMode = hasCommander ? String(root.status_value("camera_mode", "")) : "";
        if (_prevCameraMode !== "" && cameraMode !== "" && cameraMode !== _prevCameraMode)
            modeToast.show(cameraMode === "Close" ? qsTr("CAMERA  ·  CLOSE") : qsTr("CAMERA  ·  CHASE"));
        _prevCameraMode = cameraMode;
        var stance = hasCommander ? String(root.status_value("weapon_stance", "")) : "";
        if (_prevWeaponStance !== "" && stance !== "" && stance !== _prevWeaponStance)
            modeToast.show(stance === "bow" ? qsTr("BOW DRAWN") : qsTr("BLADE DRAWN"));
        _prevWeaponStance = stance;
        var outcomeAge = Number(root.status_value("last_input_outcome_age", 0.0));
        if (Number(root.status_value("last_input_outcome", 0)) === 2 && _prevOutcomeAge >= 0.0 && outcomeAge < _prevOutcomeAge)
            staminaDeniedFade.restart();
        _prevOutcomeAge = outcomeAge;
        var refusalSequence = Number(root.status_value("refusal_sequence", -1));
        if (_prevRefusalSequence >= 0 && refusalSequence >= 0 && refusalSequence !== _prevRefusalSequence)
            root.deny(String(root.status_value("refusal_action", "")));
        _prevRefusalSequence = refusalSequence;
        if (hasLockedTarget && !_prevLockedTarget) {
            combatEntryFlash.accentColor = root.bronze;
            combatEntryFlash.opacity = 0.14;
            combatEntryDecay.restart();
        }
        _prevHealth = hp;
        _prevAttacking = attacking;
        _prevGuardBroken = guardBroken;
        _prevPerfectGuard = perfectGuard;
        _prevDodge = dodgeActive;
        _prevLockedTarget = hasLockedTarget;
    }

    Timer {
        id: damageDecay
        interval: 16
        repeat: true
        onTriggered: {
            damageVignette.opacity = Math.max(0.0, damageVignette.opacity - 0.04);
            if (damageVignette.opacity <= 0.0) {
                damageDecay.stop();
            }
        }
    }

    Timer {
        id: combatEntryDecay
        interval: 16
        repeat: true
        onTriggered: {
            combatEntryFlash.opacity = Math.max(0.0, combatEntryFlash.opacity - 0.025);
            if (combatEntryFlash.opacity <= 0.0) {
                combatEntryDecay.stop();
            }
        }
    }

    Timer {
        id: attackSweepDecay
        interval: 16
        repeat: true
        onTriggered: {
            attackSweep.opacity = Math.max(0.0, attackSweep.opacity - 0.05);
            if (attackSweep.opacity <= 0.0) {
                attackSweepDecay.stop();
            }
        }
    }

    Timer {
        id: dodgeTrailDecay
        interval: 16
        repeat: true
        onTriggered: {
            dodgeTrail.opacity = Math.max(0.0, dodgeTrail.opacity - 0.04);
            if (dodgeTrail.opacity <= 0.0) {
                dodgeTrailDecay.stop();
            }
        }
    }

    Timer {
        id: guardBreakDecay
        interval: 16
        repeat: true
        onTriggered: {
            guardBreakShock.opacity = Math.max(0.0, guardBreakShock.opacity - 0.03);
            if (guardBreakShock.opacity <= 0.0) {
                guardBreakDecay.stop();
            }
        }
    }
}
