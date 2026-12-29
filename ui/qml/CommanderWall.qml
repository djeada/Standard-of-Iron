import QtQuick 2.15
import StandardOfIron.Core 1.0
import StandardOfIron.Design 1.0 as Design

// The wall when the player fights as his commander: on the left the man himself, in the
// middle what he can do, on the right whom he is up against.
Item {
    id: wall

    // The overlay, for what it knows of the commander and of the keys.
    required property Item host

    readonly property string nation: String(host.status_value("nation", ""))
    // As long as the three pieces are at their longest, in units, with room between them.
    // On a narrow screen what he can do stands on a course of its own.
    readonly property bool stacked: width < 1060
    readonly property real natural_unit: Math.max(host.height / 1440, 0.68) * Design.A11y.uiScale
    readonly property real unit: Math.min(natural_unit, width / (stacked ? 1290 : 2140))
    readonly property real course: Math.round(WallStyle.stone_height * unit)
    readonly property real figures: Math.round(WallStyle.rise * unit)

    readonly property int life: Number(host.status_value("max_health", 0))
    readonly property var progress: host.progress
    readonly property real quarters: Math.ceil(host.staminaRatio * 4 - 0.02)

    // Which wound costs him what.
    readonly property var wounds: {
        const shares = host.status_value("wounds", []);
        return [qsTr("Head wounded: his guard recovers slowly"), qsTr("Body wounded: he tires sooner"), qsTr("Arm wounded: weaker blows"), qsTr("Leg wounded: slower stride")].filter((words, region) => Number(shares[region] || 0) >= 1);
    }

    readonly property alias opponent: opponent

    function show_experience(before, after) {
        if (after < before)
            lesson.stop();
        else if (before >= 0 && after > before)
            lesson.add(after - before);
    }

    function forget_experience() {
        lesson.stop();
    }

    // A flurry of hits gives one running total, even across a level boundary.
    Timer {
        id: lesson

        property int gain: 0

        function add(amount) {
            gain = (running ? gain : 0) + amount;
            restart();
        }

        interval: 1500
    }

    implicitHeight: course + figures + (stacked ? course + figures : 0)

    component Stone: WallStone {
        live: false
        unit: wall.unit
        nation: wall.nation
    }

    // --- The man himself ---------------------------------------------------------------
    Row {
        id: man

        objectName: "rpgVitalsPlate"
        anchors.left: parent.left
        anchors.bottom: parent.bottom

        Stone {
            id: life_stone

            width: Math.round(330 * unit)
            words: String(wall.host.status_value("name", ""))
            small_words: [life_words.text, level_words.text].filter(words => words !== "").join("  ·  ")

            Battlements {
                objectName: "rpgHealthMeter"
                x: 12 * unit - life_stone.width / 2
                y: 4 * unit - height
                unit: wall.unit
                nation: wall.nation
                value: wall.host.healthRatio
                subject: wall.life > 0 ? Number(wall.host.status_value("id", 0)) || 1 : 0
            }

            QtObject {
                id: life_words

                objectName: "rpgHealthValue"

                readonly property string text: wall.life > 0 ? qsTr("%1 of %2").arg(Number(wall.host.status_value("health", 0))).arg(wall.life) : ""
            }

            QtObject {
                id: level_words

                objectName: "rpgLevel"

                readonly property string text: lesson.running ? qsTr("+%1 XP").arg(lesson.gain) : wall.progress.level > 0 ? qsTr("Level %1").arg(wall.progress.level) : ""
            }
        }

        Stone {
            objectName: "rpgPostureBar"
            pattern: 1
            least_width: 118
            words: qsTr("Guard")
            small_words: WallStyle.guard_words(wall.host.postureRatio, wall.host.guardBroken)
            pressing: wall.host.guardBroken || wall.host.postureRatio > 0.75
            chosen: wall.host.guarding

            BreakingShield {
                unit: wall.unit
                nation: wall.nation
                strain: wall.host.postureRatio
                broken: wall.host.guardBroken
            }
        }

        Stone {
            id: breath

            objectName: "rpgStaminaMeter"
            pattern: 2
            least_width: 150
            words: wall.host.breathless ? qsTr("Winded") : qsTr("Stamina")
            small_words: [qsTr("used up"), qsTr("a quarter"), qsTr("half"), qsTr("three quarters"), qsTr("full")][wall.quarters]
            pressing: wall.host.breathless || wall.host.staminaRatio < 0.2

            Repeater {
                model: 4

                delegate: Miniature {
                    required property int index
                    readonly property real held: Math.max(0, Math.min(1, wall.host.staminaRatio * 4 - index))
                    readonly property bool empty: index >= wall.quarters

                    x: (index - 1.5) * 33 * wall.unit - width / 2
                    y: below_feet - height + (index % 2 ? 2 : -2) * wall.unit
                    unit: wall.unit * (empty ? 0.40 : 0.48)
                    nation: wall.nation
                    picture: empty ? "gear/jug_empty" : "gear/jug"
                    painted: empty ? 1 : held
                }
            }
        }

        // The animal under him loses its paint with its strength. A boat has none to lose.
        Stone {
            id: mount

            readonly property bool elephant: wall.host.mount === "elephant"

            objectName: "rpgMountBar"
            visible: wall.host.mount !== "" && wall.host.mount !== "boat"
            pattern: 3
            least_width: elephant ? 150 : 112
            words: elephant ? qsTr("Elephant") : qsTr("Horse")
            small_words: qsTr("%1%").arg(Math.round(wall.host.mountHealth * 100))
            pressing: wall.host.mountHealth < 0.3

            Miniature {
                x: -width / 2
                y: below_feet - height
                unit: wall.unit
                nation: wall.nation
                picture: mount.elephant ? "troops/elephant" : "troops/horse_swordsman"
                painted: wall.host.mountHealth
            }
        }
    }

    WallEnd {
        anchors.left: man.right
        anchors.bottom: parent.bottom
        unit: wall.unit
        nation: wall.nation
    }

    // What he should know of himself, over his name.
    Column {
        anchors.left: parent.left
        anchors.leftMargin: 14 * wall.unit
        anchors.bottom: man.top
        anchors.bottomMargin: 22 * wall.unit

        Lime {
            objectName: "rpgWounds"
            visible: text !== ""
            text: wall.wounds.join("\n")
            refused: true
            font.pixelSize: Design.Typography.painted(24, wall.unit)
        }

        Lime {
            objectName: "rpgSkillPoints"
            visible: wall.progress.points > 0
            text: qsTr("[%1] Skills +%2").arg(wall.host.key_for("commander.equipment_bag")).arg(wall.progress.points || 0)
            font.pixelSize: Design.Typography.painted(24, wall.unit)
        }
    }

    // --- What he can do ----------------------------------------------------------------
    WallEnd {
        anchors.right: skills.left
        anchors.bottom: skills.bottom
        leftward: true
        unit: wall.unit
        nation: wall.nation
    }

    Row {
        id: skills

        objectName: "rpgAbilityCooldowns"
        anchors.horizontalCenter: parent.horizontalCenter
        // The man's own piece of the wall is longer than his opponent's.
        anchors.horizontalCenterOffset: wall.stacked ? 0 : Math.round(60 * wall.unit)
        anchors.bottom: parent.bottom
        anchors.bottomMargin: wall.stacked ? wall.course + wall.figures : 0

        Repeater {
            model: {
                const skills = [{
                        "name": qsTr("Special"),
                        "picture": "special",
                        "action": "commander.special_action",
                        "key": "shield_bash"
                    }, {
                        "name": qsTr("Rush"),
                        "picture": "rush",
                        "action": "commander.ability_vanguard_rush",
                        "key": "vanguard_rush"
                    }, {
                        "name": qsTr("Wind"),
                        "picture": "wind",
                        "action": "commander.ability_second_wind",
                        "key": "second_wind"
                    }, {
                        "name": qsTr("Rally"),
                        "picture": "rally",
                        "action": "commander.rally",
                        "key": "rally",
                        "active": "rally_in_progress"
                    }];
                if (wall.host.auraAvailable)
                    skills.splice(3, 0, {
                            "name": qsTr("Aura"),
                            "picture": "aura",
                            "action": "commander.ability_aura",
                            "key": "aura",
                            "active": "aura_active",
                            "lasts": true
                        });
                return skills;
            }

            delegate: Stone {
                id: skill

                required property var modelData
                required property int index

                readonly property real denied: wall.host.deniedAction === modelData.action ? wall.host.deniedPulse : 0
                readonly property bool active: modelData.active !== undefined && wall.host.status_value(modelData.active, false) === true
                readonly property bool special: modelData.action === "commander.special_action"
                // Behind his shield he strikes with it instead.
                readonly property bool bash: special && wall.host.guarding
                readonly property bool ready: !active && ((special && !bash) || wall.host.status_value(modelData.key + "_ready", true) === true)
                // What is left of its time or its rest. A skill that counts nothing down and
                // is not ready cannot be used where he is.
                readonly property string clock: modelData.key + (active ? "" : "_cooldown")
                readonly property real seconds: ready || (active && !modelData.lasts) ? 0 : Number(wall.host.status_value(clock + "_remaining", 0))
                readonly property real share: active ? (modelData.lasts ? wall.host.cooldown_ratio("aura_remaining", "aura_duration") : 1) : ready ? 1 : seconds > 0 ? 1 - wall.host.cooldown_ratio(clock + "_remaining", clock) : 0
                readonly property string shortcut: wall.host.key_for(modelData.action)

                objectName: "rpgAbilityTile_" + modelData.action
                pattern: index
                least_width: 108
                most_width: 130
                words: bash ? qsTr("Bash") : modelData.name
                small_words: seconds > 0 ? (active ? qsTr("%1, for %2 s") : qsTr("%1, in %2 s")).arg(shortcut).arg(Math.ceil(seconds)) : shortcut
                possible: ready || active
                chosen: active
                transform: Translate {
                    x: Design.Motion.reducedMotion ? 0 : Math.sin(skill.denied * Math.PI * 6) * 5 * wall.unit * skill.denied
                }

                Miniature {
                    x: -width / 2
                    y: below_feet - height
                    unit: wall.unit
                    nation: wall.nation
                    picture: ["aura", "rally"].includes(skill.modelData.picture) ? "orders/" + skill.modelData.picture : "skills/" + (skill.bash ? "bash" : skill.modelData.picture)
                    painted: skill.share
                }
            }
        }

        // The other weapon he carries, and the key that draws it.
        Stone {
            objectName: "rpgWeaponStanceChip"
            pattern: 1
            least_width: 108
            visible: wall.host.canSwitchWeapon
            words: wall.host.bowStance ? qsTr("Blade") : qsTr("Bow")
            small_words: wall.host.key_for("commander.toggle_weapon")

            Miniature {
                x: -width / 2
                y: below_feet - height
                unit: wall.unit
                nation: wall.nation
                picture: wall.host.bowStance ? "skills/blade" : "skills/bow"
            }
        }
    }

    WallEnd {
        anchors.left: skills.right
        anchors.bottom: skills.bottom
        unit: wall.unit
        nation: wall.nation
    }

    // --- Whom he is up against ---------------------------------------------------------
    RpgOpponent {
        id: opponent

        objectName: "rpgTargetPlate"
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        unit: wall.unit
        champion: wall.host.champion
        faced: wall.host.focusTarget
        locked: wall.host.lockedOn
    }
}
