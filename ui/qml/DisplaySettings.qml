import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.3
import QtQuick.Window 2.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0

ColumnLayout {
    id: root

    required property int label_column

    function window_mode_label(mode) {
        switch (mode) {
        case "borderless":
            return qsTranslate("SettingsPanel", "Borderless");
        case "windowed":
            return qsTranslate("SettingsPanel", "Windowed");
        default:
            return qsTranslate("SettingsPanel", "Fullscreen");
        }
    }

    function frame_rate_label(fps) {
        var n = Number(fps);
        if (!n || n <= 0)
            return qsTranslate("SettingsPanel", "Unlimited");
        return qsTranslate("SettingsPanel", "%1 FPS").arg(n);
    }

    readonly property var host_window: Window.window
    readonly property string current_window_mode: {
        var win = root.host_window;
        if (!win)
            return UiPreferences.displayWindowMode;
        var coversScreen = !win.screen || (win.width >= win.screen.width && win.height >= win.screen.height);
        if (win.visibility === Window.FullScreen && coversScreen)
            return "fullscreen";
        if (UiPreferences.displayWindowMode === "borderless" && (win.visibility === Window.Maximized || coversScreen))
            return "borderless";
        return "windowed";
    }

    function apply_window_mode(mode) {
        UiPreferences.displayWindowMode = mode;
        var win = root.host_window;
        if (!win)
            return;
        win.flags = mode === "borderless" ? (Qt.Window | Qt.FramelessWindowHint) : Qt.Window;
        if (mode === "windowed")
            win.visibility = Window.Windowed;
        else if (mode === "borderless")
            win.visibility = Window.Maximized;
        else
            win.visibility = Window.FullScreen;
    }

    Layout.fillWidth: true
    spacing: Design.Metrics.space24

    ColumnLayout {
        Layout.fillWidth: true
        spacing: Theme.spacingMedium

        Design.IronSectionHeading {
            Layout.fillWidth: true
            text: qsTranslate("SettingsPanel", "Display Settings")
        }

        GridLayout {
            Layout.fillWidth: true
            columns: 2
            rowSpacing: Theme.spacingMedium
            columnSpacing: Theme.spacingMedium

            SettingsLabel {
                text: qsTranslate("SettingsPanel", "Window Mode:")
                Layout.preferredWidth: root.label_column
            }

            StyledComboBox {
                id: window_mode_combo_box

                Layout.fillWidth: true
                model: UiPreferences.displayWindowModes
                objectName: "windowModeComboBox"
                currentIndex: Math.max(0, UiPreferences.displayWindowModes.indexOf(root.current_window_mode))
                displayText: root.window_mode_label(currentText)
                onActivated: function (index) {
                    root.apply_window_mode(UiPreferences.displayWindowModes[index]);
                }
                delegate_text: function (data) {
                    return root.window_mode_label(data);
                }
            }

            SettingsLabel {
                text: qsTranslate("SettingsPanel", "Frame Rate Limit:")
                Layout.preferredWidth: root.label_column
            }

            StyledComboBox {
                id: frame_rate_limit_combo_box

                readonly property var fpsOptions: typeof graphics_settings !== 'undefined' ? graphics_settings.frame_rate_options : [0, 30, 60, 120, 144]

                Layout.fillWidth: true
                objectName: "frameRateLimitComboBox"
                model: fpsOptions
                currentIndex: Math.max(0, fpsOptions.indexOf(typeof graphics_settings !== 'undefined' ? graphics_settings.frame_rate_limit : 0))
                displayText: root.frame_rate_label(fpsOptions[Math.max(0, currentIndex)])
                onActivated: function (index) {
                    if (typeof graphics_settings !== 'undefined' && index >= 0 && index < fpsOptions.length)
                        graphics_settings.frame_rate_limit = Number(fpsOptions[index]);
                }
                delegate_text: function (data) {
                    return root.frame_rate_label(data);
                }
            }

            Design.IronCheckBox {
                Layout.columnSpan: 2
                text: qsTranslate("SettingsPanel", "VSync")
                description: qsTranslate("SettingsPanel", "Synchronises frames with your display to remove tearing. Toggling it takes effect the next time the game starts.")
                checked: UiPreferences.displayVsync
                onToggled: UiPreferences.displayVsync = checked
            }

            Design.IronCheckBox {
                Layout.columnSpan: 2
                text: qsTranslate("SettingsPanel", "Show FPS counter")
                description: qsTranslate("SettingsPanel", "Displays a small frame-rate readout during battle")
                checked: UiPreferences.showFps
                onToggled: UiPreferences.showFps = checked
            }
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: Theme.spacingMedium

        Design.IronSectionHeading {
            Layout.fillWidth: true
            text: qsTranslate("SettingsPanel", "Graphics Settings")
        }

        GridLayout {
            Layout.fillWidth: true
            columns: 2
            rowSpacing: Theme.spacingMedium
            columnSpacing: Theme.spacingMedium

            SettingsLabel {
                text: qsTranslate("SettingsPanel", "Graphics Quality:")
                Layout.preferredWidth: root.label_column
            }

            StyledComboBox {
                id: graphics_quality_combo_box

                Layout.fillWidth: true
                model: typeof graphics_settings !== 'undefined' ? graphics_settings.quality_options : ["Low", "Medium", "High", "Ultra"]
                currentIndex: typeof graphics_settings !== 'undefined' ? graphics_settings.quality_level : 3
                onActivated: function (index) {
                    if (typeof graphics_settings !== 'undefined')
                        graphics_settings.quality_level = index;
                }
            }

            Label {
                text: typeof graphics_settings !== 'undefined' ? graphics_settings.quality_description : ""
                color: Design.Theme.textSecondary
                font.pixelSize: Design.Typography.body
                opacity: 0.7
                wrapMode: Text.WordWrap
                Layout.columnSpan: 2
                Layout.fillWidth: true
            }

            SettingsLabel {
                text: qsTranslate("SettingsPanel", "Render Scale:")
                Layout.preferredWidth: root.label_column
            }

            SettingsSlider {
                sliderName: "renderScaleSlider"
                from: 0.50
                to: 1.00
                value: typeof graphics_settings !== 'undefined' ? graphics_settings.render_scale : 1.0
                onMoved: {
                    if (typeof graphics_settings !== 'undefined')
                        graphics_settings.render_scale = value;
                }
            }

            SettingsLabel {
                text: qsTranslate("SettingsPanel", "Shadows:")
                Layout.preferredWidth: root.label_column
            }

            StyledComboBox {
                id: shadows_tier_combo_box

                objectName: "shadowsTierComboBox"
                Layout.fillWidth: true
                model: typeof graphics_settings !== 'undefined' ? graphics_settings.shadow_options : [qsTranslate("SettingsPanel", "Off"), qsTranslate("SettingsPanel", "Medium"), qsTranslate("SettingsPanel", "High")]
                currentIndex: typeof graphics_settings !== 'undefined' ? graphics_settings.shadows_tier : 2
                onActivated: function (index) {
                    if (typeof graphics_settings !== 'undefined')
                        graphics_settings.shadows_tier = index;
                }
            }

            SettingsLabel {
                text: qsTranslate("SettingsPanel", "Grass & Foliage Density:")
                Layout.preferredWidth: root.label_column
            }

            SettingsSlider {
                sliderName: "grassDensitySlider"
                from: 0.25
                to: 1.00
                value: typeof graphics_settings !== 'undefined' ? graphics_settings.grass_density : 1.0
                onMoved: {
                    if (typeof graphics_settings !== 'undefined')
                        graphics_settings.grass_density = value;
                }
            }

            Design.IronCheckBox {
                objectName: "postProcessCheckBox"
                Layout.columnSpan: 2
                text: qsTranslate("SettingsPanel", "Post-processing")
                description: qsTranslate("SettingsPanel", "Enables bloom, ambient occlusion, sun shafts, and anti-aliasing")
                checked: typeof graphics_settings !== 'undefined' ? graphics_settings.post_process_enabled : true
                onToggled: {
                    if (typeof graphics_settings !== 'undefined')
                        graphics_settings.post_process_enabled = checked;
                }
            }

            RowLayout {
                Layout.columnSpan: 2
                Layout.fillWidth: true
                visible: typeof graphics_settings !== 'undefined' && graphics_settings.has_custom_overrides

                Label {
                    Layout.fillWidth: true
                    text: qsTranslate("SettingsPanel", "Custom graphics overrides active")
                    color: Design.Theme.accent
                    font.pixelSize: Design.Typography.caption
                }

                Design.IronButton {
                    text: qsTranslate("SettingsPanel", "Reset to Preset")
                    tone: "secondary"
                    implicitHeight: Design.Metrics.toolControlHeight
                    onClicked: {
                        if (typeof graphics_settings !== 'undefined')
                            graphics_settings.reset_overrides_to_preset();
                    }
                }
            }
        }
    }
}
