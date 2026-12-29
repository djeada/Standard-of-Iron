import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.3
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0

ColumnLayout {
    id: root

    required property int label_column

    readonly property var hints: ({
            "camera_legend": {
                "title": qsTranslate("SettingsPanel", "Camera legend"),
                "description": qsTranslate("SettingsPanel", "Lists the camera controls the first time a mission starts")
            },
            "economy_coach": {
                "title": qsTranslate("SettingsPanel", "Economy prompts"),
                "description": qsTranslate("SettingsPanel", "Walks through the opening economy steps of a mission")
            },
            "formation_readout": {
                "title": qsTranslate("SettingsPanel", "Formation readout"),
                "description": qsTranslate("SettingsPanel", "Shows cohesion and phase after you send several units somewhere together, until the selection changes")
            }
        })

    function color_vision_label(mode) {
        switch (mode) {
        case "protanopia":
            return qsTranslate("SettingsPanel", "Protanopia (red-blind)");
        case "deuteranopia":
            return qsTranslate("SettingsPanel", "Deuteranopia (green-blind)");
        case "tritanopia":
            return qsTranslate("SettingsPanel", "Tritanopia (blue-blind)");
        default:
            return qsTranslate("SettingsPanel", "Standard");
        }
    }

    function damage_number_label(mode) {
        switch (mode) {
        case "off":
            return qsTranslate("SettingsPanel", "Off");
        case "important":
            return qsTranslate("SettingsPanel", "Important only");
        default:
            return qsTranslate("SettingsPanel", "All hits");
        }
    }

    function commander_chatter_label(mode) {
        switch (mode) {
        case "off":
            return qsTranslate("SettingsPanel", "Off");
        case "fewer":
            return qsTranslate("SettingsPanel", "Fewer");
        default:
            return qsTranslate("SettingsPanel", "All");
        }
    }

    Layout.fillWidth: true
    spacing: Theme.spacingMedium

    Design.IronSectionHeading {
        Layout.fillWidth: true
        text: qsTranslate("SettingsPanel", "Accessibility")
    }

    GridLayout {
        Layout.fillWidth: true
        columns: 2
        rowSpacing: Theme.spacingMedium
        columnSpacing: Theme.spacingMedium

        SettingsLabel {
            text: qsTranslate("SettingsPanel", "Interface Scale:")
            Layout.preferredWidth: root.label_column
        }

        SettingsSlider {
            from: UiPreferences.minUiScale
            to: UiPreferences.maxUiScale
            value: UiPreferences.uiScale
            onMoved: UiPreferences.uiScale = value
        }

        SettingsLabel {
            text: qsTranslate("SettingsPanel", "Colour Vision:")
            Layout.preferredWidth: root.label_column
        }

        StyledComboBox {
            id: color_vision_combo_box

            Layout.fillWidth: true
            model: UiPreferences.colorVisionModes
            currentIndex: Math.max(0, UiPreferences.colorVisionModes.indexOf(UiPreferences.colorVisionMode))
            displayText: root.color_vision_label(currentText)
            onActivated: function (index) {
                UiPreferences.colorVisionMode = UiPreferences.colorVisionModes[index];
            }
            delegate_text: function (data) {
                return root.color_vision_label(data);
            }
        }

        Design.IronCheckBox {
            Layout.columnSpan: 2
            text: qsTranslate("SettingsPanel", "Reduce motion")
            description: qsTranslate("SettingsPanel", "Removes transitions and idle animations across every screen")
            checked: UiPreferences.reducedMotion
            onToggled: UiPreferences.reducedMotion = checked
        }

        Design.IronCheckBox {
            Layout.columnSpan: 2
            text: qsTranslate("SettingsPanel", "High contrast")
            description: qsTranslate("SettingsPanel", "Raises panel and text contrast for low vision")
            checked: UiPreferences.highContrast
            onToggled: UiPreferences.highContrast = checked
        }

        Design.IronCheckBox {
            Layout.columnSpan: 2
            text: qsTranslate("SettingsPanel", "Always show keyboard focus")
            description: qsTranslate("SettingsPanel", "Keeps the focus outline visible even after clicking")
            checked: UiPreferences.alwaysShowFocus
            onToggled: UiPreferences.alwaysShowFocus = checked
        }

        Design.IronCheckBox {
            Layout.columnSpan: 2
            text: qsTranslate("SettingsPanel", "Team ring patterns")
            description: UiPreferences.colorVisionMode !== "none" ? qsTranslate("SettingsPanel", "On automatically while a colour vision mode is selected") : qsTranslate("SettingsPanel", "Marks each side with its own selection ring shape as well as its colour")
            checked: UiPreferences.effectiveTeamPatterns
            blocked: UiPreferences.colorVisionMode !== "none"
            onToggled: UiPreferences.teamPatterns = checked
        }

        Design.IronCheckBox {
            Layout.columnSpan: 2
            text: qsTranslate("SettingsPanel", "Unit banners")
            description: qsTranslate("SettingsPanel", "Show troop symbols in army view. At a distance, friendly and enemy troops also have different marker shapes.")
            checked: UiPreferences.unitBanners
            onToggled: UiPreferences.unitBanners = checked
        }

        SettingsLabel {
            text: qsTranslate("SettingsPanel", "Damage numbers:")
            Layout.preferredWidth: root.label_column
        }

        StyledComboBox {
            id: damage_number_combo_box

            Layout.fillWidth: true
            model: UiPreferences.damageNumberModes
            currentIndex: Math.max(0, UiPreferences.damageNumberModes.indexOf(UiPreferences.damageNumberMode))
            displayText: root.damage_number_label(currentText)
            onActivated: function (index) {
                UiPreferences.damageNumberMode = UiPreferences.damageNumberModes[index];
            }
            delegate_text: function (data) {
                return root.damage_number_label(data);
            }
        }

        Label {
            Layout.columnSpan: 2
            text: qsTranslate("SettingsPanel", "Numbers are a readout, not the feedback. Combat stays readable from motion, sound and hit reactions with them off.")
            color: Design.Theme.inkMuted
            font.pixelSize: Design.Typography.caption
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        SettingsLabel {
            text: qsTranslate("SettingsPanel", "Commander chatter:")
            Layout.preferredWidth: root.label_column
        }

        StyledComboBox {
            id: commander_chatter_combo_box

            Layout.fillWidth: true
            model: UiPreferences.commanderChatterModes
            currentIndex: Math.max(0, UiPreferences.commanderChatterModes.indexOf(UiPreferences.commanderChatter))
            displayText: root.commander_chatter_label(currentText)
            onActivated: function (index) {
                UiPreferences.commanderChatter = UiPreferences.commanderChatterModes[index];
            }
            delegate_text: function (data) {
                return root.commander_chatter_label(data);
            }
        }

        Label {
            Layout.columnSpan: 2
            text: qsTranslate("SettingsPanel", "How often commanders comment on the fight unprompted. Introductions, replies to you and the outcome are always shown.")
            color: Design.Theme.inkMuted
            font.pixelSize: Design.Typography.caption
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        Design.IronCheckBox {
            Layout.columnSpan: 2
            text: qsTranslate("SettingsPanel", "Economy numbers")
            description: qsTranslate("SettingsPanel", "Floats resource, trade and reserve changes over the building they happened at")
            checked: UiPreferences.economyNumbers
            onToggled: UiPreferences.economyNumbers = checked
        }

        Label {
            Layout.columnSpan: 2
            text: qsTranslate("SettingsPanel", "Prompts and readouts:")
            color: Design.Theme.ink
            font.pixelSize: Design.Typography.bodyLarge
            font.bold: true
        }

        Repeater {
            model: UiHints.catalog

            delegate: Design.IronCheckBox {
                required property var modelData

                Layout.columnSpan: 2
                readonly property var hint: root.hints[modelData.id]
                text: hint ? hint.title : modelData.id
                description: hint ? hint.description : ""
                checked: modelData.enabled
                onToggled: UiHints.set_enabled(modelData.id, checked)
            }
        }

        SettingsLabel {
            text: qsTranslate("SettingsPanel", "Screen effects:")
            Layout.preferredWidth: root.label_column
        }

        SettingsSlider {
            from: 0
            to: 1
            value: UiPreferences.screenEffectIntensity
            onMoved: UiPreferences.screenEffectIntensity = value
            readout: value <= 0 ? qsTranslate("SettingsPanel", "Off") : percentage
        }

        SettingsLabel {
            text: qsTranslate("SettingsPanel", "Camera motion:")
            Layout.preferredWidth: root.label_column
        }

        SettingsSlider {
            from: 0
            to: 1
            value: UiPreferences.cameraMotionScale
            onMoved: UiPreferences.cameraMotionScale = value
            readout: value <= 0 ? qsTranslate("SettingsPanel", "Off") : percentage
        }

        Label {
            text: qsTranslate("SettingsPanel", "Reduces head bob and sway while leading the commander. It never limits camera movement you ask for.")
            color: Design.Theme.inkMuted
            font.pixelSize: Design.Typography.body
            opacity: 0.7
            wrapMode: Text.WordWrap
            Layout.columnSpan: 2
            Layout.fillWidth: true
        }

        Label {
            text: qsTranslate("SettingsPanel", "These settings apply to the campaign, skirmish and editor tools alike.")
            color: Design.Theme.inkMuted
            font.pixelSize: Design.Typography.body
            opacity: 0.7
            wrapMode: Text.WordWrap
            Layout.columnSpan: 2
            Layout.fillWidth: true
        }
    }
}
