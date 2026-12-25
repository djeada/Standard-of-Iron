import QtQuick 2.15
import QtQuick.Layouts 2.15
import StandardOfIron.Core 1.0
import StandardOfIron.Design 1.0 as Design

Item {
    id: root
    anchors.fill: parent

    property real bottomInset: 0
    property real topInset: 0
    // He points at the ground to plant his flag, and does not aim at anybody.
    property bool plantingFlag: false
    property real topSideInset: 0
    property var status: ({})
    property var projector: null
    property var missionTarget: null
    // The commander view model, for the equipment panel's orders. Null in
    // tools that only show the overlay.
    property var commander: null
    readonly property var equipment: status_value("equipment", ({}))
    readonly property var progress: equipment.progress || ({})
    readonly property var market: equipment.market || ({})
    readonly property bool equipmentOpen: equipmentBag.open

    readonly property real reservedBottom: hudBand.height + hudBand.anchors.bottomMargin + root.scaled(12)
    // The field's bearings, plus the way to the objectives in hand.
    function compass_bearings() {
        var found = root.status_value("bearings", []);
        var mission = (typeof game !== 'undefined' && game) ? game.mission : null;
        var showMarket = root.market.name && !root.market.in_reach && !controlsStrip.inCombat && !comboIndicator.visible;
        if ((!mission && !root.missionTarget && !showMarket) || root.status_value("self_valid", false) !== true)
            return found;
        var stages = root.missionTarget ? [root.missionTarget] : mission && mission.stages || [];
        var selfX = Number(root.status_value("self_x", 0));
        var selfZ = Number(root.status_value("self_z", 0));
        var yaw = Number(root.status_value("view_yaw", 0));
        var marked = [];
        for (var i = 0; i < found.length; ++i)
            marked.push(found[i]);
        function mark(kind, x, z, label) {
            var dx = Number(x) - selfX;
            var dz = Number(z) - selfZ;
            if (!isFinite(dx) || !isFinite(dz) || (dx === 0 && dz === 0))
                return;
            var turn = bearingStrip.wrap(Math.atan2(dx, dz) * 180 / Math.PI - yaw);
            marked.push({
                    "kind": kind,
                    "bearing": -turn,
                    "distance": Math.sqrt(dx * dx + dz * dz),
                    "label": label
                });
        }
        if (showMarket)
            mark("market", root.market.x, root.market.z, root.market.name);
        var errands = mission && mission.errands || [];
        for (var e = 0; e < errands.length; ++e) {
            // A hunter and a running clock matter most in the thick of a fight.
            if (errands[e].foe || errands[e].running || !controlsStrip.inCombat)
                mark(errands[e].foe ? "enemy_commander" : "errand", errands[e].x, errands[e].z, errands[e].name);
        }
        var smoke = mission && mission.convoy && mission.convoy.smoke || [];
        for (var c = 0; c < smoke.length; ++c)
            mark("smoke", smoke[c].x, smoke[c].z, qsTr("Camp smoke"));
        for (var s = 0; s < stages.length; ++s) {
            var stage = stages[s];
            if (!stage || stage.complete || (!root.missionTarget && !stage.has_target))
                continue;
            if (!root.missionTarget && !mission.stages_mirror_victory_conditions && s !== mission.active_index)
                continue;
            mark("objective", stage.world_x, stage.world_z, root.missionTarget ? stage.name : "");
        }
        return marked;
    }

    readonly property real reservedTop: bearingStrip.y + bearingStrip.height + root.scaled(35)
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
    readonly property color bone: Design.Theme.textPrimary
    readonly property color lime: Design.Theme.limewash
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

    readonly property real verticalFovDegrees: Math.max(20.0, Math.min(110.0, Number(status_value("camera_fov_degrees", 68.0))))

    readonly property real focalPixels: (root.height * 0.5) / Math.tan(verticalFovDegrees * Math.PI / 360.0)

    readonly property real bowSpreadPixels: bowStance ? Math.min(root.height * 0.24, focalPixels * Math.tan(Math.min(28.0, Number(status_value("bow_spread_degrees", 0.0))) * Math.PI / 180.0)) : 0.0

    readonly property real healthRatio: Math.max(0.0, Math.min(1.0, Number(status_value("health_ratio", 1.0))))
    readonly property real staminaRatio: Math.max(0.0, Math.min(1.0, Number(status_value("stamina_ratio", 1.0))))
    // He has run himself out and cannot run again until some breath is back.
    readonly property bool winded: status_value("winded", false) === true
    readonly property bool breathless: winded || staminaDenied > 0.0
    readonly property real postureRatio: Math.max(0.0, Math.min(1.0, Number(status_value("posture_ratio", 0.0))))
    readonly property bool punishActive: status_value("punish_active", false) === true
    readonly property bool guardBroken: status_value("guard_broken", false) === true
    readonly property bool guarding: status_value("guard_active", false) === true
    readonly property bool canSwitchWeapon: status_value("can_switch_weapon", false) === true
    readonly property bool auraAvailable: status_value("aura_available", false) === true || status_value("aura_active", false) === true
    readonly property bool targetInReach: status_value("focus_in_reach", false) === true
    readonly property real incomingStrength: Math.min(1, Number(status_value("incoming_tell_intensity", 0)))
    readonly property bool unblockable: incomingStrength > 0 && status_value("incoming_unblockable", false) === true
    readonly property bool lockedOn: status_value("focus_marker_locked", false) === true
    // The animal under him, "horse" or "elephant".
    readonly property string mount: String(status_value("mount", ""))
    readonly property real mountHealth: Math.max(0.0, Math.min(1.0, Number(status_value("mount_health_ratio", 1.0))))
    // Whom he is up against. A champion is the one enemy on this ground worth naming.
    readonly property var champion: status_value("champion_present", false) === true && !equipmentOpen ? opponent_record("champion_", "champion_hp") : null
    readonly property var focusTarget: Number(status_value("focus_target_max_hp", 0)) > 0 && !equipmentOpen ? opponent_record("focus_target_", "focus_target_hp") : null

    function opponent_record(key, health) {
        return {
            "id": Number(status_value(key + "id", 0)),
            "name": String(status_value(key + "name", "")),
            "nation": String(status_value(key + "nation", "")),
            "epithet": String(status_value(key + "epithet", "")),
            "health": Number(status_value(health, 0)),
            "max_health": Number(status_value(key + "max_hp", 0)),
            "ratio": Math.max(0, Math.min(1, Number(status_value(key + "hp_ratio", 0)))),
            "poise": Number(status_value(key + "poise", -1)),
            "state": status_value(key + "guard_broken", false) === true ? qsTr("Guard broken") : status_value(key + "staggered", false) === true ? qsTr("Staggered") : ""
        };
    }

    readonly property bool skirmishContext: String(status_value("fight_context", "none")) === "skirmish"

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
        if (command === "tab")
            equipmentBag.switch_tab(dx);
        else if (command === "navigate")
            equipmentBag.navigate(dx, dy);
        else if (command === "equip")
            equipmentBag.equip_selected();
        else if (command === "drop")
            equipmentBag.drop_selected();
        return true;
    }

    function key_for(actionId) {
        var revision = InputBindings.revision;
        var label = InputBindings.display_shortcut_for(actionId) || InputBindings.display_shortcut_for(actionId, 1);
        return label && label.length > 0 ? label : "?";
    }

    function combo_key(actionId) {
        const revision = InputBindings.revision;
        const key = InputBindings.shortcut_for(actionId) || InputBindings.shortcut_for(actionId, 1);
        switch (key) {
        case "Mouse Left":
            return qsTr("LMB");
        case "Mouse Right":
            return qsTr("RMB");
        case "Mouse Middle":
            return qsTr("MMB");
        default:
            return key_for(actionId);
        }
    }

    function cooldown_ratio(remainingKey, totalKey) {
        var total = Number(status_value(totalKey, 0.0));
        if (total <= 0.0) {
            return 0.0;
        }
        return Math.max(0.0, Math.min(1.0, Number(status_value(remainingKey, 0.0)) / total));
    }

    property bool focusProjected: false
    property real focusScreenX: 0
    property real focusScreenY: 0
    property real focusScreenHeight: 0

    function refresh_focus_projection() {
        if (root.projector === null || !root.projector.ready || root.status_value("focus_marker_valid", false) !== true) {
            root.focusProjected = false;
            return;
        }
        var wx = Number(root.status_value("focus_marker_x", 0));
        var wy = Number(root.status_value("focus_marker_y", 0));
        var wz = Number(root.status_value("focus_marker_z", 0));
        var height = Number(root.status_value("focus_marker_height", 0));
        var head = root.projector.project(wx, wy + height, wz);
        var feet = root.projector.project(wx, wy, wz);
        if (head === null || feet === null) {
            root.focusProjected = false;
            return;
        }
        root.focusProjected = true;
        root.focusScreenX = (head.x + feet.x) / 2;
        root.focusScreenY = (head.y + feet.y) / 2;
        root.focusScreenHeight = Math.abs(feet.y - head.y);
    }

    Connections {
        target: root.visible ? root.projector : null

        function onTickChanged() {
            root.refresh_focus_projection();
        }
    }

    // Whatever comes and goes with the fight. It goes softly, and until it has gone it
    // keeps the last thing it had to say.
    component Passing: Item {
        id: passing

        // What there is to say now, or null when there is nothing.
        property var says: null
        // What is on the screen.
        property var said: ({})
        property int comes: Design.Motion.fast
        property int goes: Design.Motion.normal

        onSaysChanged: {
            if (says)
                said = says;
        }
        opacity: says ? 1 : 0
        visible: opacity > 0

        Behavior on opacity  {
            id: turn

            NumberAnimation {
                duration: turn.targetValue > 0 ? passing.comes : passing.goes
            }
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
            damageDecay.stop();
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

        NumberAnimation {
            id: damageDecay
            target: damageVignette
            property: "opacity"
            to: 0.0
            duration: 420
            easing.type: Easing.OutQuad
        }
    }

    Passing {
        anchors.fill: parent
        says: root.healthRatio > 0 && root.healthRatio < 0.3
        comes: Design.Motion.cinematic
        goes: Design.Motion.cinematic

        Rectangle {
            anchors.fill: parent
            opacity: (0.15 + 0.25 * root.slowPulse) * Design.A11y.screenEffectIntensity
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
    }

    Passing {
        id: guardGlow
        anchors.fill: parent
        says: root.guarding && Design.A11y.screenEffectIntensity > 0.0

        Repeater {
            model: [false, true]

            delegate: Rectangle {
                required property bool modelData

                anchors.left: modelData ? undefined : guardGlow.left
                anchors.right: modelData ? guardGlow.right : undefined
                width: root.scaled(90)
                height: guardGlow.height
                gradient: Gradient {
                    orientation: Gradient.Horizontal

                    GradientStop {
                        position: modelData ? 1 : 0
                        color: root.shade(root.steel, 0.15 * Design.A11y.screenEffectIntensity)
                    }

                    GradientStop {
                        position: modelData ? 0 : 1
                        color: root.shade(root.steel, 0)
                    }
                }
            }
        }
    }

    // Every word the fight throws up (a prompt, a warning, a change of stance) is written
    // over the field in limewash, with nothing behind it.
    component Word: Lime {
        font.pixelSize: root.fontSize(Design.Typography.label)
    }

    component Keycap: Design.IronHotkeyLabel {
        lime: true
        pixelSize: root.fontSize(Design.Typography.label)
    }

    // A single, interruptible fade per impact. Raising a guard or starting a
    // swing alone never plays a contact effect.
    component FeedbackPulse: Item {
        id: pulse

        property int duration: 320
        opacity: 0
        visible: opacity > 0

        function clear() {
            fade.stop();
            opacity = 0;
        }

        function play() {
            fade.stop();
            opacity = Design.A11y.screenEffectIntensity;
            if (opacity > 0)
                fade.start();
        }

        NumberAnimation {
            id: fade
            target: pulse
            property: "opacity"
            to: 0
            duration: pulse.duration
            easing.type: Easing.InQuad
        }
    }

    component GuardPulse: FeedbackPulse {
        id: guardPulse

        required property color ink
        property int tilt: 0
        duration: 360
        height: width

        Repeater {
            model: [-1, 1]

            delegate: Rectangle {
                required property int modelData

                anchors.centerIn: parent
                anchors.horizontalCenterOffset: modelData * guardPulse.width * 0.36
                rotation: modelData * guardPulse.tilt
                width: Math.max(4, guardPulse.width * 0.055)
                height: guardPulse.height * 0.34
                radius: 2
                color: guardPulse.ink
                border.color: "#aa100d09"
                antialiasing: true
            }
        }
    }

    GuardPulse {
        id: perfectGuardFlash
        anchors.centerIn: parent
        objectName: "rpgPerfectGuard"
        width: root.scaled(76)
        tilt: 26
        ink: root.bronzeBright
    }

    GuardPulse {
        id: guardBreakShock
        anchors.centerIn: parent
        objectName: "rpgGuardBreak"
        width: root.scaled(100)
        tilt: -30
        ink: root.ember
    }

    GuardPulse {
        id: dodgeTrail
        anchors.centerIn: parent
        objectName: "rpgEvade"
        width: root.scaled(84)
        rotation: 90
        ink: root.steel
    }

    Passing {
        id: incomingStrike
        objectName: "rpgIncomingStrike"
        anchors.centerIn: parent
        width: Math.min(root.height * 0.38, root.scaled(212))
        height: width
        rotation: said.bearing || 0
        // A warning is there at once.
        comes: 0
        says: root.incomingStrength > 0 && !root.equipmentOpen ? {
            "bearing": Number(root.status_value("incoming_tell_bearing", 0)),
            "strength": root.incomingStrength,
            "flash": Number(root.status_value("incoming_tell", 0)) === 2,
            "unblockable": root.unblockable
        } : null

        readonly property bool flash: said.flash === true
        readonly property bool unblockable: said.unblockable === true
        readonly property color ink: unblockable ? root.ember : (flash ? root.bone : root.bronzeBright)

        // The point faces the weapon. A second chevron means it bypasses guard.
        Repeater {
            model: incomingStrike.unblockable ? 4 : 2

            delegate: Rectangle {
                required property int index

                readonly property int side: index % 2 === 0 ? -1 : 1
                width: root.scaled(18)
                height: Math.max(4, root.scaled(incomingStrike.flash ? 8 : 6))
                x: (incomingStrike.width - width) / 2 + side * width * 0.39
                y: index >= 2 ? root.scaled(10) : 0
                rotation: 28 * side
                radius: 1
                opacity: 0.58 + 0.42 * (incomingStrike.said.strength || 0)
                color: incomingStrike.ink
                antialiasing: true
                border.color: root.iron
            }
        }
    }

    FeedbackPulse {
        id: hitMarker
        objectName: "rpgHitMarker"
        anchors.centerIn: parent

        property bool killed: false
        property bool blocked: false
        readonly property color ink: killed ? root.bronzeBright : (blocked ? root.steel : root.bone)
        duration: killed ? 420 : 225
        width: root.scaled(killed ? 48 : 36)
        height: width

        Repeater {
            model: 4

            delegate: Item {
                required property int index

                anchors.fill: parent
                rotation: index * 90 + (hitMarker.blocked ? 0 : 45)
                visible: !hitMarker.blocked || index % 2 === 1

                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: Math.max(4, root.scaled(hitMarker.killed ? 6 : 5))
                    height: parent.height * (hitMarker.blocked ? 0.35 : 0.27)
                    radius: 1
                    color: hitMarker.ink
                    border.color: root.iron
                    antialiasing: true
                }
            }
        }

        Rectangle {
            visible: hitMarker.killed
            anchors.centerIn: parent
            rotation: 45
            width: root.scaled(10)
            height: width
            border.color: root.iron
            color: root.bronzeBright
            antialiasing: true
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

        delegate: Passing {
            required property var modelData

            objectName: modelData.name
            anchors.left: modelData.side === "left" ? root.left : undefined
            anchors.right: modelData.side === "right" ? root.right : undefined
            anchors.leftMargin: root.scaled(22)
            anchors.rightMargin: root.scaled(22)
            anchors.verticalCenter: root.verticalCenter
            width: root.scaled(14)
            height: root.scaled(46)
            says: root.skirmishContext && root.status_value(modelData.flag, false) === true

            Canvas {
                anchors.fill: parent
                opacity: 0.55 + 0.35 * root.slowPulse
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

    // Keep silhouettes and weapon tells clear. A filled diamond means the
    // selected soldier is in reach of the current weapon.
    Passing {
        id: focusMarker
        objectName: "rpgFocusMarker"

        width: root.scaled(root.lockedOn ? 22 : 14)
        height: width
        x: root.focusScreenX - width / 2
        y: root.focusScreenY - root.focusScreenHeight * 0.64 - height - root.scaled(9)
        says: root.focusProjected && !root.equipmentOpen && root.status_value("focus_marker_valid", false) === true && x >= 0 && y >= 0 && x + width <= root.width && y + height <= root.height
        goes: Design.Motion.fast

        Behavior on width  {
            NumberAnimation {
                duration: Design.Motion.normal
                easing.type: Design.Motion.standardEasing
            }
        }

        Rectangle {
            anchors.centerIn: parent
            width: parent.width * 0.7
            height: width
            rotation: 45
            opacity: root.lockedOn ? 1 : 0.76
            antialiasing: true
            color: root.shade(root.iron, 0.82)
            border.color: root.iron
            border.width: 1

            Rectangle {
                anchors.fill: parent
                anchors.margins: 1
                color: root.targetInReach ? border.color : "transparent"
                border.color: root.lockedOn ? root.bronzeBright : root.bone
                border.width: root.lockedOn ? 2 : 1
                antialiasing: true
            }
        }

        FeedbackPulse {
            id: combatEntryFlash
            anchors.centerIn: parent
            width: parent.width * 1.15
            height: width
            duration: 220
            rotation: 45

            Rectangle {
                anchors.fill: parent
                color: "transparent"
                border.color: root.bronzeBright
                antialiasing: true
            }
        }
    }

    Passing {
        id: crosshair
        objectName: "rpgCrosshair"

        width: root.scaled(44)
        height: width
        anchors.centerIn: parent
        says: !root.equipmentOpen && !root.plantingFlag && (root.bowStance || !root.lockedOn)
        goes: Design.Motion.fast

        property real strength: root.guarding ? 0.44 : 0.96
        readonly property color crossColor: root.bowStrained ? root.ember : (root.bowFullDraw || root.targetInReach ? root.bronzeBright : root.bone)
        readonly property real tickGap: Math.max(root.scaled(6), root.bowSpreadPixels)

        Behavior on strength  {
            NumberAnimation {
                duration: Design.Motion.fast
            }
        }

        Rectangle {
            anchors.centerIn: parent
            width: Math.max(5, root.scaled(root.bowStance ? 5 : 7))
            height: width
            radius: width / 2
            opacity: crosshair.strength
            color: crosshair.crossColor
            border.color: root.iron
        }

        Repeater {
            model: root.bowStance ? 4 : 0

            delegate: Item {
                required property int index

                anchors.fill: parent
                rotation: index * 90
                opacity: crosshair.strength

                Rectangle {
                    width: Math.max(3, root.scaled(4))
                    height: root.scaled(12)
                    color: crosshair.crossColor
                    border.color: root.iron
                    radius: 1
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.bottom: parent.verticalCenter
                    anchors.bottomMargin: crosshair.tickGap
                }
            }
        }
    }

    function combo_move(name) {
        switch (name) {
        case "cut":
            return qsTr("Cut");
        case "thrust":
            return qsTr("Thrust");
        case "sweep":
            return qsTr("Sweep");
        case "launch":
            return qsTr("Launch");
        case "air":
            return qsTr("Air strike");
        case "dive":
            return qsTr("Dive");
        case "finish":
            return qsTr("Finish");
        default:
            return "";
        }
    }

    Passing {
        id: comboIndicator
        objectName: "rpgComboIndicator"

        says: Number(root.status_value("combo_step", 0)) > 0 && !root.bowStance && !root.equipmentOpen ? {
            "step": Number(root.status_value("combo_step", 0)),
            "finisher": root.status_value("finisher_ready", false) === true,
            "remaining": Math.min(1, Math.max(0, Number(root.status_value("combo_remaining", 0)))),
            "moves": [root.status_value("combo_light", ""), root.status_value("combo_heavy", ""), root.status_value("combo_jump", ""), root.status_value("combo_special", "")]
        } : null
        readonly property int step: said.step || 0
        readonly property real remaining: said.remaining || 0
        readonly property var moves: said.moves || ["", "", "", ""]
        // A warning takes the place of the offer.
        readonly property bool offered: !root.guardBroken && !root.unblockable && !root.punishActive
        // The blow has landed and its follow-ups are open. Until then they are only announced.
        readonly property bool open: offered && remaining > 0
        readonly property real inset: root.scaled(16)

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: hudBand.top
        anchors.bottomMargin: root.scaled(18)
        width: Math.min(root.width - inset * 2, options.implicitWidth + inset * 2)
        height: Math.max(root.scaled(36), options.implicitHeight + root.scaled(10))

        Row {
            id: options
            anchors.centerIn: parent
            spacing: root.scaled(15)
            scale: Math.min(1, (comboIndicator.width - 2 * comboIndicator.inset) / Math.max(1, implicitWidth))

            Row {
                height: root.scaled(20)
                anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                spacing: root.scaled(7)

                Repeater {
                    model: 4
                    delegate: Rectangle {
                        required property int index
                        readonly property bool lit: index < comboIndicator.step
                        width: root.scaled(6)
                        height: root.scaled(index === 3 ? 20 : 15)
                        anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                        rotation: 12
                        color: lit ? comboIndicator.said.finisher ? root.bronzeBright : root.lime : root.shade(root.lime, 0.2)
                        border.color: root.shade(root.iron, 0.55)
                        antialiasing: true

                        Behavior on color  {
                            ColorAnimation {
                                duration: Design.Motion.fast
                            }
                        }
                    }
                }
            }

            Repeater {
                model: 4
                delegate: Row {
                    required property int index
                    readonly property string move: comboIndicator.moves[index]
                    readonly property string action: ["commander.primary_action", "commander.heavy_action", "commander.jump", "commander.special_action"][index]
                    readonly property bool both: index === 0 && move === comboIndicator.moves[1]
                    readonly property bool repeatMove: index % 2 === 1 && (move === comboIndicator.moves[0] || (index === 3 && move === comboIndicator.moves[1]))
                    readonly property string shortcut: both ? root.combo_key(action) + " / " + root.combo_key("commander.heavy_action") : root.combo_key(action)
                    objectName: "rpgComboChoice" + index
                    visible: comboIndicator.offered && move !== "" && !repeatMove
                    opacity: comboIndicator.open ? 1 : 0.45
                    anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                    spacing: root.scaled(6)

                    Behavior on opacity  {
                        NumberAnimation {
                            duration: Design.Motion.fast
                        }
                    }

                    Keycap {
                        anchors.verticalCenter: parent.verticalCenter
                        text: parent.shortcut
                    }

                    Word {
                        anchors.verticalCenter: parent.verticalCenter
                        text: root.combo_move(parent.move)
                    }
                }
            }
        }

        Rectangle {
            objectName: "rpgComboWindow"
            visible: comboIndicator.open
            anchors.bottom: parent.bottom
            anchors.horizontalCenter: parent.horizontalCenter
            width: parent.width * comboIndicator.remaining
            height: Math.max(2, root.scaled(3))
            color: root.lime
        }
    }

    Passing {
        id: drawRing
        objectName: "rpgBowDrawRing"
        anchors.centerIn: parent
        width: root.scaled(84)
        height: width
        says: root.bowDrawing ? {
            "progress": Math.max(0.0, Math.min(1.0, Number(root.status_value("bow_draw_progress", 0.0)))),
            "full": root.bowFullDraw,
            "strained": root.bowStrained
        } : null

        Canvas {
            anchors.fill: parent
            antialiasing: true

            readonly property real progress: drawRing.said.progress || 0
            readonly property color ringColor: drawRing.said.strained ? root.ember : (drawRing.said.full ? root.bronzeBright : root.shade(root.bone, 0.85))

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
        }

        Rectangle {
            anchors.centerIn: parent
            width: parent.width + root.scaled(10)
            height: width
            radius: width / 2
            color: "transparent"
            border.width: Design.Metrics.borderFocus
            border.color: root.bronzeBright
            visible: drawRing.said.full === true
            opacity: 0.35 + 0.35 * root.slowPulse
        }
    }

    Passing {
        id: combatCallout
        objectName: "rpgCombatCallout"

        anchors.horizontalCenter: parent.horizontalCenter
        y: parent.height / 2 - root.scaled(128) - height
        width: calloutLabel.implicitWidth + root.scaled(34)
        height: calloutLabel.implicitHeight + root.scaled(12)
        comes: 0
        says: {
            if (root.equipmentOpen)
                return null;
            if (root.guardBroken)
                return {
                    "text": qsTr("GUARD BROKEN"),
                    "danger": true
                };
            // There is no dodging in a saddle.
            if (root.unblockable && root.mount === "")
                return {
                    "text": qsTr("%1  DODGE").arg(root.key_for("commander.dodge")),
                    "danger": true
                };
            if (root.punishActive && !root.bowStance)
                return {
                    "text": qsTr("%1  RIPOSTE").arg(root.combo_key("commander.primary_action")),
                    "window": root.cooldown_ratio("punish_window_remaining", "punish_window_duration")
                };
            return null;
        }
        readonly property color toneColor: said.danger ? root.ember : root.bronzeBright

        Word {
            id: calloutLabel
            anchors.centerIn: parent
            objectName: "rpgCombatCalloutLabel"
            text: combatCallout.said.text || ""
            color: combatCallout.toneColor
            font.pixelSize: root.fontSize(Design.Typography.subheading)
        }

        Rectangle {
            objectName: "rpgRiposteWindow"
            visible: combatCallout.said.window > 0
            anchors.bottom: parent.bottom
            anchors.horizontalCenter: parent.horizontalCenter
            width: parent.width * (combatCallout.said.window || 0)
            height: Math.max(2, root.scaled(3))
            color: combatCallout.toneColor
        }
    }

    Item {
        id: modeToast
        objectName: "rpgModeToast"

        property string text: ""
        // Something won is said larger and stays up longer than a changed mode.
        property bool won: false

        function show(message, won) {
            modeToast.text = message;
            modeToast.won = won === true;
            modeToastFade.restart();
        }

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.verticalCenter
        anchors.topMargin: root.scaled(74)
        width: toastLabel.implicitWidth + root.scaled(28)
        height: toastLabel.implicitHeight + root.scaled(10)
        opacity: 0.0
        visible: opacity > 0.0

        Word {
            id: toastLabel
            anchors.centerIn: parent
            text: modeToast.text
            font.pixelSize: root.fontSize(modeToast.won ? Design.Typography.subheading : Design.Typography.label)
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
                duration: modeToast.won ? 2600 : 1100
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
        status: root.status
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
        onLearnRequested: function (key) {
            if (root.commander !== null && root.commander.learn_skill)
                root.commander.learn_skill(key);
        }
        onBuyRequested: function (key) {
            if (root.commander !== null && root.commander.buy_weapon)
                root.commander.buy_weapon(key);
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
        opacity: present && !equipmentBag.open && !comboIndicator.visible ? (inReach ? 1.0 : 0.78) : 0.0
        visible: opacity > 0.0

        Behavior on opacity  {
            NumberAnimation {
                duration: Design.Motion.fast
            }
        }

        Row {
            id: takeRow
            anchors.centerIn: parent
            spacing: root.scaled(10)

            Keycap {
                visible: takePrompt.inReach
                anchors.verticalCenter: parent.verticalCenter
                text: root.key_for("commander.take_weapon")
            }

            WeaponIcon {
                anchors.verticalCenter: parent.verticalCenter
                width: root.scaled(34)
                height: root.scaled(34)
                icon: takePrompt.nearbyIcon
            }

            Column {
                anchors.verticalCenter: parent.verticalCenter

                Word {
                    text: takePrompt.inReach ? qsTr("Take %1").arg(takePrompt.nearby.name) : String(takePrompt.nearby.name)
                }

                Word {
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
                    color: Qt.lighter(takePrompt.tierColor, 1.25)
                    font.pixelSize: root.fontSize(Design.Typography.caption)
                }
            }
        }
    }

    // Weapons taken since the pack was last opened.
    Passing {
        id: newWeaponBadge
        objectName: "rpgNewWeaponBadge"

        said: 0
        says: equipmentBag.open || comboIndicator.visible ? 0 : Number(root.equipment.unseen || 0)
        comes: Design.Motion.normal

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: root.reservedBottom + root.scaled(8) + (takePrompt.visible ? takePrompt.height + root.scaled(6) : 0)
        width: newWeaponLabel.implicitWidth + root.scaled(26)
        height: newWeaponLabel.implicitHeight + root.scaled(10)

        Word {
            id: newWeaponLabel
            anchors.centerIn: parent
            text: newWeaponBadge.said === 1 ? qsTr("New weapon in the pack \u00b7 [%1]").arg(root.key_for("commander.equipment_bag")) : qsTr("%1 new weapons in the pack \u00b7 [%2]").arg(newWeaponBadge.said).arg(root.key_for("commander.equipment_bag"))
        }
    }

    Passing {
        id: merchantPrompt
        objectName: "rpgMerchantPrompt"
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: newWeaponBadge.visible ? newWeaponBadge.top : takePrompt.visible ? takePrompt.top : hudBand.top
        anchors.bottomMargin: root.scaled(newWeaponBadge.visible || takePrompt.visible ? 6 : 18)
        width: Math.min(root.width - root.scaled(36), tradeHint.implicitWidth + root.scaled(28))
        height: tradeHint.implicitHeight + root.scaled(14)
        readonly property bool overlapsToast: modeToast.visible && modeToast.y < y + height && modeToast.y + modeToast.height > y
        says: root.market.in_reach === true && !root.equipmentOpen && !comboIndicator.visible && !controlsStrip.inCombat && !overlapsToast ? root.market : null

        Word {
            id: tradeHint
            anchors.centerIn: parent
            width: parent.width - root.scaled(28)
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            text: qsTr("[%1] Merchant  ·  %2").arg(root.key_for("commander.equipment_bag")).arg(merchantPrompt.said.name || "")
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
        district: root.status_value("district", "")
        opponentName: hudBand.opponent.shown ? hudBand.opponent.said.name || "" : ""
        viewYaw: Number(root.status_value("view_yaw", 0))
        visible: width >= root.scaled(120) && root.status_value("has_commander", false) === true
    }

    // The basics on taking command and again on taking the reins. After that only the
    // key for what is right before him: an animal to ride, or a jump that takes him up,
    // over or across something. A key has one name wherever it is shown.
    Passing {
        id: controlsStrip
        objectName: "rpgControlsStrip"

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: merchantPrompt.visible ? merchantPrompt.top : merchantPrompt.anchors.bottom
        anchors.bottomMargin: merchantPrompt.visible ? root.scaled(6) : merchantPrompt.anchors.bottomMargin
        width: Math.min(root.width - root.scaled(36), controlsFlow.childrenRect.width + root.scaled(24))
        height: controlsFlow.childrenRect.height + root.scaled(12)
        said: []
        says: entries.length > 0 && !root.equipmentOpen && !comboIndicator.visible ? entries : null

        readonly property bool inCombat: root.lockedOn || root.guarding || root.bowDrawing || root.incomingStrength > 0 || root.status_value("is_attacking", false) === true
        // Read by itself, so that the hints are not built anew with every status.
        readonly property string offer: {
            var animal = String(root.status_value("ride_offered", ""));
            if (animal !== "")
                return animal;
            if (inCombat)
                return "";
            if (root.status_value("jump_offered", false) === true)
                return "jump";
            if (firstRide.running)
                return "riding";
            return introduction.running ? "basics" : "";
        }
        // Once anything else is said the introduction is over.
        onOfferChanged: if (offer !== "basics")
            introduction.stop()

        readonly property var entries: {
            var jump = [root.key_for("commander.jump"), qsTr("Jump")];
            var ride = root.key_for("commander.ride");
            switch (offer) {
            case "horse":
                return [[ride, qsTr("Ride the horse")]];
            case "elephant":
                return [[ride, qsTr("Ride the elephant")]];
            case "riding":
                var sprint = root.key_for("commander.sprint");
                var getOff = [ride, qsTr("Get off")];
                if (root.mount === "elephant")
                    return [[root.key_for("commander.primary_action"), root.bowStance ? qsTr("Draw, release to shoot") : qsTr("Stamp")], [sprint, qsTr("Run")], getOff];
                return [[sprint, qsTr("Gallop")], jump, [root.key_for("commander.ability_vanguard_rush"), qsTr("Spur")], getOff];
            case "jump":
                return [jump];
            case "basics":
                return [[root.key_for("commander.primary_action"), root.bowStance ? qsTr("Draw, release to shoot") : qsTr("Strike")], [root.key_for("commander.secondary_action"), qsTr("Guard")], jump, [root.key_for("commander.dodge"), qsTr("Dodge")], [root.key_for("commander.sprint"), qsTr("Sprint")], [root.key_for("global.toggle_control_mode"), qsTr("Army view")]];
            default:
                return [];
            }
        }

        Timer {
            id: introduction
            interval: 5000
        }

        Timer {
            id: firstRide
            interval: 6000
        }

        Flow {
            id: controlsFlow

            anchors.left: parent.left
            anchors.top: parent.top
            anchors.leftMargin: root.scaled(12)
            anchors.topMargin: root.scaled(6)
            width: Math.max(root.scaled(120), root.width - root.scaled(92))
            spacing: root.scaled(14)

            Repeater {
                id: controlsRepeater
                model: controlsStrip.said

                delegate: Design.IronKeyHint {
                    required property var modelData

                    width: Math.min(implicitWidth, controlsFlow.width)
                    key: modelData[0]
                    action: modelData[1]
                    lime: true
                    columnSpacing: root.scaled(5)
                    keySize: root.fontSize(Design.Typography.caption)
                    actionSize: root.fontSize(Design.Typography.caption)
                }
            }
        }
    }

    onMountChanged: {
        if (root.mount !== "")
            firstRide.restart();
        else
            firstRide.stop();
    }

    onVisibleChanged: {
        if (root.visible) {
            introduction.restart();
        } else {
            introduction.stop();
            firstRide.stop();
            reset_feedback();
            _prevCommanderId = -1;
        }
    }

    CommanderWall {
        id: hudBand
        objectName: "rpgHudBand"

        host: root
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.bottomMargin: root.bottomInset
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
        if (action === "commander.ride") {
            if (root.mount === "")
                modeToast.show(qsTr("NOTHING TO RIDE IN REACH"));
            return;
        }
        if (action === "commander.jump" || action === "commander.dodge") {
            // Up there it is not breath he lacks: show him what he can do instead.
            if (root.mount === "")
                staminaDeniedFade.restart();
            else
                firstRide.restart();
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

    property int _prevCommanderId: -1
    property int _prevLevel: 0
    property int _prevXp: -1

    // What he has just learned, while it is still being counted.
    readonly property int xpGain: xpBurst.running ? xpBurst.gain : 0

    // A flurry of hits gives one running total, even across a level boundary.
    Timer {
        id: xpBurst
        property int gain: 0
        interval: 1500
        function add(amount) {
            gain = (running ? gain : 0) + amount;
            restart();
        }
    }

    property string _prevCameraMode: ""
    property string _prevWeaponStance: ""
    property real _prevOutcomeAge: -1.0
    property int _prevRefusalSequence: -1
    property real _prevHealth: -1.0
    property int _prevBlowSequence: -1
    property int _prevHitSequence: -1
    property bool _prevLockedTarget: false

    function reset_feedback() {
        xpBurst.stop();
        focusProjected = false;
        hitMarker.clear();
        dodgeTrail.clear();
        perfectGuardFlash.clear();
        guardBreakShock.clear();
        combatEntryFlash.clear();
        damageDecay.stop();
        damageVignette.opacity = 0;
        modeToastFade.stop();
        modeToast.opacity = 0;
        deniedPulseFade.stop();
        deniedPulse = 0;
        staminaDeniedFade.stop();
        staminaDenied = 0;
    }

    function show_blow() {
        // RpgContactOutcome is recorded by the damage resolver after guard and
        // evasion have been decided. A missed roll has no evasion signal.
        var outcome = Number(status_value("blow_outcome", 0));
        introduction.stop();
        if (outcome === 2) {
            perfectGuardFlash.play();
        } else if (outcome === 3) {
            dodgeTrail.play();
        } else {
            var hurt = outcome !== 1;
            var weight = hurt ? Math.min(1, 0.35 + Number(status_value("blow_severity", 0)) * 8) : 0.4;
            damageVignette.flash(true, Number(status_value("blow_screen_bearing", 0)), hurt ? ember : bronze, weight * 0.85);
            if (outcome === 4)
                guardBreakShock.play();
        }
    }

    onStatusChanged: {
        // Read a single snapshot. Derived properties may still refer to the
        // previous poll when this signal runs.
        var commanderId = Number(status_value("id", 0));
        var training = status_value("equipment", ({})).progress;
        var level = training ? Number(training.level) : 0;
        var xp = training && training.total_xp !== undefined ? Number(training.total_xp) : -1;
        var hp = Number(status_value("health_ratio", 1));
        var blow = Number(status_value("blow_sequence", 0));
        var hit = Number(status_value("hit_confirm_sequence", 0));
        var locked = status_value("focus_marker_locked", false) === true;
        var cameraMode = String(status_value("camera_mode", ""));
        var stance = String(status_value("weapon_stance", ""));
        var outcomeAge = Number(status_value("last_input_outcome_age", 0));
        var refusalSequence = Number(status_value("refusal_sequence", -1));
        if (commanderId !== _prevCommanderId || !visible) {
            if (_prevCommanderId >= 0)
                reset_feedback();
        } else {
            if (blow !== _prevBlowSequence)
                show_blow();
            else if (hp < _prevHealth)
                damageVignette.flash(false, 0, ember, (_prevHealth - hp) * 5);
            if (hit !== _prevHitSequence) {
                hitMarker.killed = status_value("recent_hit_killed", false) === true;
                hitMarker.blocked = !hitMarker.killed && status_value("recent_hit_blocked", false) === true;
                hitMarker.play();
            }
            if (locked && !_prevLockedTarget)
                combatEntryFlash.play();
            if (_prevCameraMode && cameraMode && cameraMode !== _prevCameraMode)
                modeToast.show(cameraMode === "Close" ? qsTr("CAMERA  ·  CLOSE") : qsTr("CAMERA  ·  CHASE"));
            if (_prevWeaponStance && stance && stance !== _prevWeaponStance)
                modeToast.show(stance === "bow" ? qsTr("BOW DRAWN") : qsTr("BLADE DRAWN"));
            if (Number(status_value("last_input_outcome", 0)) === 2 && outcomeAge < _prevOutcomeAge)
                staminaDeniedFade.restart();
            if (_prevRefusalSequence >= 0 && refusalSequence >= 0 && refusalSequence !== _prevRefusalSequence)
                deny(String(status_value("refusal_action", "")));
            if (xp < _prevXp)
                xpBurst.stop();
            else if (_prevXp >= 0 && xp > _prevXp)
                xpBurst.add(xp - _prevXp);
            if (_prevLevel > 0 && level > _prevLevel)
                modeToast.show(qsTr("LEVEL %1  ·  SKILL POINT EARNED").arg(level), true);
        }
        _prevCommanderId = visible ? commanderId : -1;
        _prevLevel = level;
        _prevXp = xp;
        _prevHealth = hp;
        _prevBlowSequence = blow;
        _prevHitSequence = hit;
        _prevLockedTarget = locked;
        _prevCameraMode = cameraMode;
        _prevWeaponStance = stance;
        _prevOutcomeAge = outcomeAge;
        _prevRefusalSequence = refusalSequence;
    }
}
