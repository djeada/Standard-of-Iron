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

    readonly property color ember: Design.Theme.limewashBad
    readonly property color ochre: Design.Theme.ochre
    readonly property color lime: Design.Theme.limewash
    readonly property color iron: Design.Theme.night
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
    // What carries him: "horse", "elephant" or "boat".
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

    // Head and feet must be projected on the same tick. Publish one point,
    // or null when either endpoint is off the field.
    function project_focus() {
        if (!projector || !projector.ready || status_value("focus_marker_valid", false) !== true)
            return null;
        const wx = Number(status_value("focus_marker_x", 0));
        const wy = Number(status_value("focus_marker_y", 0));
        const wz = Number(status_value("focus_marker_z", 0));
        const height = Number(status_value("focus_marker_height", 0));
        const head = projector.project(wx, wy + height, wz);
        const feet = projector.project(wx, wy, wz);
        if (!head || !feet)
            return null;
        return Qt.point((head.x + feet.x) / 2, (head.y + feet.y) / 2 - Math.abs(feet.y - head.y) * 0.64);
    }

    Connections {
        target: root.visible ? root.projector : null

        function onBeatChanged() {
            focusMarker.projection = root.project_focus();
        }
    }

    RpgDamageVignette {
        id: damageVignette
        hud: root
    }

    RpgPassing {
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

    RpgPassing {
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

    FeedbackPulse {
        id: contactWord

        objectName: "rpgContactWord"
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.verticalCenter
        anchors.topMargin: root.scaled(44)
        duration: 680
        width: contactLabel.implicitWidth
        height: contactLabel.implicitHeight
        property string text: ""

        function show(message, ink) {
            contactWord.text = message;
            contactLabel.color = ink;
            play();
        }

        Word {
            id: contactLabel
            anchors.centerIn: parent
            text: contactWord.text
            font.pixelSize: root.fontSize(Design.Typography.subheading)
        }
    }

    GuardPulse {
        id: perfectGuardFlash
        anchors.centerIn: parent
        objectName: "rpgPerfectGuard"
        width: root.scaled(76)
        tilt: 26
        ink: root.ochre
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

    RpgPassing {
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
        readonly property color ink: unblockable ? root.ember : (flash ? root.lime : root.ochre)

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
        property bool critical: false
        readonly property color ink: critical || killed ? root.ochre : (blocked ? root.steel : root.lime)
        duration: critical ? 480 : (killed ? 420 : 225)
        width: root.scaled(critical ? 62 : (killed ? 48 : 36))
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
            color: root.ochre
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

        delegate: RpgPassing {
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
                readonly property color pipColor: root.ochre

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
    RpgPassing {
        id: focusMarker
        objectName: "rpgFocusMarker"

        width: root.scaled(root.lockedOn ? 22 : 14)
        height: width
        property var projection: null
        readonly property point position: projection || said
        x: position.x - width / 2
        y: position.y - height - root.scaled(9)
        said: Qt.point(0, 0)
        says: {
            if (!projection || root.equipmentOpen || root.status_value("focus_marker_valid", false) !== true)
                return null;
            return x >= 0 && y >= 0 && x + width <= root.width && y + height <= root.height ? projection : null;
        }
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
                border.color: root.lockedOn ? root.ochre : root.lime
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
                border.color: root.ochre
                antialiasing: true
            }
        }
    }

    RpgCrosshair {
        id: crosshair
        hud: root
    }

    RpgComboIndicator {
        id: comboIndicator

        hud: root
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: hudBand.top
        anchors.bottomMargin: root.scaled(18)
    }

    RpgBowDrawRing {
        hud: root
    }

    RpgPassing {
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
        readonly property color toneColor: said.danger ? root.ember : root.ochre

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
        y: Math.max(0, Math.min(root.height, freeBottom) - height)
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

    RpgTakePrompt {
        id: takePrompt

        hud: root
        suppressed: root.equipmentOpen || comboIndicator.visible

        // Low on the screen, above the vitals band: in third person the
        // weapon itself lies just below the crosshair, and this must not hide it.
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: hudBand.top
        anchors.bottomMargin: root.scaled(18)
    }

    // Weapons taken since the pack was last opened.
    RpgPassing {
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

    RpgPassing {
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

    RpgControlsStrip {
        id: controlsStrip

        hud: root
        comboVisible: comboIndicator.visible
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: merchantPrompt.visible ? merchantPrompt.top : merchantPrompt.anchors.bottom
        anchors.bottomMargin: merchantPrompt.visible ? root.scaled(6) : merchantPrompt.anchors.bottomMargin
    }

    onMountChanged: controlsStrip.show_ride(root.mount !== "")

    onVisibleChanged: {
        if (visible) {
            controlsStrip.start_intro();
            return;
        }
        controlsStrip.end_intro();
        controlsStrip.show_ride(false);
        reset_feedback();
        previousFeedback = null;
    }

    CommanderWall {
        id: hudBand
        objectName: "rpgHudBand"

        // His stones stand in front of the wall his weapons hang on.
        z: 51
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
            else if (root.mount === "boat")
                modeToast.show(qsTr("NO SHORE IN REACH"));
            else
                modeToast.show(qsTr("NO ROOM TO GET DOWN"));
            return;
        }
        if (action === "commander.jump" || action === "commander.dodge") {
            // Up there it is not breath he lacks: show him what he can do instead.
            if (root.mount === "")
                staminaDeniedFade.restart();
            else
                controlsStrip.show_ride(true);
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

    // The last poll supplies the baseline for edge-triggered effects. Keep
    // only the counters and values we compare, never the whole status tree.
    property var previousFeedback: null

    function feedback_sample() {
        const training = status_value("equipment", ({})).progress;
        return {
            "commanderId": Number(status_value("id", 0)),
            "level": training ? Number(training.level) : 0,
            "xp": training && training.total_xp !== undefined ? Number(training.total_xp) : -1,
            "hp": Number(status_value("health_ratio", 1)),
            "blow": Number(status_value("blow_sequence", 0)),
            "hit": Number(status_value("hit_confirm_sequence", 0)),
            "shot": Number(status_value("bow_shot_sequence", 0)),
            "locked": status_value("focus_marker_locked", false) === true,
            "cameraMode": String(status_value("camera_mode", "")),
            "stance": String(status_value("weapon_stance", "")),
            "outcomeAge": Number(status_value("last_input_outcome_age", 0)),
            "refusalSequence": Number(status_value("refusal_sequence", -1))
        };
    }

    function reset_feedback() {
        hudBand.forget_experience();
        damageVignette.clear();
        focusMarker.projection = null;
        hitMarker.clear();
        crosshair.clear();
        dodgeTrail.clear();
        contactWord.clear();
        perfectGuardFlash.clear();
        guardBreakShock.clear();
        combatEntryFlash.clear();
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
        controlsStrip.end_intro();
        if (outcome === 1)
            contactWord.show(qsTr("BLOCK"), steel);
        if (outcome === 2) {
            contactWord.show(qsTr("PARRY"), ochre);
            return perfectGuardFlash.play();
        }
        if (outcome === 3)
            return dodgeTrail.play();
        const hurt = outcome !== 1;
        const weight = hurt ? Math.min(1, 0.35 + Number(status_value("blow_severity", 0)) * 8) : 0.4;
        damageVignette.flash(true, Number(status_value("blow_screen_bearing", 0)), hurt ? ember : ochre, weight * 0.85);
        if (outcome === 4)
            guardBreakShock.play();
    }

    function update_contact(before, now) {
        if (now.blow !== before.blow)
            show_blow();
        else if (now.hp < before.hp)
            damageVignette.flash(false, 0, ember, (before.hp - now.hp) * 5);
        if (now.stance === "bow" && now.shot > before.shot)
            crosshair.loose();
        if (now.hit !== before.hit) {
            hitMarker.killed = status_value("recent_hit_killed", false) === true;
            hitMarker.blocked = !hitMarker.killed && status_value("recent_hit_blocked", false) === true;
            hitMarker.critical = !hitMarker.blocked && status_value("recent_hit_critical", false) === true;
            if (hitMarker.critical)
                contactWord.show(qsTr("CRITICAL"), ochre);
            hitMarker.play();
        }
        if (now.locked && !before.locked)
            combatEntryFlash.play();
    }

    function update_controls(before, now) {
        if (before.cameraMode && now.cameraMode && now.cameraMode !== before.cameraMode)
            modeToast.show(now.cameraMode === "Close" ? qsTr("CAMERA  ·  CLOSE") : qsTr("CAMERA  ·  CHASE"));
        if (before.stance && now.stance && now.stance !== before.stance)
            modeToast.show(now.stance === "bow" ? qsTr("BOW DRAWN") : qsTr("BLADE DRAWN"));
        if (Number(status_value("last_input_outcome", 0)) === 2 && now.outcomeAge < before.outcomeAge)
            staminaDeniedFade.restart();
        if (before.refusalSequence >= 0 && now.refusalSequence >= 0 && now.refusalSequence !== before.refusalSequence)
            deny(String(status_value("refusal_action", "")));
    }

    onStatusChanged: {
        if (!visible)
            return;
        // Derived bindings may still refer to the previous poll in this handler.
        const before = previousFeedback;
        const now = feedback_sample();
        previousFeedback = now;
        if (!before)
            return;
        if (now.commanderId !== before.commanderId)
            return reset_feedback();
        update_contact(before, now);
        update_controls(before, now);
        hudBand.show_experience(before.xp, now.xp);
        if (before.level > 0 && now.level > before.level)
            modeToast.show(qsTr("LEVEL %1  ·  SKILL POINT EARNED").arg(now.level), true);
    }
}
