import QtQuick 2.15
import QtQuick.Layouts 2.15
import StandardOfIron.Design 1.0 as Design

ColumnLayout {
    id: vitalsColumn

    required property var hud

    function clear_feedback() {
        xpBurst.stop();
        woundFlashFade.stop();
        woundFigure.struckRegion = -1;
    }

    function flash_wound(region) {
        woundFigure.flash(region);
    }

    function show_experience(before, after) {
        if (after < before)
            xpBurst.stop();
        else if (before >= 0 && after > before)
            xpBurst.add(after - before);
    }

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

    component BodyPart: Rectangle {
        required property int region

        radius: width / 2
        color: woundFigure.tone(region)

        Behavior on color  {
            ColorAnimation {
                duration: Design.Motion.fast
            }
        }
    }

    anchors.left: parent.left
    anchors.right: parent.right
    anchors.top: parent.top
    anchors.margins: hud.scaled(11)
    spacing: hud.scaled(6)

    RowLayout {
        Layout.fillWidth: true
        spacing: hud.scaled(8)

        Text {
            Layout.fillWidth: true
            text: String(hud.status_value("name", ""))
            color: hud.shade(hud.bone, 0.88)
            elide: Text.ElideRight
            fontSizeMode: Text.HorizontalFit
            minimumPixelSize: Math.round(hud.fontSize(Design.Typography.caption) * 0.78)
            font.family: Design.Typography.titleFamily
            font.pixelSize: hud.fontSize(Design.Typography.caption)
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

            readonly property var wounds: hud.status_value("wounds", [0, 0, 0, 0])
            readonly property real unit: hud.scaled(4)
            property int struckRegion: -1

            function flash(region) {
                struckRegion = region;
                woundFlashFade.restart();
            }

            function tone(region) {
                var level = Math.min(1.0, Number(wounds[region] || 0));
                if (region === struckRegion)
                    return hud.bone;
                if (level >= 1.0)
                    return hud.ember;
                return Qt.tint(hud.shade(hud.bone, 0.38), hud.shade(hud.ember, level * 0.75));
            }

            objectName: "rpgWoundFigure"
            Layout.alignment: Qt.AlignVCenter
            Layout.preferredWidth: unit * 5
            Layout.preferredHeight: unit * 6.5
            visible: Number(hud.status_value("max_health", 0)) > 0

            Timer {
                id: woundFlashFade

                interval: 260
                onTriggered: woundFigure.struckRegion = -1
            }

            BodyPart {
                objectName: "rpgWoundHead"
                region: 0
                x: woundFigure.unit * 1.75
                width: woundFigure.unit * 1.5
                height: width
            }

            BodyPart {
                objectName: "rpgWoundTorso"
                region: 1
                x: woundFigure.unit * 1.5
                y: woundFigure.unit * 1.75
                width: woundFigure.unit * 2
                height: woundFigure.unit * 2.25
                radius: woundFigure.unit * 0.3
            }

            Repeater {
                model: [0.25, 3.75]

                delegate: BodyPart {
                    required property real modelData

                    objectName: "rpgWoundArm"
                    region: 2
                    x: woundFigure.unit * modelData
                    y: woundFigure.unit * 1.75
                    width: woundFigure.unit
                    height: woundFigure.unit * 2.4
                }
            }

            Repeater {
                model: [1.5, 2.6]

                delegate: BodyPart {
                    required property real modelData

                    objectName: "rpgWoundLeg"
                    region: 3
                    x: woundFigure.unit * modelData
                    y: woundFigure.unit * 4.2
                    width: woundFigure.unit * 0.9
                    height: woundFigure.unit * 2.3
                }
            }
        }

        Text {
            objectName: "rpgHealthValue"
            Layout.alignment: Qt.AlignVCenter
            visible: Number(hud.status_value("max_health", 0)) > 0
            text: qsTranslate("RpgFpvOverlay", "HP %1/%2").arg(Number(hud.status_value("health", 0))).arg(Number(hud.status_value("max_health", 0)))
            color: hud.shade(hud.bone, 0.96)
            font.family: Design.Typography.family
            font.pixelSize: hud.fontSize(Design.Typography.caption)
            font.weight: Design.Typography.bold
        }
    }

    RpgMeter {
        objectName: "rpgHealthMeter"

        Layout.fillWidth: true
        Layout.preferredHeight: hud.scaled(19)
        value: hud.healthRatio
        subject: Number(hud.status_value("id", 0))
        trails: true
        fillColor: Qt.darker(hud.ember, 1.18)
        segments: 4
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: hud.scaled(6)

        RpgMeter {
            objectName: "rpgStaminaMeter"

            Layout.fillWidth: true
            Layout.maximumWidth: vitalsColumn.width * 0.84
            Layout.preferredHeight: hud.scaled(10)
            value: hud.staminaRatio
            fillColor: Qt.darker(Design.Theme.success, 1.35)
            alarm: Math.max(hud.staminaDenied, hud.winded ? 0.7 : 0.0)
            crest: false
            starved: hud.winded || hud.staminaRatio < 0.2
        }

        Text {
            objectName: "rpgStaminaDenied"

            text: hud.breathless ? qsTranslate("RpgFpvOverlay", "Winded") : qsTranslate("RpgFpvOverlay", "Stamina")
            color: hud.breathless ? hud.ember : Design.Theme.textSecondary
            elide: Text.ElideRight
            font.family: Design.Typography.family
            font.pixelSize: hud.fontSize(Design.Typography.caption)
            font.weight: Design.Typography.bold
        }
    }

    RowLayout {
        objectName: "rpgMountBar"

        visible: hud.mount !== ""
        Layout.fillWidth: true
        spacing: hud.scaled(6)

        RpgMeter {
            objectName: "rpgMountMeter"

            Layout.fillWidth: true
            Layout.preferredHeight: hud.scaled(10)
            value: hud.mountHealth
            subject: Number(hud.status_value("mount_id", 0))
            trails: true
            fillColor: hud.mountHealth < 0.3 ? hud.ember : hud.bronze
            crest: false
        }

        Text {
            objectName: "rpgMountLabel"
            text: hud.mount === "elephant" ? qsTranslate("RpgFpvOverlay", "Elephant") : qsTranslate("RpgFpvOverlay", "Horse")
            color: hud.mountHealth < 0.3 ? hud.ember : Design.Theme.textSecondary
            elide: Text.ElideRight
            font.family: Design.Typography.family
            font.pixelSize: hud.fontSize(Design.Typography.caption)
            font.weight: Design.Typography.bold
        }
    }

    RowLayout {
        id: postureBar
        objectName: "rpgPostureBar"

        Layout.fillWidth: true
        spacing: hud.scaled(6)
        opacity: hud.postureRatio > 0.05 || hud.guardBroken || hud.guarding ? 1.0 : 0.56

        Behavior on opacity  {
            NumberAnimation {
                duration: Design.Motion.normal
            }
        }

        RpgMeter {
            Layout.fillWidth: true
            Layout.maximumWidth: vitalsColumn.width * 0.84
            Layout.preferredHeight: hud.scaled(10)
            value: hud.postureRatio
            fillColor: hud.postureRatio > 0.75 ? hud.ember : Design.Theme.warning
            crest: false
            segments: 6
        }

        Text {
            objectName: "rpgPostureLabel"
            text: hud.guardBroken ? qsTranslate("RpgFpvOverlay", "Guard broken") : qsTranslate("RpgFpvOverlay", "Posture")
            color: hud.guardBroken || hud.postureRatio > 0.75 ? hud.ember : Design.Theme.textSecondary
            elide: Text.ElideRight
            font.family: Design.Typography.family
            font.pixelSize: hud.fontSize(Design.Typography.caption)
            font.weight: Design.Typography.bold
        }
    }

    RowLayout {
        visible: hud.progress.level > 0
        Layout.fillWidth: true
        spacing: hud.scaled(6)

        Text {
            objectName: "rpgLevel"
            text: xpBurst.running ? qsTranslate("RpgFpvOverlay", "+%1 XP").arg(xpBurst.gain) : qsTranslate("RpgFpvOverlay", "Level %1").arg(hud.progress.level || 1)
            color: xpBurst.running ? Design.Theme.success : hud.bronzeBright
            font.family: Design.Typography.family
            font.pixelSize: hud.fontSize(Design.Typography.caption)
            font.weight: Design.Typography.bold
        }

        RpgMeter {
            objectName: "rpgExperience"
            Layout.fillWidth: true
            Layout.preferredHeight: hud.scaled(10)
            value: hud.progress.next_xp > 0 ? hud.progress.xp / hud.progress.next_xp : 1
            // A new level is a new measure, not a fall.
            subject: hud.progress.level || 0
            fillColor: hud.bronze
            crest: false
        }

        Text {
            visible: hud.progress.points > 0
            text: qsTranslate("RpgFpvOverlay", "[%1] Skills +%2").arg(hud.key_for("commander.equipment_bag")).arg(hud.progress.points || 0)
            color: hud.bronzeBright
            font.family: Design.Typography.family
            font.pixelSize: hud.fontSize(Design.Typography.caption)
        }
    }
}
