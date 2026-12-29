import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// The basics on taking command and again on taking the reins. After that only the
// key for what is right before him: an animal to ride, or a jump that takes him up,
// over or across something. A key has one name wherever it is shown.
RpgPassing {
    id: controlsStrip
    objectName: "rpgControlsStrip"

    required property var hud
    required property bool comboVisible

    function start_intro() {
        introduction.restart();
    }

    function end_intro() {
        introduction.stop();
    }

    function show_ride(mounted) {
        if (mounted)
            firstRide.restart();
        else
            firstRide.stop();
    }

    width: Math.min(hud.width - hud.scaled(36), controlsFlow.childrenRect.width + hud.scaled(24))
    height: controlsFlow.childrenRect.height + hud.scaled(12)
    said: []
    says: entries.length > 0 && !hud.equipmentOpen && !comboVisible ? entries : null

    readonly property bool inCombat: hud.lockedOn || hud.guarding || hud.bowDrawing || hud.incomingStrength > 0 || hud.status_value("is_attacking", false) === true
    // Read by itself, so that the hints are not built anew with every status.
    readonly property string offer: {
        var animal = String(hud.status_value("ride_offered", ""));
        if (animal !== "")
            return animal;
        if (inCombat)
            return "";
        if (hud.status_value("jump_offered", false) === true)
            return "jump";
        if (firstRide.running)
            return "riding";
        return introduction.running ? "basics" : "";
    }
    // Once anything else is said the introduction is over.
    onOfferChanged: if (offer !== "basics")
        introduction.stop()

    readonly property var entries: {
        var jump = [hud.key_for("commander.jump"), qsTranslate("RpgFpvOverlay", "Jump")];
        var ride = hud.key_for("commander.ride");
        switch (offer) {
        case "horse":
            return [[ride, qsTranslate("RpgFpvOverlay", "Ride the horse")]];
        case "elephant":
            return [[ride, qsTranslate("RpgFpvOverlay", "Ride the elephant")]];
        case "boat":
            return [[ride, qsTranslate("RpgFpvOverlay", "Take the boat")]];
        case "riding":
            var sprint = hud.key_for("commander.sprint");
            if (hud.mount === "boat")
                return [[sprint, qsTranslate("RpgFpvOverlay", "Row hard")], [ride, qsTranslate("RpgFpvOverlay", "Go ashore")]];
            var getOff = [ride, qsTranslate("RpgFpvOverlay", "Get off")];
            if (hud.mount === "elephant")
                return [[hud.key_for("commander.primary_action"), hud.bowStance ? qsTranslate("RpgFpvOverlay", "Draw, release to shoot") : qsTranslate("RpgFpvOverlay", "Stamp")], [sprint, qsTranslate("RpgFpvOverlay", "Run")], getOff];
            return [[sprint, qsTranslate("RpgFpvOverlay", "Gallop")], jump, [hud.key_for("commander.ability_vanguard_rush"), qsTranslate("RpgFpvOverlay", "Spur")], getOff];
        case "jump":
            return [jump];
        case "basics":
            return [[hud.key_for("commander.primary_action"), hud.bowStance ? qsTranslate("RpgFpvOverlay", "Draw, release to shoot") : qsTranslate("RpgFpvOverlay", "Strike")], [hud.key_for("commander.secondary_action"), hud.bowStance ? qsTranslate("RpgFpvOverlay", "Cancel draw") : qsTranslate("RpgFpvOverlay", "Guard")], jump, [hud.key_for("commander.dodge"), qsTranslate("RpgFpvOverlay", "Dodge")], [hud.key_for("commander.sprint"), qsTranslate("RpgFpvOverlay", "Sprint")], [hud.key_for("global.toggle_control_mode"), qsTranslate("RpgFpvOverlay", "Army view")]];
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
        anchors.leftMargin: hud.scaled(12)
        anchors.topMargin: hud.scaled(6)
        width: Math.max(hud.scaled(120), hud.width - hud.scaled(92))
        spacing: hud.scaled(14)

        Repeater {
            id: controlsRepeater
            model: controlsStrip.said

            delegate: Design.IronKeyHint {
                required property var modelData

                width: Math.min(implicitWidth, controlsFlow.width)
                key: modelData[0]
                action: modelData[1]
                lime: true
                columnSpacing: hud.scaled(5)
                keySize: hud.fontSize(Design.Typography.caption)
                actionSize: hud.fontSize(Design.Typography.caption)
            }
        }
    }
}
