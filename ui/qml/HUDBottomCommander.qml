import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0

RowLayout {
    id: bottomRoot

    readonly property bool fpv_mode: typeof game !== 'undefined' && game.commander.mode_state === "active"

    property var external_status: null
    property var commander_status: default_status()

    function default_status() {
        return {
            "has_commander": false,
            "id": 0,
            "name": qsTr("Commander"),
            "nation": "",
            "alive": false,
            "health": 0,
            "max_health": 0,
            "health_ratio": 0.0,
            "stamina_ratio": 1.0,
            "is_running": false,
            "can_run": false,
            "rally_cooldown": 0.0,
            "rally_cooldown_remaining": 0.0,
            "rally_feedback_time": 0.0,
            "rally_ready": false,
            "rally_placing": false,
            "rally_in_progress": false,
            "rally_is_planting": false,
            "rally_has_flag": false,
            "rally_action_progress": 0.0,
            "aura_active": false,
            "aura_available": false,
            "aura_duration": 0.0,
            "aura_remaining": 0.0,
            "aura_cooldown": 0.0,
            "aura_cooldown_remaining": 0.0,
            "aura_ready": false,
            "combo_step": 0,
            "posture": 0.0,
            "posture_max": 100.0,
            "posture_ratio": 0.0,
            "punish_window_remaining": 0.0,
            "punish_active": false,
            "perfect_guard_remaining": 0.0,
            "perfect_guard_active": false,
            "guard_break_remaining": 0.0,
            "guard_broken": false,
            "finisher_ready": false,
            "camera_mode": "Chase",
            "locked_target_name": "",
            "shield_bash_cooldown": 3.0,
            "shield_bash_cooldown_remaining": 0.0,
            "shield_bash_ready": true,
            "vanguard_rush_cooldown": 4.5,
            "vanguard_rush_cooldown_remaining": 0.0,
            "vanguard_rush_ready": true,
            "second_wind_cooldown": 8.0,
            "second_wind_cooldown_remaining": 0.0,
            "second_wind_ready": true
        };
    }

    function refresh_status() {
        if (typeof game !== 'undefined' && game.commander.status) {
            commander_status = game.commander.status();
            return;
        }
        commander_status = default_status();
    }

    function status_value(key, fallback) {
        return commander_status && commander_status[key] !== undefined ? commander_status[key] : fallback;
    }

    function key_for(actionId) {
        var revision = InputBindings.revision;
        var label = InputBindings.display_shortcut_for(actionId);
        return label && label.length > 0 ? label : "?";
    }

    function move_keys() {
        return key_for("commander.move_forward") + key_for("commander.strafe_left") + key_for("commander.move_back") + key_for("commander.strafe_right");
    }

    function ratio_color(ratio) {
        if (ratio > 0.6)
            return Theme.accent;
        if (ratio > 0.3)
            return Design.Theme.borderStrong;
        return Design.Theme.danger;
    }

    function rally_progress() {
        if (status_value("rally_is_planting", false))
            return Math.max(0, Math.min(1, Number(status_value("rally_action_progress", 0))));
        if (status_value("rally_in_progress", false))
            return 0.25;
        if (status_value("rally_placing", false))
            return 0.12;
        return status_value("rally_has_flag", false) ? 1 : 0;
    }

    function rally_label() {
        if (!status_value("has_commander", false))
            return qsTr("Commander unavailable");
        if (status_value("rally_placing", false))
            return qsTr("Choose destination");
        if (status_value("rally_is_planting", false))
            return qsTr("Planting flag");
        if (status_value("rally_in_progress", false))
            return qsTr("Moving commander");
        if (status_value("rally_has_flag", false))
            return qsTr("Flag active");
        return qsTr("Ready");
    }

    function rally_description() {
        if (status_value("rally_placing", false))
            return qsTr("Left-click where you want the commander to plant the rally flag.");
        if (status_value("rally_is_planting", false))
            return qsTr("The commander is planting the flag. Interrupting him cancels the rally.");
        if (status_value("rally_in_progress", false))
            return qsTr("The commander is on the way to plant the flag.");
        if (status_value("rally_has_flag", false))
            return qsTr("Your troops have orders to move to this flag.");
        return qsTr("Choose a destination. Your commander will march there, plant the flag and order all troops under your control to gather there.");
    }

    function rally_button_text() {
        if (status_value("rally_placing", false))
            return qsTr("Cancel Flag Placement");
        if (status_value("rally_in_progress", false))
            return qsTr("Rally in Progress");
        var shortcut = key_for("rts.commander_rally");
        return status_value("rally_has_flag", false) ? qsTr("Move Rally Flag [%1]").arg(shortcut) : qsTr("Place Rally Flag [%1]").arg(shortcut);
    }

    function cooldown_progress(cooldownKey, remainingKey) {
        var cooldown = Math.max(0.001, Number(status_value(cooldownKey, 0)));
        var remaining = Number(status_value(remainingKey, 0));
        return Math.max(0, Math.min(1, 1 - remaining / cooldown));
    }

    function combat_abilities() {
        return [{
                "title": qsTr("Vanguard Rush"),
                "key": key_for("commander.ability_vanguard_rush"),
                "description": qsTr("Rush your target to knock them back and leave them briefly vulnerable."),
                "readyKey": "vanguard_rush_ready",
                "cooldownKey": "vanguard_rush_cooldown",
                "remainingKey": "vanguard_rush_cooldown_remaining"
            }, {
                "title": qsTr("Second Wind"),
                "key": key_for("commander.ability_second_wind"),
                "description": qsTr("Regain your balance and stamina and prepare to block the next blow."),
                "readyKey": "second_wind_ready",
                "cooldownKey": "second_wind_cooldown",
                "remainingKey": "second_wind_cooldown_remaining"
            }, {
                "title": qsTr("Weapon Special / Shield Bash"),
                "key": key_for("commander.special_action"),
                "description": qsTr("Use your weapon technique, or hold guard and bash with your shield to stagger the enemy."),
                "readyKey": "shield_bash_ready",
                "cooldownKey": "shield_bash_cooldown",
                "remainingKey": "shield_bash_cooldown_remaining"
            }, {
                "title": qsTr("Command Aura"),
                "key": key_for("commander.ability_aura"),
                "description": qsTr("Temporarily empower nearby troops. A glow marks every affected soldier."),
                "readyKey": "aura_ready",
                "cooldownKey": "aura_cooldown",
                "remainingKey": "aura_cooldown_remaining"
            }];
    }

    function stance_label() {
        if (!status_value("has_commander", false))
            return qsTr("Disconnected");
        if (status_value("guard_broken", false))
            return qsTr("Guard broken");
        if (status_value("punish_active", false))
            return qsTr("Counterattack now");
        if (status_value("is_running", false))
            return qsTr("Sprinting");
        return qsTr("Steady");
    }

    Component.onCompleted: refresh_status()
    anchors.fill: parent
    anchors.margins: 8
    spacing: 8

    onExternal_statusChanged: {
        if (external_status)
            commander_status = external_status;
    }

    Timer {
        interval: 100
        repeat: true
        running: bottomRoot.visible && !bottomRoot.external_status
        onTriggered: bottomRoot.refresh_status()
    }

    Connections {
        function onControl_mode_changed() {
            bottomRoot.refresh_status();
        }

        target: (typeof game !== 'undefined') ? game : null
    }

    Rectangle {
        Layout.fillWidth: true
        Layout.preferredWidth: Math.max(330, bottomRoot.width * 0.34)
        Layout.fillHeight: true
        color: "transparent"

        Design.IronPlate {
            anchors.fill: parent
            fill: Design.Theme.panelIron
            fillOpacity: bottomRoot.fpv_mode ? 0.65 : 0.97
            chamfer: Design.Metrics.chamferMedium
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 8
            spacing: 5

            RowLayout {
                Layout.fillWidth: true

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Text {
                        text: qsTr("COMMANDER")
                        color: Design.Theme.borderStrong
                        font.pixelSize: Design.Typography.caption
                        font.bold: true
                    }

                    Text {
                        text: bottomRoot.status_value("name", qsTr("Commander"))
                        color: Theme.textMain
                        font.pixelSize: Design.Typography.body
                        font.bold: true
                        elide: Text.ElideRight
                    }

                    Text {
                        text: bottomRoot.status_value("nation", "") !== "" ? Design.FactionTheme.nameFor(bottomRoot.status_value("nation", "")) : qsTr("Frontline command")
                        color: Theme.textSubLite
                        font.pixelSize: Design.Typography.caption
                        elide: Text.ElideRight
                    }
                }

                Rectangle {
                    Layout.alignment: Qt.AlignTop
                    radius: Design.Metrics.radiusSmall
                    color: bottomRoot.status_value("aura_active", false) ? Design.Theme.selection : Design.Theme.panelLeather
                    implicitWidth: auraRow.implicitWidth + 18
                    implicitHeight: auraRow.implicitHeight + 8

                    Row {
                        id: auraRow

                        anchors.centerIn: parent
                        spacing: 6

                        Design.IronHudIcon {
                            width: Design.Metrics.iconSmall
                            height: width
                            iconId: "aura"
                            opacity: bottomRoot.status_value("aura_active", false) ? 1 : 0.7
                        }

                        Text {
                            id: auraText

                            anchors.verticalCenter: parent.verticalCenter
                            text: bottomRoot.status_value("aura_active", false) ? qsTr("Aura active") : (bottomRoot.status_value("aura_ready", false) ? qsTr("Aura ready") : qsTr("Aura cooling"))
                            color: Theme.textMain
                            font.pixelSize: Design.Typography.caption
                            font.bold: true
                        }
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                visible: !bottomRoot.fpv_mode

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        Text {
                            text: qsTr("HP %1/%2").arg(bottomRoot.status_value("health", 0)).arg(bottomRoot.status_value("max_health", 0))
                            color: Theme.textMain
                            font.pixelSize: Design.Typography.caption
                            font.bold: true
                        }

                        Design.IronProgressBar {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 12
                            value: Number(bottomRoot.status_value("health_ratio", 0))
                            fillColor: Design.Theme.danger
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        opacity: bottomRoot.status_value("can_run", false) ? 1 : 0.45

                        Text {
                            text: bottomRoot.status_value("can_run", false) ? qsTr("STM %1%").arg(Math.round(Number(bottomRoot.status_value("stamina_ratio", 1)) * 100)) : qsTr("Stable")
                            color: Theme.textMain
                            font.pixelSize: Design.Typography.caption
                            font.bold: true
                        }

                        Design.IronProgressBar {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 12
                            value: Number(bottomRoot.status_value("stamina_ratio", 1))
                            fillColor: Design.Theme.success
                        }
                    }
                }

                Text {
                    text: qsTr("Posture")
                    color: Theme.textMain
                    font.pixelSize: Design.Typography.caption
                }

                Design.IronProgressBar {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 10
                    value: Number(bottomRoot.status_value("posture_ratio", 0))
                    fillColor: bottomRoot.status_value("guard_broken", false) ? Design.Theme.danger : (bottomRoot.status_value("perfect_guard_active", false) ? Theme.accent : Design.Theme.borderStrong)
                }
            }

            Text {

                visible: !bottomRoot.fpv_mode
                text: qsTr("State: %1").arg(bottomRoot.stance_label())
                color: Theme.textSubLite
                font.pixelSize: Design.Typography.caption
                wrapMode: Text.WordWrap
                maximumLineCount: 1
                elide: Text.ElideRight
            }

            Text {
                visible: !bottomRoot.fpv_mode
                text: bottomRoot.status_value("perfect_guard_active", false) ? qsTr("Perfect guard active") : (bottomRoot.status_value("finisher_ready", false) ? qsTr("Finishing blow ready") : (bottomRoot.fpv_mode ? qsTr("Aura %1").arg(bottomRoot.status_value("aura_active", false) ? qsTr("empowers nearby troops") : qsTr("is recovering")) : qsTr("Camera: %1").arg(bottomRoot.status_value("camera_mode", qsTr("Chase")))))
                color: Theme.textSubLite
                font.pixelSize: Design.Typography.caption
                wrapMode: Text.WordWrap
            }
        }
    }

    Rectangle {
        Layout.fillWidth: true
        Layout.preferredWidth: Math.max(360, bottomRoot.width * 0.4)
        Layout.fillHeight: true
        color: "transparent"

        Design.IronPlate {
            anchors.fill: parent
            fill: Design.Theme.panelIron
            fillOpacity: bottomRoot.fpv_mode ? 0.65 : 0.97
            chamfer: Design.Metrics.chamferMedium
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 8
            spacing: 6

            Text {
                text: bottomRoot.fpv_mode ? qsTr("ORDERS") : qsTr("ABILITIES")
                color: Design.Theme.borderStrong
                font.pixelSize: Design.Typography.caption
                font.bold: true
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: "transparent"

                Design.IronInlay {
                    anchors.fill: parent
                    rimWidth: 0
                }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: bottomRoot.fpv_mode ? 6 : 8
                    spacing: bottomRoot.fpv_mode ? 3 : 8

                    RowLayout {
                        Layout.fillWidth: true

                        Text {
                            text: qsTr("Rally")
                            color: Theme.textMain
                            font.pixelSize: bottomRoot.fpv_mode ? Design.Typography.caption : Design.Typography.label
                            font.bold: true
                        }

                        Item {
                            Layout.fillWidth: true
                        }

                        Rectangle {
                            radius: Design.Metrics.radiusSmall
                            color: (bottomRoot.status_value("rally_placing", false) || bottomRoot.status_value("rally_in_progress", false) || bottomRoot.status_value("rally_has_flag", false)) ? Design.Theme.selection : Design.Theme.panelIron
                            implicitWidth: rallyStateText.implicitWidth + 16
                            implicitHeight: rallyStateText.implicitHeight + 6

                            Text {
                                id: rallyStateText

                                anchors.centerIn: parent
                                text: bottomRoot.rally_label()
                                color: Theme.textMain
                                font.pixelSize: Design.Typography.caption
                                font.bold: true
                            }
                        }
                    }

                    Design.IronProgressBar {
                        Layout.fillWidth: true
                        Layout.preferredHeight: bottomRoot.fpv_mode ? 5 : 10
                        value: bottomRoot.rally_progress()
                        fillColor: (bottomRoot.status_value("rally_in_progress", false) || bottomRoot.status_value("rally_has_flag", false)) ? Theme.accent : Design.Theme.borderStrong
                    }

                    Text {
                        Layout.fillWidth: true
                        visible: !bottomRoot.fpv_mode
                        text: bottomRoot.rally_description()
                        color: Theme.textSubLite
                        wrapMode: Text.WordWrap
                        font.pixelSize: Design.Typography.caption
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        columnSpacing: 6
                        rowSpacing: 4

                        columns: bottomRoot.fpv_mode ? 2 : 1

                        Button {
                            id: rallyButton

                            readonly property bool allowed: bottomRoot.status_value("has_commander", false) && !bottomRoot.status_value("rally_in_progress", false)

                            Layout.fillWidth: true
                            Layout.preferredHeight: bottomRoot.fpv_mode ? 34 : 42
                            text: bottomRoot.rally_button_text()
                            focusPolicy: Qt.NoFocus
                            onClicked: {
                                if (typeof game === 'undefined')
                                    return;
                                if (!allowed) {
                                    Design.UiSound.warning();
                                    return;
                                }
                                Design.UiSound.activate();
                                if (bottomRoot.status_value("rally_placing", false)) {
                                    if (game.commander.cancel_flag_rally)
                                        game.commander.cancel_flag_rally();
                                } else if (game.commander.trigger_rally) {
                                    game.commander.trigger_rally();
                                }
                            }

                            background: Rectangle {
                                color: "transparent"

                                Design.IronPlate {
                                    anchors.fill: parent
                                    fill: rallyButton.allowed ? (rallyButton.hovered ? Qt.lighter(Design.Theme.selection, 1.2) : Qt.darker(Design.Theme.selection, 1.25)) : Design.Theme.surfaceDisabled
                                    recessed: rallyButton.pressed
                                    chamfer: Design.Metrics.chamferSmall
                                }
                            }

                            contentItem: Text {
                                text: rallyButton.text
                                color: rallyButton.allowed ? Theme.textMain : Theme.textDim
                                font.pixelSize: bottomRoot.fpv_mode ? Design.Typography.caption : Design.Typography.label
                                font.bold: true
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                        }

                        Button {
                            id: auraButton

                            readonly property bool allowed: bottomRoot.status_value("has_commander", false) && bottomRoot.status_value("aura_ready", false)

                            Layout.fillWidth: true
                            Layout.preferredHeight: bottomRoot.fpv_mode ? 34 : 42
                            text: bottomRoot.status_value("aura_active", false) ? qsTr("Command Aura Active · %1s").arg(Number(bottomRoot.status_value("aura_remaining", 0)).toFixed(1)) : (bottomRoot.status_value("aura_ready", false) ? qsTr("Activate Command Aura [%1]").arg(bottomRoot.key_for("commander.ability_aura")) : qsTr("Command Aura · %1s cooldown").arg(Number(bottomRoot.status_value("aura_cooldown_remaining", 0)).toFixed(1)))
                            focusPolicy: Qt.NoFocus
                            ToolTip.visible: hovered
                            ToolTip.text: auraButton.allowed ? qsTr("Temporarily empower nearby troops. Every affected soldier receives a visible glow.") : qsTr("The aura is not ready yet.")
                            onClicked: {
                                if (typeof game === 'undefined' || !game.commander.trigger_aura)
                                    return;
                                if (!auraButton.allowed) {
                                    Design.UiSound.warning();
                                    return;
                                }
                                Design.UiSound.activate();
                                game.commander.trigger_aura();
                            }

                            background: Rectangle {
                                color: "transparent"

                                Design.IronPlate {
                                    anchors.fill: parent
                                    fill: bottomRoot.status_value("aura_active", false) ? Design.Theme.panelLeather : auraButton.allowed ? (auraButton.hovered ? Qt.lighter(Design.Theme.panelIron, 1.35) : Qt.lighter(Design.Theme.panelIron, 1.16)) : Design.Theme.surfaceDisabled
                                    recessed: auraButton.pressed || bottomRoot.status_value("aura_active", false)
                                    chamfer: Design.Metrics.chamferSmall
                                    edge: bottomRoot.status_value("aura_active", false) ? Qt.alpha(Design.Theme.accent, 0.5) : "transparent"
                                    edgeWidth: bottomRoot.status_value("aura_active", false) ? 1 : 0
                                }
                            }

                            contentItem: Text {
                                text: auraButton.text
                                color: auraButton.allowed || bottomRoot.status_value("aura_active", false) ? Theme.textMain : Theme.textDim
                                font.pixelSize: bottomRoot.fpv_mode ? Design.Typography.caption : Design.Typography.label
                                font.bold: true
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                    }

                    RowLayout {
                        spacing: 6
                        visible: bottomRoot.status_value("has_commander", false) && !bottomRoot.fpv_mode

                        Text {
                            text: qsTr("Combo")
                            color: Design.Theme.borderStrong
                            font.pixelSize: Design.Typography.caption
                        }

                        Repeater {
                            model: 4
                            Item {
                                width: 18
                                height: 18

                                property bool lit: index < bottomRoot.status_value("combo_step", 0)
                                property bool is_finisher: index === 3

                                Rectangle {
                                    id: combo_dot
                                    anchors.centerIn: parent
                                    width: 14
                                    height: 14
                                    radius: 7
                                    color: parent.lit ? (parent.is_finisher ? Design.Theme.warning : Theme.accent) : Design.Theme.panelIron
                                    border.color: parent.lit ? (parent.is_finisher ? Design.Theme.focus : Theme.accent) : Design.Theme.borderStrong
                                    border.width: parent.lit ? 2 : 1

                                    Behavior on color  {
                                        ColorAnimation {
                                            duration: 120
                                        }
                                    }

                                    property real pop_scale: 1.0
                                    transform: Scale {
                                        origin.x: combo_dot.width / 2
                                        origin.y: combo_dot.height / 2
                                        xScale: combo_dot.pop_scale
                                        yScale: combo_dot.pop_scale
                                    }

                                    onColorChanged: {
                                        if (parent.lit) {
                                            pop_scale = 1.55;
                                            pop_anim.restart();
                                        }
                                    }

                                    NumberAnimation {
                                        id: pop_anim
                                        target: combo_dot
                                        property: "pop_scale"
                                        from: 1.55
                                        to: 1.0
                                        duration: 220
                                        easing.type: Easing.OutBack
                                    }
                                }
                            }
                        }
                    }

                    Repeater {
                        model: bottomRoot.combat_abilities()

                        delegate: ColumnLayout {
                            Layout.fillWidth: true
                            visible: bottomRoot.status_value("has_commander", false) && !bottomRoot.fpv_mode
                            spacing: 4

                            Text {
                                text: qsTr("%1 [%2]").arg(modelData["title"]).arg(modelData["key"])
                                color: bottomRoot.status_value(modelData["readyKey"], true) ? Design.Theme.borderStrong : Design.Theme.borderSubtle
                                font.pixelSize: Design.Typography.caption
                                font.bold: true
                            }

                            Design.IronProgressBar {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 8
                                value: bottomRoot.cooldown_progress(modelData["cooldownKey"], modelData["remainingKey"])
                                fillColor: bottomRoot.status_value(modelData["readyKey"], true) ? Theme.accent : Design.Theme.borderStrong
                            }

                            Text {
                                Layout.fillWidth: true
                                text: modelData["description"]
                                color: Theme.textSubLite
                                wrapMode: Text.WordWrap
                                font.pixelSize: Design.Typography.caption
                            }
                        }
                    }
                }
            }
        }
    }

    Rectangle {
        Layout.fillWidth: true
        Layout.preferredWidth: Math.max(280, bottomRoot.width * 0.26)
        Layout.fillHeight: true
        visible: !bottomRoot.fpv_mode
        color: "transparent"

        Design.IronPlate {
            anchors.fill: parent
            fill: Design.Theme.panelIron
            fillOpacity: bottomRoot.fpv_mode ? 0.65 : 0.97
            chamfer: Design.Metrics.chamferMedium
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 8
            spacing: bottomRoot.fpv_mode ? 2 : 4

            Text {
                text: qsTr("COMBAT CONTROLS")
                color: Design.Theme.borderStrong
                font.pixelSize: Design.Typography.caption
                font.bold: true
            }

            Grid {
                Layout.fillWidth: true
                columns: bottomRoot.fpv_mode ? 2 : 1
                columnSpacing: 14
                rowSpacing: bottomRoot.fpv_mode ? 1 : 4

                Repeater {
                    model: bottomRoot.fpv_mode ? [qsTr("[%1] Strike  [%2] Guard").arg(bottomRoot.key_for("commander.primary_action")).arg(bottomRoot.key_for("commander.secondary_action")), qsTr("[%1] Dodge  [%2] Jump").arg(bottomRoot.key_for("commander.dodge")).arg(bottomRoot.key_for("commander.jump")), qsTr("[%1] Move  [%2] Sprint").arg(bottomRoot.move_keys()).arg(bottomRoot.key_for("commander.sprint")), qsTr("[%1] Lock On  [%2] Aura  [%3] Camera").arg(bottomRoot.key_for("commander.cycle_lock_on")).arg(bottomRoot.key_for("commander.ability_aura")).arg(bottomRoot.key_for("commander.toggle_camera_mode")), qsTr("[%1] Rally Orders  [%2] Tactical View").arg(bottomRoot.key_for("commander.rally")).arg(bottomRoot.key_for("global.toggle_control_mode")), qsTr("[%1] Bash  [%2] Rush  [%3] Second Wind").arg(bottomRoot.key_for("commander.special_action")).arg(bottomRoot.key_for("commander.ability_vanguard_rush")).arg(bottomRoot.key_for("commander.ability_second_wind"))] : [qsTr("[%1] Strike  [%2] Guard").arg(bottomRoot.key_for("commander.primary_action")).arg(bottomRoot.key_for("commander.secondary_action")), qsTr("[%1] Move  [%2] Sprint").arg(bottomRoot.move_keys()).arg(bottomRoot.key_for("commander.sprint")), qsTr("[%1] Dodge  [%2] Jump  [%3] Ride").arg(bottomRoot.key_for("commander.dodge")).arg(bottomRoot.key_for("commander.jump")).arg(bottomRoot.key_for("commander.ride")), qsTr("[%1] Lock On  [%2] Rush  [%3] Second Wind  [%4] Aura  [%5] Bash").arg(bottomRoot.key_for("commander.cycle_lock_on")).arg(bottomRoot.key_for("commander.ability_vanguard_rush")).arg(bottomRoot.key_for("commander.ability_second_wind")).arg(bottomRoot.key_for("commander.ability_aura")).arg(bottomRoot.key_for("commander.special_action")), qsTr("[%1] Place Flag  [%2] Camera  [%3] Tactical View").arg(bottomRoot.key_for("rts.commander_rally")).arg(bottomRoot.key_for("commander.toggle_camera_mode")).arg(bottomRoot.key_for("global.toggle_control_mode"))]

                    delegate: Text {
                        text: modelData
                        color: Theme.textMain
                        font.pixelSize: bottomRoot.fpv_mode ? Design.Typography.caption : Design.Typography.label
                        elide: Text.ElideRight
                    }
                }
            }

            Item {
                Layout.fillHeight: true
            }

            Text {
                Layout.fillWidth: true
                text: !bottomRoot.status_value("alive", false) ? qsTr("Commander unavailable") : (bottomRoot.status_value("rally_in_progress", false) ? qsTr("The commander moves automatically until the flag is planted.") : (bottomRoot.fpv_mode ? qsTr("Combat HUD synced for close-quarters command") : qsTr("First-person command engaged")))
                color: Theme.textSubLite
                font.pixelSize: bottomRoot.fpv_mode ? Design.Typography.caption : Design.Typography.label
                wrapMode: Text.WordWrap
                maximumLineCount: 1
                elide: Text.ElideRight
            }
        }
    }
}
