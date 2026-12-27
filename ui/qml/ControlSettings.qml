import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.3
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0

ColumnLayout {
    id: root

    required property int label_column

    property int controls_subpage: 0

    Layout.fillWidth: true
    spacing: Theme.spacingMedium

    Design.IronSectionHeading {
        Layout.fillWidth: true
        text: qsTranslate("SettingsPanel", "Controls")
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.spacingSmall

        Repeater {
            model: [{
                    "id": 0,
                    "label": qsTranslate("SettingsPanel", "All Controls")
                }, {
                    "id": 1,
                    "label": qsTranslate("SettingsPanel", "Camera & Mouse")
                }, {
                    "id": 2,
                    "label": qsTranslate("SettingsPanel", "Key Bindings")
                }]

            delegate: Design.IronButton {
                required property var modelData

                text: modelData.label
                tone: root.controls_subpage === modelData.id ? "primary" : "secondary"
                implicitHeight: Design.Metrics.toolControlHeight
                onClicked: root.controls_subpage = modelData.id
            }
        }

        Item {
            Layout.fillWidth: true
        }
    }

    GridLayout {
        Layout.fillWidth: true
        visible: root.controls_subpage !== 2
        columns: 2
        rowSpacing: Theme.spacingMedium
        columnSpacing: Theme.spacingMedium

        Design.IronCheckBox {
            Layout.columnSpan: 2
            text: qsTranslate("SettingsPanel", "Edge scrolling")
            description: qsTranslate("SettingsPanel", "Pans the camera when the cursor reaches the edge of the screen. Keyboard panning, right-drag and the minimap keep working either way.")
            checked: UiPreferences.edgeScrollEnabled
            onToggled: UiPreferences.edgeScrollEnabled = checked
        }

        SettingsLabel {
            text: qsTranslate("SettingsPanel", "Edge scroll strength:")
            enabled: UiPreferences.edgeScrollEnabled
            Layout.preferredWidth: root.label_column
        }

        SettingsSlider {
            id: edge_scroll_slider

            blocked: !UiPreferences.edgeScrollEnabled
            from: UiPreferences.minEdgeScrollSensitivity
            to: UiPreferences.maxEdgeScrollSensitivity
            value: UiPreferences.edgeScrollSensitivity
            onMoved: UiPreferences.edgeScrollSensitivity = value
        }

        Label {
            Layout.columnSpan: 2
            Layout.fillWidth: true
            text: qsTranslate("SettingsPanel", "Sets both how far in from the edge the band reaches and how fast the camera moves inside it. At this setting the band is %1 px along the sides and %2 px along the top and bottom, measured at your interface scale.").arg(Math.round(EdgeScroll.horizontalZone(edge_scroll_slider.value, UiPreferences.uiScale))).arg(Math.round(EdgeScroll.verticalZone(edge_scroll_slider.value, UiPreferences.uiScale)))
            color: Design.Theme.textSecondary
            font.pixelSize: Design.Typography.label
            wrapMode: Text.WordWrap
            enabled: UiPreferences.edgeScrollEnabled
        }

        Label {
            objectName: "cameraSpeedGroupHeading"
            Layout.columnSpan: 2
            Layout.fillWidth: true
            Layout.topMargin: Theme.spacingSmall
            text: qsTranslate("SettingsPanel", "Camera speeds")
            color: Design.Theme.textPrimary
            font.pixelSize: Design.Typography.bodyLarge
            font.bold: true
        }

        Label {
            objectName: "cameraSpeedGroupDescription"
            text: qsTranslate("SettingsPanel", "The three speeds below scale keyboard panning, zooming and rotation. Mouse drag and minimap movement stay unchanged.")
            color: Design.Theme.textSecondary
            font.pixelSize: Design.Typography.label
            wrapMode: Text.WordWrap
            Layout.columnSpan: 2
            Layout.fillWidth: true
        }

        SettingsLabel {
            text: qsTranslate("SettingsPanel", "Camera pan speed:")
            Layout.preferredWidth: root.label_column
        }

        SettingsSlider {
            from: UiPreferences.minCameraSpeedScale
            to: UiPreferences.maxCameraSpeedScale
            value: UiPreferences.cameraPanSpeed
            onMoved: UiPreferences.cameraPanSpeed = value
        }

        SettingsLabel {
            text: qsTranslate("SettingsPanel", "Camera zoom speed:")
            Layout.preferredWidth: root.label_column
        }

        SettingsSlider {
            from: UiPreferences.minCameraSpeedScale
            to: UiPreferences.maxCameraSpeedScale
            value: UiPreferences.cameraZoomSpeed
            onMoved: UiPreferences.cameraZoomSpeed = value
        }

        SettingsLabel {
            text: qsTranslate("SettingsPanel", "Camera rotation speed:")
            Layout.preferredWidth: root.label_column
        }

        SettingsSlider {
            from: UiPreferences.minCameraSpeedScale
            to: UiPreferences.maxCameraSpeedScale
            value: UiPreferences.cameraRotationSpeed
            onMoved: UiPreferences.cameraRotationSpeed = value
        }

        Label {
            objectName: "commanderViewGroupHeading"
            Layout.columnSpan: 2
            Layout.fillWidth: true
            Layout.topMargin: Theme.spacingSmall
            text: qsTranslate("SettingsPanel", "Leading the commander")
            color: Design.Theme.textPrimary
            font.pixelSize: Design.Typography.bodyLarge
            font.bold: true
        }

        Label {
            text: qsTranslate("SettingsPanel", "Mouse look and camera while you fight as the commander yourself.")
            color: Design.Theme.textSecondary
            font.pixelSize: Design.Typography.label
            wrapMode: Text.WordWrap
            Layout.columnSpan: 2
            Layout.fillWidth: true
        }

        SettingsLabel {
            text: qsTranslate("SettingsPanel", "Look speed, sideways:")
            Layout.preferredWidth: root.label_column
        }

        SettingsSlider {
            sliderName: "commander_look_x_slider"
            from: UiPreferences.minCommanderLookSensitivity
            to: UiPreferences.maxCommanderLookSensitivity
            value: UiPreferences.commanderLookSensitivityX
            onMoved: UiPreferences.commanderLookSensitivityX = value
        }

        SettingsLabel {
            text: qsTranslate("SettingsPanel", "Look speed, up and down:")
            Layout.preferredWidth: root.label_column
        }

        SettingsSlider {
            sliderName: "commander_look_y_slider"
            from: UiPreferences.minCommanderLookSensitivity
            to: UiPreferences.maxCommanderLookSensitivity
            value: UiPreferences.commanderLookSensitivityY
            onMoved: UiPreferences.commanderLookSensitivityY = value
        }

        Design.IronCheckBox {
            objectName: "commanderInvertLookCheck"
            Layout.columnSpan: 2
            text: qsTranslate("SettingsPanel", "Invert vertical look")
            description: qsTranslate("SettingsPanel", "Pushing the mouse away from you tilts the view down, as on a flight stick.")
            checked: UiPreferences.commanderInvertLookY
            onToggled: UiPreferences.commanderInvertLookY = checked
        }

        SettingsLabel {
            text: qsTranslate("SettingsPanel", "Field of view:")
            Layout.preferredWidth: root.label_column
        }

        SettingsSlider {
            sliderName: "commander_fov_slider"
            from: UiPreferences.minCommanderFieldOfViewScale
            to: UiPreferences.maxCommanderFieldOfViewScale
            value: UiPreferences.commanderFieldOfViewScale
            onMoved: UiPreferences.commanderFieldOfViewScale = value
            readout: qsTranslate("SettingsPanel", "%1° (%2)").arg(Math.round(68 * value)).arg(percentage)
            valueWidth: Math.round(Design.A11y.scaled(72) * 1.45)
        }

        SettingsLabel {
            text: qsTranslate("SettingsPanel", "Camera distance:")
            Layout.preferredWidth: root.label_column
        }

        SettingsSlider {
            sliderName: "commander_distance_slider"
            from: UiPreferences.minCommanderCameraDistance
            to: UiPreferences.maxCommanderCameraDistance
            value: UiPreferences.commanderCameraDistance
            onMoved: UiPreferences.commanderCameraDistance = value
        }

        Label {
            text: qsTranslate("SettingsPanel", "How far the camera stands behind the commander. The mouse wheel changes it while you play.")
            color: Design.Theme.textSecondary
            font.pixelSize: Design.Typography.label
            wrapMode: Text.WordWrap
            Layout.columnSpan: 2
            Layout.fillWidth: true
        }

        Design.IronCheckBox {
            objectName: "commanderGuardToggleCheck"
            Layout.columnSpan: 2
            text: qsTranslate("SettingsPanel", "Guard stays up until pressed again")
            description: qsTranslate("SettingsPanel", "Press the guard button once to raise the shield and once more to lower it, instead of holding it down.")
            checked: UiPreferences.commanderGuardIsToggle
            onToggled: UiPreferences.commanderGuardIsToggle = checked
        }
    }

    ControlsBindingList {
        Layout.fillWidth: true
        visible: root.controls_subpage !== 1
    }
}
