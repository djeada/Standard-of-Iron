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

    readonly property real reservedTop: championBar.shown ? championBar.y + championBar.height + root.scaled(10) : bearingStrip.y + bearingStrip.height + root.scaled(35)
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

        function onTickChanged() {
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

    // Every word the fight throws up (a prompt, a warning, a change of stance)
    // is stamped on the same slip of iron. Its edge is painted only when the
    // slip has a tone to carry: danger, an opening, the grade of a weapon.
    component Keycap: Design.IronHotkeyLabel {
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

    RpgCrosshair {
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
        // On a short screen it stops below the champion's bar.
        y: Math.max(parent.height / 2 - root.scaled(128) - height, championBar.shown ? championBar.y + championBar.height + root.scaled(8) : 0)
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
                    "text": qsTr("%1  RIPOSTE").arg(root.key_for("commander.primary_action")),
                    "window": root.cooldown_ratio("punish_window_remaining", "punish_window_duration")
                };
            return null;
        }
        readonly property color toneColor: said.danger ? root.ember : root.bronzeBright

        RpgSlip {
            edgeSize: root.scaled(2)
            tone: combatCallout.toneColor
        }

        Text {
            id: calloutLabel
            anchors.centerIn: parent
            objectName: "rpgCombatCalloutLabel"
            text: combatCallout.said.text || ""
            color: combatCallout.toneColor
            font.family: Design.Typography.family
            font.pixelSize: root.fontSize(Design.Typography.label)
            font.weight: Design.Typography.bold
            style: Text.Outline
            styleColor: root.shade(root.iron, 0.8)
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

        RpgSlip {
            edgeSize: root.scaled(2)
            tone: modeToast.won ? root.bronze : "transparent"
        }

        Text {
            id: toastLabel
            anchors.centerIn: parent
            text: modeToast.text
            color: modeToast.won ? root.bronzeBright : root.bone
            font.family: Design.Typography.family
            font.pixelSize: root.fontSize(modeToast.won ? Design.Typography.subheading : Design.Typography.label)
            font.weight: Design.Typography.bold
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

    RpgTakePrompt {
        id: takePrompt

        hud: root
        suppressed: root.equipmentOpen || comboIndicator.visible
        tierColor: equipmentBag.tier_color(nearby.tier)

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

        RpgSlip {
            edgeSize: root.scaled(2)
        }

        Text {
            id: newWeaponLabel
            anchors.centerIn: parent
            text: newWeaponBadge.said === 1 ? qsTr("New weapon in the pack \u00b7 [%1]").arg(root.key_for("commander.equipment_bag")) : qsTr("%1 new weapons in the pack \u00b7 [%2]").arg(newWeaponBadge.said).arg(root.key_for("commander.equipment_bag"))
            color: root.shade(root.bronzeBright, 0.98)
            font.family: Design.Typography.family
            font.pixelSize: root.fontSize(Design.Typography.caption)
            font.weight: Design.Typography.bold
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

        RpgSlip {
            edgeSize: root.scaled(2)
            tone: root.bronze
        }

        Text {
            id: tradeHint
            anchors.centerIn: parent
            width: parent.width - root.scaled(28)
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            text: qsTr("[%1] Merchant  ·  %2").arg(root.key_for("commander.equipment_bag")).arg(merchantPrompt.said.name || "")
            color: root.bronzeBright
            font.family: Design.Typography.family
            font.pixelSize: root.fontSize(Design.Typography.label)
            font.weight: Design.Typography.bold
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
        championNamed: championBar.shown
        focusName: targetPlate.visible ? targetPlate.said.name || "" : ""
        viewYaw: Number(root.status_value("view_yaw", 0))
        visible: width >= root.scaled(120) && root.status_value("has_commander", false) === true
    }

    RpgChampionBar {
        id: championBar
        objectName: "rpgChampionBar"

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: bearingStrip.visible ? bearingStrip.bottom : parent.top
        anchors.topMargin: bearingStrip.visible ? root.scaled(12) : root.topInset + root.scaled(26)
        width: Math.min(root.width * 0.5, root.scaled(640))
        unit: root.uiScale
        namePixels: root.fontSize(Design.Typography.title)
        captionPixels: root.fontSize(Design.Typography.label)
        present: root.status_value("champion_present", false) === true && !root.equipmentOpen
        championId: Number(root.status_value("champion_id", 0))
        championName: String(root.status_value("champion_name", ""))
        championEpithet: String(root.status_value("champion_epithet", ""))
        healthRatio: Math.max(0.0, Math.min(1.0, Number(root.status_value("champion_hp_ratio", 0))))
        poise: Number(root.status_value("champion_poise", -1))
        staggered: root.status_value("champion_staggered", false) === true
        guardBroken: root.status_value("champion_guard_broken", false) === true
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

    Item {
        id: hudBand
        objectName: "rpgHudBand"

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.bottomMargin: root.bottomInset + root.scaled(20)
        height: Math.max(vitalsPlate.height, Math.max(abilityColumn.height, targetPlate.height))

        readonly property int edgeMargin: root.scaled(24)

        RpgPlate {
            id: vitalsPlate
            objectName: "rpgVitalsPlate"

            anchors.left: parent.left
            anchors.leftMargin: hudBand.edgeMargin
            anchors.bottom: parent.bottom
            width: Math.min(root.scaled(372), root.width * 0.36)
            height: vitalsColumn.implicitHeight + 2 * root.scaled(11)

            RpgVitals {
                id: vitalsColumn
                hud: root
            }
        }

        RpgTargetPlate {
            id: targetPlate

            hud: root
            // A champion has his own bar over the field.
            onChampion: championBar.shown && Number(root.status_value("focus_target_id", 0)) === championBar.championId
            readonly property int sideWidth: Math.max(vitalsPlate.width, abilityColumn.width)
            readonly property int available: root.width - 2 * (sideWidth + hudBand.edgeMargin + root.scaled(16))

            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            width: Math.max(0, Math.min(root.scaled(330), available))
        }

        Column {
            id: abilityColumn

            anchors.right: parent.right
            anchors.rightMargin: hudBand.edgeMargin
            anchors.bottom: parent.bottom
            spacing: root.scaled(7)

            readonly property int tileCount: root.auraAvailable ? 5 : 4
            readonly property real available: root.width - vitalsPlate.width - 2 * hudBand.edgeMargin - root.scaled(12) - (tileCount - 1) * abilityCooldowns.spacing
            readonly property int tileSize: Math.min(root.scaled(86), Math.floor(available / tileCount))

            Item {
                id: weaponStanceChip
                objectName: "rpgWeaponStanceChip"

                anchors.right: parent.right
                width: stanceLabel.implicitWidth + root.scaled(18)
                height: root.scaled(22)
                visible: root.canSwitchWeapon

                RpgSlip {
                    edgeSize: root.scaled(2)
                }

                Text {
                    id: stanceLabel
                    anchors.centerIn: parent
                    text: qsTr("%1  ·  %2 to swap").arg(root.bowStance ? qsTr("BOW") : qsTr("BLADE")).arg(root.key_for("commander.toggle_weapon"))
                    color: root.shade(root.bone, 0.85)
                    font.family: Design.Typography.family
                    font.pixelSize: root.fontSize(Design.Typography.caption)
                    font.weight: Design.Typography.bold
                }
            }

            Row {
                id: abilityCooldowns
                objectName: "rpgAbilityCooldowns"

                anchors.right: parent.right
                spacing: Math.max(1, root.scaled(2))

                Repeater {
                    model: {
                        var tiles = [{
                                "name": qsTr("SPECIAL"),
                                "icon": "attack",
                                "action": "commander.special_action",
                                "cdKey": "shield_bash_cooldown_remaining",
                                "totalKey": "shield_bash_cooldown",
                                "readyKey": "shield_bash_ready"
                            }, {
                                "name": qsTr("RUSH"),
                                "icon": "run",
                                "action": "commander.ability_vanguard_rush",
                                "cdKey": "vanguard_rush_cooldown_remaining",
                                "totalKey": "vanguard_rush_cooldown",
                                "readyKey": "vanguard_rush_ready"
                            }, {
                                "name": qsTr("WIND"),
                                "icon": "heal",
                                "action": "commander.ability_second_wind",
                                "cdKey": "second_wind_cooldown_remaining",
                                "totalKey": "second_wind_cooldown",
                                "readyKey": "second_wind_ready"
                            }];
                        if (root.auraAvailable)
                            tiles.push({
                                    "name": qsTr("AURA"),
                                    "icon": "aura",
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
                                "icon": "rally",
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
                        readonly property bool special: abilityTile.modelData.action === "commander.special_action"
                        readonly property bool bash: special && root.guarding
                        readonly property string title: bash ? qsTr("BASH") : abilityTile.modelData.name
                        readonly property bool isReady: !isActive && ((special && !bash) || root.status_value(modelData.readyKey, true) === true)
                        // What is left of its time or its rest. A tile that counts nothing down
                        // and is not ready cannot be used where he is.
                        readonly property real seconds: Number(root.status_value(isActive && modelData.activeRemainingKey ? modelData.activeRemainingKey : modelData.cdKey, 0))
                        readonly property bool counting: !isReady && (isActive || seconds > 0)
                        readonly property real cdRatio: isReady ? 0 : isActive ? (abilityTile.modelData.activeRemainingKey !== undefined ? 1.0 - root.cooldown_ratio(abilityTile.modelData.activeRemainingKey, abilityTile.modelData.activeTotalKey) : 0.0) : root.cooldown_ratio(abilityTile.modelData.cdKey, abilityTile.modelData.totalKey)

                        objectName: "rpgAbilityTile_" + abilityTile.modelData.action
                        width: abilityColumn.tileSize
                        height: root.scaled(82)
                        Accessible.name: keycapLabel.text + " " + title
                        Accessible.description: isReady ? qsTr("Ready") : counting ? cooldownLabel.text : ""
                        transform: Translate {
                            x: Design.Motion.reducedMotion ? 0 : Math.sin(abilityTile.denied * Math.PI * 6.0) * root.scaled(3) * abilityTile.denied
                        }

                        Design.IronPlate {
                            anchors.fill: parent
                            fill: abilityTile.isActive ? Design.Theme.rowSelectedFill : Design.Theme.backgroundRaised
                            fillOpacity: abilityTile.isReady ? 0.94 : 0.87
                            recessed: !abilityTile.isReady
                            bevel: 0
                            edge: abilityTile.denied > 0.0 ? root.ember : "transparent"
                            edgeWidth: abilityTile.denied > 0.0 ? Design.Metrics.borderFocus : 0
                        }

                        Rectangle {
                            x: 2
                            width: parent.width - 4
                            height: (parent.height - 4) * (1.0 - abilityTile.cdRatio)
                            y: parent.height - 2 - height
                            visible: abilityTile.counting
                            color: root.shade(abilityTile.isActive ? root.bronzeBright : root.bone, 0.11)

                            Rectangle {
                                width: parent.width
                                height: Math.max(1, root.scaled(2))
                                color: root.shade(root.bone, 0.45)
                            }
                        }

                        Design.IronVectorIcon {
                            anchors.centerIn: parent
                            anchors.verticalCenterOffset: -root.scaled(11)
                            width: root.scaled(36)
                            height: width
                            iconId: abilityTile.bash ? "guard" : abilityTile.modelData.icon
                            accent: abilityTile.modelData.icon === "heal" ? Design.Theme.success : Design.Theme.accent
                            opacity: abilityTile.isReady ? 1 : 0.18
                        }

                        Text {
                            id: cooldownLabel
                            objectName: "rpgAbilityRest_" + abilityTile.modelData.action
                            visible: abilityTile.counting
                            anchors.centerIn: parent
                            anchors.verticalCenterOffset: -root.scaled(10)
                            text: {
                                if (abilityTile.isActive && !abilityTile.modelData.activeRemainingKey)
                                    return qsTr("ON");
                                var seconds = abilityTile.seconds;
                                return seconds > 0 && seconds < 1 ? seconds.toFixed(1) : String(Math.ceil(seconds));
                            }
                            color: abilityTile.isActive ? root.bronzeBright : root.bone
                            font.family: Design.Typography.family
                            font.pixelSize: root.fontSize(Design.Typography.heading)
                            font.weight: Design.Typography.bold
                        }

                        Keycap {
                            id: keycapLabel
                            objectName: "rpgAbilityKey_" + abilityTile.modelData.action
                            anchors.top: parent.top
                            anchors.right: parent.right
                            anchors.margins: root.scaled(5)
                            opacity: abilityTile.isReady ? 1 : 0.6
                            text: root.key_for(abilityTile.modelData.action)
                            pixelSize: root.fontSize(Design.Typography.caption)
                        }

                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: root.scaled(8)
                            width: abilityTile.width - root.scaled(6)
                            text: abilityTile.title
                            horizontalAlignment: Text.AlignHCenter
                            fontSizeMode: Text.HorizontalFit
                            minimumPixelSize: Math.round(root.fontSize(Design.Typography.label) * 0.8)
                            elide: Text.ElideRight
                            color: abilityTile.isReady ? root.bone : Design.Theme.textSecondary
                            font.family: Design.Typography.family
                            font.pixelSize: root.fontSize(Design.Typography.label)
                            font.weight: Design.Typography.bold
                            font.letterSpacing: Design.Typography.trackingNormal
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
            "locked": status_value("focus_marker_locked", false) === true,
            "cameraMode": String(status_value("camera_mode", "")),
            "stance": String(status_value("weapon_stance", "")),
            "outcomeAge": Number(status_value("last_input_outcome_age", 0)),
            "refusalSequence": Number(status_value("refusal_sequence", -1))
        };
    }

    function reset_feedback() {
        vitalsColumn.clear_feedback();
        damageVignette.clear();
        focusMarker.projection = null;
        hitMarker.clear();
        dodgeTrail.clear();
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
        if (outcome === 2)
            return perfectGuardFlash.play();
        if (outcome === 3)
            return dodgeTrail.play();

        const hurt = outcome !== 1;
        const weight = hurt ? Math.min(1, 0.35 + Number(status_value("blow_severity", 0)) * 8) : 0.4;
        damageVignette.flash(true, Number(status_value("blow_screen_bearing", 0)), hurt ? ember : bronze, weight * 0.85);
        if (hurt)
            vitalsColumn.flash_wound(Number(status_value("blow_region", 1)));
        if (outcome === 4)
            guardBreakShock.play();
    }

    function update_contact(before, now) {
        if (now.blow !== before.blow)
            show_blow();
        else if (now.hp < before.hp)
            damageVignette.flash(false, 0, ember, (before.hp - now.hp) * 5);
        if (now.hit !== before.hit) {
            hitMarker.killed = status_value("recent_hit_killed", false) === true;
            hitMarker.blocked = !hitMarker.killed && status_value("recent_hit_blocked", false) === true;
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
        vitalsColumn.show_experience(before.xp, now.xp);
        if (before.level > 0 && now.level > before.level)
            modeToast.show(qsTr("LEVEL %1  ·  SKILL POINT EARNED").arg(now.level), true);
    }
}
