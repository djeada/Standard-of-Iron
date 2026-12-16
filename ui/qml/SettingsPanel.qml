import QtQml 2.15
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.3
import QtQuick.Window 2.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0
import "ui_audio.js" as UiAudio

Item {
    id: root

    signal cancelled
    property bool syncing_audio_sliders: false
    // True while a battle is running underneath: the panel then dims the field
    // instead of standing on the menu's camp.
    property bool over_battle: false
    property int current_page: 0
    property int controls_subpage: 0
    readonly property int rail_width: Math.round(Math.max(Design.A11y.scaled(150), Math.min(Design.A11y.scaled(236), container.width * 0.24)))
    readonly property int value_column: Design.A11y.scaled(72)
    readonly property int label_column: Math.round(Math.max(Design.A11y.scaled(150), Math.min(Design.A11y.scaled(220), container.width * 0.2)))
    readonly property var pages: [{
            "label": qsTr("Audio"),
            "caption": qsTr("Volumes and listening preset")
        }, {
            "label": qsTr("Display"),
            "caption": qsTr("Window, frame pacing and graphics quality")
        }, {
            "label": qsTr("Controls"),
            "caption": qsTr("Camera, commander view and key bindings")
        }, {
            "label": qsTr("Accessibility"),
            "caption": qsTr("Scale, colour vision, prompts and motion")
        }, {
            "label": qsTr("System & Saves"),
            "caption": qsTr("Autosaves, language, diagnostics and credits")
        }]

    function color_vision_label(mode) {
        switch (mode) {
        case "protanopia":
            return qsTr("Protanopia (red-blind)");
        case "deuteranopia":
            return qsTr("Deuteranopia (green-blind)");
        case "tritanopia":
            return qsTr("Tritanopia (blue-blind)");
        default:
            return qsTr("Standard");
        }
    }

    function hint_title(id) {
        switch (id) {
        case "camera_legend":
            return qsTr("Camera legend");
        case "economy_coach":
            return qsTr("Economy prompts");
        case "formation_readout":
            return qsTr("Formation readout");
        }
        return id;
    }

    function hint_description(id) {
        switch (id) {
        case "camera_legend":
            return qsTr("Lists the camera controls the first time a mission starts");
        case "economy_coach":
            return qsTr("Walks through the opening economy steps of a mission");
        case "formation_readout":
            return qsTr("Shows cohesion and phase after you send several units somewhere together, until the selection changes");
        }
        return "";
    }

    function damage_number_label(mode) {
        switch (mode) {
        case "off":
            return qsTr("Off");
        case "important":
            return qsTr("Important only");
        default:
            return qsTr("All hits");
        }
    }

    function commander_chatter_label(mode) {
        switch (mode) {
        case "off":
            return qsTr("Off");
        case "fewer":
            return qsTr("Fewer");
        default:
            return qsTr("All");
        }
    }

    function percent_text(value) {
        return Math.round(Number(value)) + "%";
    }

    function window_mode_label(mode) {
        switch (mode) {
        case "borderless":
            return qsTr("Borderless");
        case "windowed":
            return qsTr("Windowed");
        default:
            return qsTr("Fullscreen");
        }
    }

    function frame_rate_label(fps) {
        var n = Number(fps);
        if (!n || n <= 0)
            return qsTr("Unlimited");
        return qsTr("%1 FPS").arg(n);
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

    function show_page(index) {
        root.current_page = Math.max(0, Math.min(root.pages.length - 1, index));
        if (settings_scroll.contentItem)
            settings_scroll.contentItem.contentY = 0;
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

    function set_audio_slider_values() {
        listening_preset.currentIndex = game.audio_system.get_listening_preset();
        master_volume_slider.value = game.audio_system.get_master_volume() * 100;
        music_volume_slider.value = game.audio_system.get_music_volume() * 100;
        sfx_volume_slider.value = game.audio_system.get_sound_volume() * 100;
        voice_volume_slider.value = game.audio_system.get_voice_volume() * 100;
        ambience_volume_slider.value = game.audio_system.get_ambience_volume() * 100;
    }

    function set_audio_volume(volume_name, value) {
        if (syncing_audio_sliders || typeof game === 'undefined' || !game.audio_system)
            return;
        var normalized = Math.max(0, Math.min(1, value / 100));
        if (volume_name === "master")
            game.audio_system.set_master_volume(normalized);
        else if (volume_name === "music")
            game.audio_system.set_music_volume(normalized);
        else if (volume_name === "sfx")
            game.audio_system.set_sound_volume(normalized);
        else if (volume_name === "voice")
            game.audio_system.set_voice_volume(normalized);
        else if (volume_name === "ambience")
            game.audio_system.set_ambience_volume(normalized);
    }

    function sync_audio_sliders() {
        if (typeof game === 'undefined' || !game.audio_system)
            return;
        syncing_audio_sliders = true;
        set_audio_slider_values();
        syncing_audio_sliders = false;
    }

    anchors.fill: parent
    z: 25
    Keys.onPressed: function (event) {
        if (event.key === Qt.Key_Escape) {
            if (typeof game !== 'undefined')
                UiAudio.play_back(game.audio_system);
            root.cancelled();
            event.accepted = true;
        }
    }
    Component.onCompleted: {
        forceActiveFocus();
        sync_audio_sliders();
    }
    onVisibleChanged: {
        if (visible)
            sync_audio_sliders();
    }

    Design.IronScreenBackdrop {
        art: StyleGuide.backdrops[0]
        overBattle: root.over_battle
    }

    Design.IronScreenFrame {
        id: container

        width: Math.min(parent.width - Design.Metrics.space24 * 2, Design.A11y.scaled(1120))
        height: Math.min(parent.height - Design.Metrics.space24 * 2, Design.A11y.scaled(840))
        anchors.centerIn: parent
        accessibleName: qsTr("Settings")

        ColumnLayout {
            anchors.fill: parent
            spacing: Design.Metrics.space16

            Design.IronScreenHeader {
                Layout.fillWidth: true
                eyebrow: qsTr("COMMAND PREFERENCES · DISPLAY, AUDIO & CONTROLS")
                title: qsTr("Settings")
                compact: root.height < Design.A11y.scaled(620)

                StyledButton {
                    uiSound: "none"
                    text: qsTr("Close")
                    button_style: "secondary"
                    onClicked: root.cancelled()
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: Design.Metrics.space16

                ColumnLayout {
                    objectName: "settingsSectionNav"
                    Layout.preferredWidth: root.rail_width
                    Layout.maximumWidth: root.rail_width
                    Layout.fillHeight: true
                    spacing: Design.Metrics.space8

                    Repeater {
                        model: root.pages

                        delegate: Design.IronNavRow {
                            required property var modelData
                            required property int index

                            objectName: "settingsSectionTab" + index
                            Layout.fillWidth: true
                            numeral: Design.Numerals.roman(index + 1)
                            text: modelData.label
                            caption: root.rail_width >= Design.A11y.scaled(200) ? modelData.caption : ""
                            selected: root.current_page === index
                            onClicked: root.show_page(index)
                        }
                    }

                    Item {
                        Layout.fillHeight: true
                    }

                    Text {
                        objectName: "settingsVersionLabel"
                        Layout.fillWidth: true
                        text: qsTr("Version %1").arg(Qt.application.version)
                        color: Design.Theme.textDisabled
                        font.family: Design.Typography.family
                        font.pixelSize: Design.Typography.caption
                        elide: Text.ElideRight
                    }
                }

                Design.IronDivider {
                    vertical: true
                    Layout.fillHeight: true
                }

                ScrollView {
                    id: settings_scroll

                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    contentWidth: availableWidth
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                    Component.onCompleted: {
                        if (settings_scroll.contentItem && settings_scroll.contentItem.interactive !== undefined)
                            settings_scroll.contentItem.interactive = false;
                    }

                    ScrollBar.vertical: Design.IronScrollBar {
                        objectName: "settingsScrollBar"
                        parent: settings_scroll
                        x: settings_scroll.mirrored ? 0 : settings_scroll.width - width
                        y: settings_scroll.topPadding
                        height: settings_scroll.availableHeight
                    }

                    ColumnLayout {
                        width: settings_scroll.availableWidth - Design.Metrics.scrollBarThickness - Theme.spacingSmall
                        spacing: Design.Metrics.space24

                        ColumnLayout {
                            id: audio_section

                            Layout.fillWidth: true
                            visible: root.current_page === 0
                            spacing: Theme.spacingMedium

                            Design.IronSectionHeading {
                                Layout.fillWidth: true
                                text: qsTr("Audio Settings")
                            }

                            GridLayout {
                                Layout.fillWidth: true
                                columns: 2
                                rowSpacing: Theme.spacingMedium
                                columnSpacing: Theme.spacingMedium

                                Label {
                                    text: qsTr("Listening Preset:")
                                    color: Design.Theme.textPrimary
                                    font.pixelSize: Design.Typography.body
                                    Layout.preferredWidth: root.label_column
                                    wrapMode: Text.WordWrap
                                }

                                StyledComboBox {
                                    id: listening_preset

                                    Layout.fillWidth: true
                                    model: [qsTr("Headphones"), qsTr("Speakers"), qsTr("Night")]
                                    currentIndex: 1
                                    onActivated: {
                                        if (typeof game !== 'undefined' && game.audio_system)
                                            game.audio_system.set_listening_preset(currentIndex);
                                    }
                                }

                                Label {
                                    text: qsTr("Master Volume:")
                                    color: Design.Theme.textPrimary
                                    font.pixelSize: Design.Typography.body
                                    Layout.preferredWidth: root.label_column
                                    wrapMode: Text.WordWrap
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.spacingSmall

                                    Design.IronSlider {
                                        id: master_volume_slider

                                        Layout.fillWidth: true
                                        from: 0
                                        to: 100
                                        value: 100
                                        stepSize: 1
                                        onValueChanged: {
                                            root.set_audio_volume("master", value);
                                        }
                                        onPressedChanged: {
                                            if (!pressed && !root.syncing_audio_sliders && typeof game !== 'undefined')
                                                UiAudio.play_toggle(game.audio_system);
                                        }
                                    }

                                    Label {
                                        text: root.percent_text(master_volume_slider.value)
                                        color: Design.Theme.textPrimary
                                        font.family: Design.Typography.family
                                        font.pixelSize: Design.Typography.body
                                        horizontalAlignment: Text.AlignRight
                                        Layout.preferredWidth: root.value_column
                                    }
                                }

                                Label {
                                    text: qsTr("Music Volume:")
                                    color: Design.Theme.textPrimary
                                    font.pixelSize: Design.Typography.body
                                    Layout.preferredWidth: root.label_column
                                    wrapMode: Text.WordWrap
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.spacingSmall

                                    Design.IronSlider {
                                        id: music_volume_slider

                                        Layout.fillWidth: true
                                        from: 0
                                        to: 100
                                        value: 100
                                        stepSize: 1
                                        onValueChanged: {
                                            root.set_audio_volume("music", value);
                                        }
                                        onPressedChanged: {
                                            if (!pressed && !root.syncing_audio_sliders && typeof game !== 'undefined')
                                                UiAudio.play_toggle(game.audio_system);
                                        }
                                    }

                                    Label {
                                        text: root.percent_text(music_volume_slider.value)
                                        color: Design.Theme.textPrimary
                                        font.family: Design.Typography.family
                                        font.pixelSize: Design.Typography.body
                                        horizontalAlignment: Text.AlignRight
                                        Layout.preferredWidth: root.value_column
                                    }
                                }

                                Label {
                                    text: qsTr("SFX Volume:")
                                    color: Design.Theme.textPrimary
                                    font.pixelSize: Design.Typography.body
                                    Layout.preferredWidth: root.label_column
                                    wrapMode: Text.WordWrap
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.spacingSmall

                                    Design.IronSlider {
                                        id: sfx_volume_slider

                                        Layout.fillWidth: true
                                        from: 0
                                        to: 100
                                        value: 100
                                        stepSize: 1
                                        onValueChanged: {
                                            root.set_audio_volume("sfx", value);
                                        }
                                        onPressedChanged: {
                                            if (!pressed && !root.syncing_audio_sliders && typeof game !== 'undefined')
                                                UiAudio.play_toggle(game.audio_system);
                                        }
                                    }

                                    Label {
                                        text: root.percent_text(sfx_volume_slider.value)
                                        color: Design.Theme.textPrimary
                                        font.family: Design.Typography.family
                                        font.pixelSize: Design.Typography.body
                                        horizontalAlignment: Text.AlignRight
                                        Layout.preferredWidth: root.value_column
                                    }
                                }

                                Label {
                                    text: qsTr("Voice Volume:")
                                    color: Design.Theme.textPrimary
                                    font.pixelSize: Design.Typography.body
                                    Layout.preferredWidth: root.label_column
                                    wrapMode: Text.WordWrap
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.spacingSmall

                                    Design.IronSlider {
                                        id: voice_volume_slider

                                        Layout.fillWidth: true
                                        from: 0
                                        to: 100
                                        value: 100
                                        stepSize: 1
                                        onValueChanged: {
                                            root.set_audio_volume("voice", value);
                                        }
                                        onPressedChanged: {
                                            if (!pressed && !root.syncing_audio_sliders && typeof game !== 'undefined')
                                                UiAudio.play_toggle(game.audio_system);
                                        }
                                    }

                                    Label {
                                        text: root.percent_text(voice_volume_slider.value)
                                        color: Design.Theme.textPrimary
                                        font.family: Design.Typography.family
                                        font.pixelSize: Design.Typography.body
                                        horizontalAlignment: Text.AlignRight
                                        Layout.preferredWidth: root.value_column
                                    }
                                }

                                Label {
                                    text: qsTr("Ambience Volume:")
                                    color: Design.Theme.textPrimary
                                    font.pixelSize: Design.Typography.body
                                    Layout.preferredWidth: root.label_column
                                    wrapMode: Text.WordWrap
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.spacingSmall

                                    Design.IronSlider {
                                        id: ambience_volume_slider

                                        Layout.fillWidth: true
                                        from: 0
                                        to: 100
                                        value: 100
                                        stepSize: 1
                                        onValueChanged: {
                                            root.set_audio_volume("ambience", value);
                                        }
                                        onPressedChanged: {
                                            if (!pressed && !root.syncing_audio_sliders && typeof game !== 'undefined')
                                                UiAudio.play_toggle(game.audio_system);
                                        }
                                    }

                                    Label {
                                        text: root.percent_text(ambience_volume_slider.value)
                                        color: Design.Theme.textPrimary
                                        font.family: Design.Typography.family
                                        font.pixelSize: Design.Typography.body
                                        horizontalAlignment: Text.AlignRight
                                        Layout.preferredWidth: root.value_column
                                    }
                                }
                            }
                        }

                        ColumnLayout {
                            id: display_section

                            Layout.fillWidth: true
                            visible: root.current_page === 1
                            spacing: Theme.spacingMedium

                            Design.IronSectionHeading {
                                Layout.fillWidth: true
                                text: qsTr("Display Settings")
                            }

                            GridLayout {
                                Layout.fillWidth: true
                                columns: 2
                                rowSpacing: Theme.spacingMedium
                                columnSpacing: Theme.spacingMedium

                                Label {
                                    text: qsTr("Window Mode:")
                                    color: Design.Theme.textPrimary
                                    font.pixelSize: Design.Typography.body
                                    Layout.preferredWidth: root.label_column
                                    wrapMode: Text.WordWrap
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

                                Label {
                                    text: qsTr("Frame Rate Limit:")
                                    color: Design.Theme.textPrimary
                                    font.pixelSize: Design.Typography.body
                                    Layout.preferredWidth: root.label_column
                                    wrapMode: Text.WordWrap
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
                                    text: qsTr("VSync")
                                    description: qsTr("Synchronises frames with your display to remove tearing. Toggling it takes effect the next time the game starts.")
                                    checked: UiPreferences.displayVsync
                                    onToggled: UiPreferences.displayVsync = checked
                                }

                                Design.IronCheckBox {
                                    Layout.columnSpan: 2
                                    text: qsTr("Show FPS counter")
                                    description: qsTr("Displays a small frame-rate readout during battle")
                                    checked: UiPreferences.showFps
                                    onToggled: UiPreferences.showFps = checked
                                }
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            visible: root.current_page === 1
                            spacing: Theme.spacingMedium

                            Design.IronSectionHeading {
                                Layout.fillWidth: true
                                text: qsTr("Graphics Settings")
                            }

                            GridLayout {
                                Layout.fillWidth: true
                                columns: 2
                                rowSpacing: Theme.spacingMedium
                                columnSpacing: Theme.spacingMedium

                                Label {
                                    text: qsTr("Graphics Quality:")
                                    color: Design.Theme.textPrimary
                                    font.pixelSize: Design.Typography.body
                                    Layout.preferredWidth: root.label_column
                                    wrapMode: Text.WordWrap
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

                                Label {
                                    text: qsTr("Render Scale:")
                                    color: Design.Theme.textPrimary
                                    font.pixelSize: Design.Typography.body
                                    Layout.preferredWidth: root.label_column
                                    wrapMode: Text.WordWrap
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.spacingMedium

                                    Design.IronSlider {
                                        id: render_scale_slider

                                        objectName: "renderScaleSlider"
                                        Layout.fillWidth: true
                                        from: 0.50
                                        to: 1.00
                                        stepSize: 0.05
                                        snapMode: Slider.SnapAlways
                                        value: typeof graphics_settings !== 'undefined' ? graphics_settings.render_scale : 1.0
                                        onMoved: {
                                            if (typeof graphics_settings !== 'undefined')
                                                graphics_settings.render_scale = value;
                                        }
                                    }

                                    Label {
                                        text: root.percent_text(render_scale_slider.value * 100)
                                        color: Design.Theme.textPrimary
                                        font.family: Design.Typography.family
                                        font.pixelSize: Design.Typography.body
                                        horizontalAlignment: Text.AlignRight
                                        Layout.preferredWidth: root.value_column
                                    }
                                }

                                Label {
                                    text: qsTr("Shadows:")
                                    color: Design.Theme.textPrimary
                                    font.pixelSize: Design.Typography.body
                                    Layout.preferredWidth: root.label_column
                                    wrapMode: Text.WordWrap
                                }

                                StyledComboBox {
                                    id: shadows_tier_combo_box

                                    objectName: "shadowsTierComboBox"
                                    Layout.fillWidth: true
                                    model: typeof graphics_settings !== 'undefined' ? graphics_settings.shadow_options : [qsTr("Off"), qsTr("Medium"), qsTr("High")]
                                    currentIndex: typeof graphics_settings !== 'undefined' ? graphics_settings.shadows_tier : 2
                                    onActivated: function (index) {
                                        if (typeof graphics_settings !== 'undefined')
                                            graphics_settings.shadows_tier = index;
                                    }
                                }

                                Label {
                                    text: qsTr("Grass & Foliage Density:")
                                    color: Design.Theme.textPrimary
                                    font.pixelSize: Design.Typography.body
                                    Layout.preferredWidth: root.label_column
                                    wrapMode: Text.WordWrap
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.spacingMedium

                                    Design.IronSlider {
                                        id: grass_density_slider

                                        objectName: "grassDensitySlider"
                                        Layout.fillWidth: true
                                        from: 0.25
                                        to: 1.00
                                        stepSize: 0.05
                                        snapMode: Slider.SnapAlways
                                        value: typeof graphics_settings !== 'undefined' ? graphics_settings.grass_density : 1.0
                                        onMoved: {
                                            if (typeof graphics_settings !== 'undefined')
                                                graphics_settings.grass_density = value;
                                        }
                                    }

                                    Label {
                                        text: root.percent_text(grass_density_slider.value * 100)
                                        color: Design.Theme.textPrimary
                                        font.family: Design.Typography.family
                                        font.pixelSize: Design.Typography.body
                                        horizontalAlignment: Text.AlignRight
                                        Layout.preferredWidth: root.value_column
                                    }
                                }

                                Design.IronCheckBox {
                                    objectName: "postProcessCheckBox"
                                    Layout.columnSpan: 2
                                    text: qsTr("Post-processing")
                                    description: qsTr("Enables bloom, ambient occlusion, sun shafts, and anti-aliasing")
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
                                        text: qsTr("Custom graphics overrides active")
                                        color: Design.Theme.accent
                                        font.pixelSize: Design.Typography.caption
                                    }

                                    Design.IronButton {
                                        text: qsTr("Reset to Preset")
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

                        ColumnLayout {
                            id: controls_section

                            Layout.fillWidth: true
                            visible: root.current_page === 2
                            spacing: Theme.spacingMedium

                            Design.IronSectionHeading {
                                Layout.fillWidth: true
                                text: qsTr("Controls")
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Theme.spacingSmall

                                Repeater {
                                    model: [{
                                            "id": 0,
                                            "label": qsTr("All Controls")
                                        }, {
                                            "id": 1,
                                            "label": qsTr("Camera & Mouse")
                                        }, {
                                            "id": 2,
                                            "label": qsTr("Key Bindings")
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
                                    text: qsTr("Edge scrolling")
                                    description: qsTr("Pans the camera when the cursor reaches the edge of the screen. Keyboard panning, right-drag and the minimap keep working either way.")
                                    checked: UiPreferences.edgeScrollEnabled
                                    onToggled: UiPreferences.edgeScrollEnabled = checked
                                }

                                Label {
                                    text: qsTr("Edge scroll strength:")
                                    color: Design.Theme.textPrimary
                                    font.pixelSize: Design.Typography.body
                                    enabled: UiPreferences.edgeScrollEnabled
                                    Layout.preferredWidth: root.label_column
                                    wrapMode: Text.WordWrap
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.spacingMedium

                                    Design.IronSlider {
                                        id: edge_scroll_slider

                                        blocked: !UiPreferences.edgeScrollEnabled
                                        Layout.fillWidth: true
                                        from: UiPreferences.minEdgeScrollSensitivity
                                        to: UiPreferences.maxEdgeScrollSensitivity
                                        stepSize: 0.05
                                        snapMode: Slider.SnapAlways
                                        value: UiPreferences.edgeScrollSensitivity
                                        onMoved: UiPreferences.edgeScrollSensitivity = value
                                    }

                                    Label {
                                        text: root.percent_text(edge_scroll_slider.value * 100)
                                        color: Design.Theme.textPrimary
                                        font.family: Design.Typography.family
                                        font.pixelSize: Design.Typography.body
                                        horizontalAlignment: Text.AlignRight
                                        Layout.preferredWidth: root.value_column
                                    }
                                }

                                Label {
                                    Layout.columnSpan: 2
                                    Layout.fillWidth: true
                                    text: qsTr("Sets both how far in from the edge the band reaches and how fast the camera moves inside it. At this setting the band is %1 px along the sides and %2 px along the top and bottom, measured at your interface scale.").arg(Math.round(EdgeScroll.horizontalZone(edge_scroll_slider.value, UiPreferences.uiScale))).arg(Math.round(EdgeScroll.verticalZone(edge_scroll_slider.value, UiPreferences.uiScale)))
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
                                    text: qsTr("Camera speeds")
                                    color: Design.Theme.textPrimary
                                    font.pixelSize: Design.Typography.bodyLarge
                                    font.bold: true
                                }

                                Label {
                                    objectName: "cameraSpeedGroupDescription"
                                    text: qsTr("The three speeds below scale keyboard panning, zooming and rotation. Mouse drag and minimap movement stay unchanged.")
                                    color: Design.Theme.textSecondary
                                    font.pixelSize: Design.Typography.label
                                    wrapMode: Text.WordWrap
                                    Layout.columnSpan: 2
                                    Layout.fillWidth: true
                                }

                                Label {
                                    text: qsTr("Camera pan speed:")
                                    color: Design.Theme.textPrimary
                                    font.pixelSize: Design.Typography.body
                                    Layout.preferredWidth: root.label_column
                                    wrapMode: Text.WordWrap
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.spacingMedium

                                    Design.IronSlider {
                                        id: camera_pan_speed_slider

                                        Layout.fillWidth: true
                                        from: UiPreferences.minCameraSpeedScale
                                        to: UiPreferences.maxCameraSpeedScale
                                        stepSize: 0.05
                                        snapMode: Slider.SnapAlways
                                        value: UiPreferences.cameraPanSpeed
                                        onMoved: UiPreferences.cameraPanSpeed = value
                                    }

                                    Label {
                                        text: root.percent_text(camera_pan_speed_slider.value * 100)
                                        color: Design.Theme.textPrimary
                                        font.family: Design.Typography.family
                                        font.pixelSize: Design.Typography.body
                                        horizontalAlignment: Text.AlignRight
                                        Layout.preferredWidth: root.value_column
                                    }
                                }

                                Label {
                                    text: qsTr("Camera zoom speed:")
                                    color: Design.Theme.textPrimary
                                    font.pixelSize: Design.Typography.body
                                    Layout.preferredWidth: root.label_column
                                    wrapMode: Text.WordWrap
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.spacingMedium

                                    Design.IronSlider {
                                        id: camera_zoom_speed_slider

                                        Layout.fillWidth: true
                                        from: UiPreferences.minCameraSpeedScale
                                        to: UiPreferences.maxCameraSpeedScale
                                        stepSize: 0.05
                                        snapMode: Slider.SnapAlways
                                        value: UiPreferences.cameraZoomSpeed
                                        onMoved: UiPreferences.cameraZoomSpeed = value
                                    }

                                    Label {
                                        text: root.percent_text(camera_zoom_speed_slider.value * 100)
                                        color: Design.Theme.textPrimary
                                        font.family: Design.Typography.family
                                        font.pixelSize: Design.Typography.body
                                        horizontalAlignment: Text.AlignRight
                                        Layout.preferredWidth: root.value_column
                                    }
                                }

                                Label {
                                    text: qsTr("Camera rotation speed:")
                                    color: Design.Theme.textPrimary
                                    font.pixelSize: Design.Typography.body
                                    Layout.preferredWidth: root.label_column
                                    wrapMode: Text.WordWrap
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.spacingMedium

                                    Design.IronSlider {
                                        id: camera_rotation_speed_slider

                                        Layout.fillWidth: true
                                        from: UiPreferences.minCameraSpeedScale
                                        to: UiPreferences.maxCameraSpeedScale
                                        stepSize: 0.05
                                        snapMode: Slider.SnapAlways
                                        value: UiPreferences.cameraRotationSpeed
                                        onMoved: UiPreferences.cameraRotationSpeed = value
                                    }

                                    Label {
                                        text: root.percent_text(camera_rotation_speed_slider.value * 100)
                                        color: Design.Theme.textPrimary
                                        font.family: Design.Typography.family
                                        font.pixelSize: Design.Typography.body
                                        horizontalAlignment: Text.AlignRight
                                        Layout.preferredWidth: root.value_column
                                    }
                                }

                                Label {
                                    objectName: "commanderViewGroupHeading"
                                    Layout.columnSpan: 2
                                    Layout.fillWidth: true
                                    Layout.topMargin: Theme.spacingSmall
                                    text: qsTr("Leading the commander")
                                    color: Design.Theme.textPrimary
                                    font.pixelSize: Design.Typography.bodyLarge
                                    font.bold: true
                                }

                                Label {
                                    text: qsTr("Mouse look and camera while you fight as the commander yourself.")
                                    color: Design.Theme.textSecondary
                                    font.pixelSize: Design.Typography.label
                                    wrapMode: Text.WordWrap
                                    Layout.columnSpan: 2
                                    Layout.fillWidth: true
                                }

                                Label {
                                    text: qsTr("Look speed, sideways:")
                                    color: Design.Theme.textPrimary
                                    font.pixelSize: Design.Typography.body
                                    Layout.preferredWidth: root.label_column
                                    wrapMode: Text.WordWrap
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.spacingMedium

                                    Design.IronSlider {
                                        id: commander_look_x_slider

                                        objectName: "commander_look_x_slider"
                                        Layout.fillWidth: true
                                        from: UiPreferences.minCommanderLookSensitivity
                                        to: UiPreferences.maxCommanderLookSensitivity
                                        stepSize: 0.05
                                        snapMode: Slider.SnapAlways
                                        value: UiPreferences.commanderLookSensitivityX
                                        onMoved: UiPreferences.commanderLookSensitivityX = value
                                    }

                                    Label {
                                        text: root.percent_text(commander_look_x_slider.value * 100)
                                        color: Design.Theme.textPrimary
                                        font.family: Design.Typography.family
                                        font.pixelSize: Design.Typography.body
                                        horizontalAlignment: Text.AlignRight
                                        Layout.preferredWidth: root.value_column
                                    }
                                }

                                Label {
                                    text: qsTr("Look speed, up and down:")
                                    color: Design.Theme.textPrimary
                                    font.pixelSize: Design.Typography.body
                                    Layout.preferredWidth: root.label_column
                                    wrapMode: Text.WordWrap
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.spacingMedium

                                    Design.IronSlider {
                                        id: commander_look_y_slider

                                        objectName: "commander_look_y_slider"
                                        Layout.fillWidth: true
                                        from: UiPreferences.minCommanderLookSensitivity
                                        to: UiPreferences.maxCommanderLookSensitivity
                                        stepSize: 0.05
                                        snapMode: Slider.SnapAlways
                                        value: UiPreferences.commanderLookSensitivityY
                                        onMoved: UiPreferences.commanderLookSensitivityY = value
                                    }

                                    Label {
                                        text: root.percent_text(commander_look_y_slider.value * 100)
                                        color: Design.Theme.textPrimary
                                        font.family: Design.Typography.family
                                        font.pixelSize: Design.Typography.body
                                        horizontalAlignment: Text.AlignRight
                                        Layout.preferredWidth: root.value_column
                                    }
                                }

                                Design.IronCheckBox {
                                    objectName: "commanderInvertLookCheck"
                                    Layout.columnSpan: 2
                                    text: qsTr("Invert vertical look")
                                    description: qsTr("Pushing the mouse away from you tilts the view down, as on a flight stick.")
                                    checked: UiPreferences.commanderInvertLookY
                                    onToggled: UiPreferences.commanderInvertLookY = checked
                                }

                                Label {
                                    text: qsTr("Field of view:")
                                    color: Design.Theme.textPrimary
                                    font.pixelSize: Design.Typography.body
                                    Layout.preferredWidth: root.label_column
                                    wrapMode: Text.WordWrap
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.spacingMedium

                                    Design.IronSlider {
                                        id: commander_fov_slider

                                        objectName: "commander_fov_slider"
                                        Layout.fillWidth: true
                                        from: UiPreferences.minCommanderFieldOfViewScale
                                        to: UiPreferences.maxCommanderFieldOfViewScale
                                        stepSize: 0.05
                                        snapMode: Slider.SnapAlways
                                        value: UiPreferences.commanderFieldOfViewScale
                                        onMoved: UiPreferences.commanderFieldOfViewScale = value
                                    }

                                    Label {
                                        text: qsTr("%1° (%2)").arg(Math.round(68 * commander_fov_slider.value)).arg(root.percent_text(commander_fov_slider.value * 100))
                                        color: Design.Theme.textPrimary
                                        font.family: Design.Typography.family
                                        font.pixelSize: Design.Typography.body
                                        horizontalAlignment: Text.AlignRight
                                        Layout.preferredWidth: Math.round(root.value_column * 1.45)
                                    }
                                }

                                Label {
                                    text: qsTr("Camera distance:")
                                    color: Design.Theme.textPrimary
                                    font.pixelSize: Design.Typography.body
                                    Layout.preferredWidth: root.label_column
                                    wrapMode: Text.WordWrap
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.spacingMedium

                                    Design.IronSlider {
                                        id: commander_distance_slider

                                        objectName: "commander_distance_slider"
                                        Layout.fillWidth: true
                                        from: UiPreferences.minCommanderCameraDistance
                                        to: UiPreferences.maxCommanderCameraDistance
                                        stepSize: 0.05
                                        snapMode: Slider.SnapAlways
                                        value: UiPreferences.commanderCameraDistance
                                        onMoved: UiPreferences.commanderCameraDistance = value
                                    }

                                    Label {
                                        text: root.percent_text(commander_distance_slider.value * 100)
                                        color: Design.Theme.textPrimary
                                        font.family: Design.Typography.family
                                        font.pixelSize: Design.Typography.body
                                        horizontalAlignment: Text.AlignRight
                                        Layout.preferredWidth: root.value_column
                                    }
                                }

                                Label {
                                    text: qsTr("How far the camera stands behind the commander. The mouse wheel changes it while you play.")
                                    color: Design.Theme.textSecondary
                                    font.pixelSize: Design.Typography.label
                                    wrapMode: Text.WordWrap
                                    Layout.columnSpan: 2
                                    Layout.fillWidth: true
                                }

                                Design.IronCheckBox {
                                    objectName: "commanderGuardToggleCheck"
                                    Layout.columnSpan: 2
                                    text: qsTr("Guard stays up until pressed again")
                                    description: qsTr("Press the guard button once to raise the shield and once more to lower it, instead of holding it down.")
                                    checked: UiPreferences.commanderGuardIsToggle
                                    onToggled: UiPreferences.commanderGuardIsToggle = checked
                                }
                            }

                            ControlsBindingList {
                                Layout.fillWidth: true
                                visible: root.controls_subpage !== 1
                            }
                        }

                        ColumnLayout {
                            id: accessibility_section

                            Layout.fillWidth: true
                            visible: root.current_page === 3
                            spacing: Theme.spacingMedium

                            Design.IronSectionHeading {
                                Layout.fillWidth: true
                                text: qsTr("Accessibility")
                            }

                            GridLayout {
                                Layout.fillWidth: true
                                columns: 2
                                rowSpacing: Theme.spacingMedium
                                columnSpacing: Theme.spacingMedium

                                Label {
                                    text: qsTr("Interface Scale:")
                                    color: Design.Theme.textPrimary
                                    font.pixelSize: Design.Typography.body
                                    Layout.preferredWidth: root.label_column
                                    wrapMode: Text.WordWrap
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.spacingMedium

                                    Design.IronSlider {
                                        id: ui_scale_slider

                                        Layout.fillWidth: true
                                        from: UiPreferences.minUiScale
                                        to: UiPreferences.maxUiScale
                                        stepSize: 0.05
                                        snapMode: Slider.SnapAlways
                                        value: UiPreferences.uiScale
                                        onMoved: UiPreferences.uiScale = value
                                    }

                                    Label {
                                        text: root.percent_text(ui_scale_slider.value * 100)
                                        color: Design.Theme.textPrimary
                                        font.family: Design.Typography.family
                                        font.pixelSize: Design.Typography.body
                                        horizontalAlignment: Text.AlignRight
                                        Layout.preferredWidth: root.value_column
                                    }
                                }

                                Label {
                                    text: qsTr("Colour Vision:")
                                    color: Design.Theme.textPrimary
                                    font.pixelSize: Design.Typography.body
                                    Layout.preferredWidth: root.label_column
                                    wrapMode: Text.WordWrap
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
                                    text: qsTr("Reduce motion")
                                    description: qsTr("Removes transitions and idle animations across every screen")
                                    checked: UiPreferences.reducedMotion
                                    onToggled: UiPreferences.reducedMotion = checked
                                }

                                Design.IronCheckBox {
                                    Layout.columnSpan: 2
                                    text: qsTr("High contrast")
                                    description: qsTr("Raises panel and text contrast for low vision")
                                    checked: UiPreferences.highContrast
                                    onToggled: UiPreferences.highContrast = checked
                                }

                                Design.IronCheckBox {
                                    Layout.columnSpan: 2
                                    text: qsTr("Always show keyboard focus")
                                    description: qsTr("Keeps the focus outline visible even after clicking")
                                    checked: UiPreferences.alwaysShowFocus
                                    onToggled: UiPreferences.alwaysShowFocus = checked
                                }

                                Design.IronCheckBox {
                                    Layout.columnSpan: 2
                                    text: qsTr("Team ring patterns")
                                    description: UiPreferences.colorVisionMode !== "none" ? qsTr("On automatically while a colour vision mode is selected") : qsTr("Marks each side with its own selection ring shape as well as its colour")
                                    checked: UiPreferences.effectiveTeamPatterns
                                    blocked: UiPreferences.colorVisionMode !== "none"
                                    onToggled: UiPreferences.teamPatterns = checked
                                }

                                Label {
                                    text: qsTr("Damage numbers:")
                                    color: Design.Theme.textPrimary
                                    font.pixelSize: Design.Typography.body
                                    Layout.preferredWidth: root.label_column
                                    wrapMode: Text.WordWrap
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
                                    text: qsTr("Numbers are a readout, not the feedback. Combat stays readable from motion, sound and hit reactions with them off.")
                                    color: Design.Theme.textSecondary
                                    font.pixelSize: Design.Typography.caption
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }

                                Label {
                                    text: qsTr("Commander chatter:")
                                    color: Design.Theme.textPrimary
                                    font.pixelSize: Design.Typography.body
                                    Layout.preferredWidth: root.label_column
                                    wrapMode: Text.WordWrap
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
                                    text: qsTr("How often commanders comment on the fight unprompted. Introductions, replies to you and the outcome are always shown.")
                                    color: Design.Theme.textSecondary
                                    font.pixelSize: Design.Typography.caption
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }

                                Design.IronCheckBox {
                                    Layout.columnSpan: 2
                                    text: qsTr("Economy numbers")
                                    description: qsTr("Floats resource, trade and reserve changes over the building they happened at")
                                    checked: UiPreferences.economyNumbers
                                    onToggled: UiPreferences.economyNumbers = checked
                                }

                                Label {
                                    Layout.columnSpan: 2
                                    text: qsTr("Prompts and readouts:")
                                    color: Design.Theme.textPrimary
                                    font.pixelSize: Design.Typography.bodyLarge
                                    font.bold: true
                                }

                                Repeater {
                                    model: UiHints.catalog

                                    delegate: Design.IronCheckBox {
                                        required property var modelData

                                        Layout.columnSpan: 2
                                        text: root.hint_title(modelData.id)
                                        description: root.hint_description(modelData.id)
                                        checked: modelData.enabled
                                        onToggled: UiHints.set_enabled(modelData.id, checked)
                                    }
                                }

                                Label {
                                    text: qsTr("Screen effects:")
                                    color: Design.Theme.textPrimary
                                    font.pixelSize: Design.Typography.body
                                    Layout.preferredWidth: root.label_column
                                    wrapMode: Text.WordWrap
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.spacingMedium

                                    Design.IronSlider {
                                        id: screen_effect_slider

                                        Layout.fillWidth: true
                                        from: 0
                                        to: 1
                                        stepSize: 0.05
                                        snapMode: Slider.SnapAlways
                                        value: UiPreferences.screenEffectIntensity
                                        onMoved: UiPreferences.screenEffectIntensity = value
                                    }

                                    Label {
                                        text: screen_effect_slider.value <= 0 ? qsTr("Off") : root.percent_text(screen_effect_slider.value * 100)
                                        color: Design.Theme.textPrimary
                                        font.family: Design.Typography.family
                                        font.pixelSize: Design.Typography.body
                                        horizontalAlignment: Text.AlignRight
                                        Layout.preferredWidth: root.value_column
                                    }
                                }

                                Label {
                                    text: qsTr("Camera motion:")
                                    color: Design.Theme.textPrimary
                                    font.pixelSize: Design.Typography.body
                                    Layout.preferredWidth: root.label_column
                                    wrapMode: Text.WordWrap
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.spacingMedium

                                    Design.IronSlider {
                                        id: camera_motion_slider

                                        Layout.fillWidth: true
                                        from: 0
                                        to: 1
                                        stepSize: 0.05
                                        snapMode: Slider.SnapAlways
                                        value: UiPreferences.cameraMotionScale
                                        onMoved: UiPreferences.cameraMotionScale = value
                                    }

                                    Label {
                                        text: camera_motion_slider.value <= 0 ? qsTr("Off") : root.percent_text(camera_motion_slider.value * 100)
                                        color: Design.Theme.textPrimary
                                        font.family: Design.Typography.family
                                        font.pixelSize: Design.Typography.body
                                        horizontalAlignment: Text.AlignRight
                                        Layout.preferredWidth: root.value_column
                                    }
                                }

                                Label {
                                    text: qsTr("Reduces head bob and sway while leading the commander. It never limits camera movement you ask for.")
                                    color: Design.Theme.textSecondary
                                    font.pixelSize: Design.Typography.body
                                    opacity: 0.7
                                    wrapMode: Text.WordWrap
                                    Layout.columnSpan: 2
                                    Layout.fillWidth: true
                                }

                                Label {
                                    text: qsTr("These settings apply to the campaign, skirmish and editor tools alike.")
                                    color: Design.Theme.textSecondary
                                    font.pixelSize: Design.Typography.body
                                    opacity: 0.7
                                    wrapMode: Text.WordWrap
                                    Layout.columnSpan: 2
                                    Layout.fillWidth: true
                                }
                            }
                        }

                        ColumnLayout {
                            id: language_section

                            Layout.fillWidth: true
                            visible: root.current_page === 4
                            spacing: Theme.spacingMedium

                            Design.IronSectionHeading {
                                Layout.fillWidth: true
                                text: qsTr("Language")
                            }

                            GridLayout {
                                Layout.fillWidth: true
                                columns: 2
                                rowSpacing: Theme.spacingMedium
                                columnSpacing: Theme.spacingMedium

                                Label {
                                    text: qsTr("Select Language:")
                                    color: Design.Theme.textPrimary
                                    font.pixelSize: Design.Typography.body
                                    Layout.preferredWidth: root.label_column
                                    wrapMode: Text.WordWrap
                                }

                                StyledComboBox {
                                    id: language_combo_box

                                    Layout.fillWidth: true
                                    model: typeof language_manager !== 'undefined' ? language_manager.available_languages : []
                                    currentIndex: {
                                        if (typeof language_manager === 'undefined')
                                            return 0;
                                        var idx = language_manager.available_languages.indexOf(language_manager.current_language);
                                        return idx >= 0 ? idx : 0;
                                    }
                                    displayText: {
                                        if (typeof language_manager === 'undefined' || !currentText)
                                            return "";
                                        return language_manager.language_display_name(currentText);
                                    }
                                    onActivated: function (index) {
                                        if (typeof language_manager !== 'undefined' && currentText)
                                            language_manager.set_language(currentText);
                                    }
                                    delegate_text: function (data) {
                                        return typeof language_manager !== 'undefined' ? language_manager.language_display_name(data) : data;
                                    }
                                }

                                Label {
                                    text: qsTr("Language changes apply immediately")
                                    color: Design.Theme.textSecondary
                                    font.pixelSize: Design.Typography.body
                                    opacity: 0.7
                                    Layout.columnSpan: 2
                                }
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            visible: root.current_page === 4
                            spacing: Theme.spacingMedium

                            Design.IronSectionHeading {
                                Layout.fillWidth: true
                                text: qsTr("Autosave")
                            }

                            GridLayout {
                                Layout.fillWidth: true
                                columns: 2
                                rowSpacing: Theme.spacingMedium
                                columnSpacing: Theme.spacingMedium

                                Label {
                                    text: qsTr("Autosaves to keep:")
                                    color: Design.Theme.textPrimary
                                    font.pixelSize: Design.Typography.body
                                    Layout.preferredWidth: root.label_column
                                    wrapMode: Text.WordWrap
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.spacingMedium

                                    Design.IronSlider {
                                        id: autosave_slot_slider

                                        Layout.fillWidth: true
                                        from: 1
                                        to: 10
                                        stepSize: 1
                                        snapMode: Slider.SnapAlways
                                        value: typeof game !== 'undefined' ? game.saves.autosave_slot_count : 3
                                        onMoved: {
                                            if (typeof game !== 'undefined')
                                                game.saves.autosave_slot_count = Math.round(value);
                                        }
                                    }

                                    Label {
                                        text: Math.round(autosave_slot_slider.value)
                                        color: Design.Theme.textPrimary
                                        font.family: Design.Typography.family
                                        font.pixelSize: Design.Typography.body
                                        horizontalAlignment: Text.AlignRight
                                        Layout.preferredWidth: root.value_column
                                    }
                                }

                                Label {
                                    text: qsTr("Autosave every:")
                                    color: Design.Theme.textPrimary
                                    font.pixelSize: Design.Typography.body
                                    Layout.preferredWidth: root.label_column
                                    wrapMode: Text.WordWrap
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.spacingMedium

                                    Design.IronSlider {
                                        id: autosave_interval_slider

                                        Layout.fillWidth: true
                                        from: 0
                                        to: 60
                                        stepSize: 5
                                        snapMode: Slider.SnapAlways
                                        value: typeof game !== 'undefined' ? game.saves.autosave_interval_minutes : 5
                                        onMoved: {
                                            if (typeof game !== 'undefined')
                                                game.saves.autosave_interval_minutes = Math.round(value);
                                        }
                                    }

                                    Label {
                                        text: autosave_interval_slider.value <= 0 ? qsTr("Off") : qsTr("%1 min").arg(Math.round(autosave_interval_slider.value))
                                        color: Design.Theme.textPrimary
                                        font.family: Design.Typography.family
                                        font.pixelSize: Design.Typography.body
                                        horizontalAlignment: Text.AlignRight
                                        Layout.preferredWidth: root.value_column
                                    }
                                }

                                Label {
                                    text: qsTr("Older autosaves beyond this count are deleted automatically.")
                                    color: Design.Theme.textSecondary
                                    font.pixelSize: Design.Typography.body
                                    opacity: 0.7
                                    wrapMode: Text.WordWrap
                                    Layout.columnSpan: 2
                                    Layout.fillWidth: true
                                }
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            visible: root.current_page === 4
                            spacing: Theme.spacingMedium

                            Design.IronSectionHeading {
                                Layout.fillWidth: true
                                text: qsTr("Diagnostics")
                            }

                            Label {
                                Layout.fillWidth: true
                                text: qsTr("A support bundle is one zip with this build, the graphics adapter, the saved preferences and the end of the console log. Paths, addresses and anything that looks like a credential are replaced before it is written, and nothing is uploaded: you attach the file to the bug report yourself.")
                                color: Design.Theme.textSecondary
                                font.pixelSize: Design.Typography.body
                                wrapMode: Text.WordWrap
                            }

                            ColumnLayout {
                                id: support_entries

                                Layout.fillWidth: true
                                spacing: Design.Metrics.space4
                                property string selected_name: ""

                                function show_preview(name) {
                                    selected_name = name;
                                    support_preview.text = support_bundle.preview(name, 4000);
                                }

                                // The readme is the file a maintainer opens first, so it is
                                // what the panel shows before anything is clicked.
                                Component.onCompleted: {
                                    if (support_bundle.entries.length > 0)
                                        show_preview(support_bundle.entries[0].name);
                                }

                                Connections {
                                    target: support_bundle

                                    function onEntriesChanged() {
                                        const names = support_bundle.entries.map(entry => entry.name);
                                        if (names.indexOf(support_entries.selected_name) < 0)
                                            support_entries.show_preview(names.length > 0 ? names[0] : "");
                                    }
                                }

                                Label {
                                    text: qsTr("In the bundle")
                                    color: Design.Theme.textPrimary
                                    font.pixelSize: Design.Typography.bodyLarge
                                    font.bold: true
                                }

                                Repeater {
                                    model: support_bundle.entries

                                    delegate: Rectangle {
                                        required property var modelData

                                        Layout.fillWidth: true
                                        implicitHeight: support_entry_name.implicitHeight + Design.Metrics.space8
                                        radius: Design.Metrics.radiusSmall
                                        color: support_entries.selected_name === modelData.name ? Qt.rgba(Design.Theme.accent.r, Design.Theme.accent.g, Design.Theme.accent.b, 0.16) : "transparent"

                                        Rectangle {
                                            anchors.left: parent.left
                                            anchors.top: parent.top
                                            anchors.bottom: parent.bottom
                                            width: Design.Metrics.borderFocus
                                            visible: support_entries.selected_name === modelData.name
                                            color: Design.Theme.accent
                                        }

                                        Text {
                                            id: support_entry_name

                                            anchors.left: parent.left
                                            anchors.right: support_entry_size.left
                                            anchors.leftMargin: Design.Metrics.space8
                                            anchors.rightMargin: Design.Metrics.space8
                                            anchors.verticalCenter: parent.verticalCenter
                                            text: modelData.name
                                            color: Design.Theme.textPrimary
                                            font.family: Design.Typography.family
                                            font.pixelSize: Design.Typography.body
                                            elide: Text.ElideMiddle
                                        }

                                        Text {
                                            id: support_entry_size

                                            anchors.right: parent.right
                                            anchors.rightMargin: Design.Metrics.space8
                                            anchors.verticalCenter: parent.verticalCenter
                                            text: Math.max(1, Math.round(modelData.bytes / 1024)) + " KiB"
                                            color: Design.Theme.textSecondary
                                            font.family: Design.Typography.family
                                            font.pixelSize: Design.Typography.caption
                                        }

                                        MouseArea {
                                            anchors.fill: parent
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: support_entries.show_preview(modelData.name)
                                        }
                                    }
                                }

                                Label {
                                    Layout.fillWidth: true
                                    text: qsTr("Select a file to see what it will contain.")
                                    color: Design.Theme.textSecondary
                                    font.pixelSize: Design.Typography.caption
                                    visible: support_entries.selected_name.length === 0
                                }
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: Design.A11y.scaled(180)
                                radius: Design.Metrics.radiusMedium
                                color: Design.Theme.backgroundDeep
                                border.width: Design.Metrics.borderThin
                                border.color: Design.Theme.borderSubtle
                                visible: support_entries.selected_name.length > 0

                                ScrollView {
                                    anchors.fill: parent
                                    anchors.margins: Design.Metrics.space8
                                    clip: true
                                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                                    TextArea {
                                        id: support_preview

                                        readOnly: true
                                        selectByMouse: true
                                        wrapMode: TextArea.WrapAtWordBoundaryOrAnywhere
                                        color: Design.Theme.textSecondary
                                        font.family: Design.Typography.family
                                        font.pixelSize: Design.Typography.caption
                                        background: null
                                    }
                                }
                            }

                            Design.IronCheckBox {
                                text: qsTr("Include a screenshot of the window")
                                checked: support_bundle.include_screenshot
                                onToggled: support_bundle.include_screenshot = checked
                            }

                            Label {
                                Layout.fillWidth: true
                                text: qsTr("Save to")
                                color: Design.Theme.textSecondary
                                font.pixelSize: Design.Typography.body
                            }

                            Design.IronSearchField {
                                id: support_path

                                Layout.fillWidth: true
                                text: support_bundle.default_path
                                placeholderText: qsTr("Path for the support bundle")
                                Accessible.name: qsTr("Support bundle path")
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Theme.spacingMedium

                                StyledButton {
                                    text: qsTr("Export support bundle")
                                    button_style: "primary"
                                    onClicked: support_bundle.export_to(support_path.text)
                                }

                                Label {
                                    Layout.fillWidth: true
                                    text: support_bundle.message
                                    color: support_bundle.export_succeeded ? Design.Theme.success : Design.Theme.warning
                                    font.pixelSize: Design.Typography.caption
                                    wrapMode: Text.WrapAnywhere
                                    visible: support_bundle.message.length > 0
                                }
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            visible: root.current_page === 4
                            spacing: Theme.spacingMedium

                            Design.IronSectionHeading {
                                Layout.fillWidth: true
                                text: qsTr("About")
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: Theme.spacingSmall

                                Label {
                                    text: qsTr("Standard of Iron - RTS game")
                                    color: Design.Theme.textPrimary
                                    font.pixelSize: Design.Typography.bodyLarge
                                    font.bold: true
                                }

                                Label {
                                    text: qsTr("Version %1").arg(Qt.application.version)
                                    color: Design.Theme.textSecondary
                                    font.pixelSize: Design.Typography.body
                                }

                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 1
                                    color: Design.Theme.borderSubtle
                                    opacity: 0.3
                                    Layout.topMargin: Theme.spacingSmall
                                    Layout.bottomMargin: Theme.spacingSmall
                                }

                                Label {
                                    text: qsTr("Third-Party Software")
                                    color: Design.Theme.textPrimary
                                    font.pixelSize: Design.Typography.bodyLarge
                                    font.bold: true
                                }

                                Label {
                                    text: qsTr("This game uses the Qt framework, licensed under the GNU Lesser General Public License v3 (LGPL v3).")
                                    color: Design.Theme.textSecondary
                                    font.pixelSize: Design.Typography.body
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }

                                Label {
                                    text: qsTr("Qt is dynamically linked, allowing you to replace Qt libraries with your own versions.")
                                    color: Design.Theme.textSecondary
                                    font.pixelSize: Design.Typography.body
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }

                                Label {
                                    text: "<a href='https://www.gnu.org/licenses/lgpl-3.0.html'>" + qsTr("LGPL v3 License") + "</a> | <a href='https://www.qt.io'>" + qsTr("Qt Website") + "</a>"
                                    color: Design.Theme.textSecondary
                                    linkColor: Design.Theme.accent
                                    font.pixelSize: Design.Typography.body
                                    textFormat: Text.RichText
                                    onLinkActivated: function (link) {
                                        Qt.openUrlExternally(link);
                                    }

                                    MouseArea {
                                        anchors.fill: parent
                                        acceptedButtons: Qt.NoButton
                                        cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.ArrowCursor
                                    }
                                }

                                Label {
                                    text: qsTr("Music and sound effects generated with ElevenLabs under a licence that permits commercial use.")
                                    color: Design.Theme.textSecondary
                                    font.pixelSize: Design.Typography.body
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }

                                Label {
                                    text: qsTr("Voice lines recorded by Adam Djellouli.")
                                    color: Design.Theme.textSecondary
                                    font.pixelSize: Design.Typography.body
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }

                                Label {
                                    text: "<a href='https://elevenlabs.io'>" + qsTr("ElevenLabs") + "</a>"
                                    color: Design.Theme.textSecondary
                                    linkColor: Design.Theme.accent
                                    font.pixelSize: Design.Typography.body
                                    textFormat: Text.RichText
                                    onLinkActivated: function (link) {
                                        Qt.openUrlExternally(link);
                                    }

                                    MouseArea {
                                        anchors.fill: parent
                                        acceptedButtons: Qt.NoButton
                                        cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.ArrowCursor
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
