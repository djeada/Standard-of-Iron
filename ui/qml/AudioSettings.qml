import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.3
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0
import "ui_audio.js" as UiAudio
import "settings_values.js" as Values

ColumnLayout {
    id: root

    required property int label_column

    property var audio: typeof game !== "undefined" ? game.audio_system : null

    component Volume: SettingsSlider {
        spacing: Theme.spacingSmall
        from: 0
        to: 100
        stepSize: 1
        snapMode: Slider.NoSnap
        value: 100
        readout: Values.percent_text(value)
    }

    function preview_audio() {
        if (audio)
            UiAudio.play_toggle(audio);
    }

    function refresh() {
        if (!audio)
            return;
        listening_preset.currentIndex = audio.get_listening_preset();
        master_volume_slider.value = audio.get_master_volume() * 100;
        music_volume_slider.value = audio.get_music_volume() * 100;
        sfx_volume_slider.value = audio.get_sound_volume() * 100;
        voice_volume_slider.value = audio.get_voice_volume() * 100;
        ambience_volume_slider.value = audio.get_ambience_volume() * 100;
    }

    Component.onCompleted: refresh()
    onVisibleChanged: {
        if (visible)
            refresh();
    }

    Layout.fillWidth: true
    spacing: Theme.spacingMedium

    Design.IronSectionHeading {
        Layout.fillWidth: true
        text: qsTranslate("SettingsPanel", "Audio Settings")
    }

    GridLayout {
        Layout.fillWidth: true
        columns: 2
        rowSpacing: Theme.spacingMedium
        columnSpacing: Theme.spacingMedium

        SettingsLabel {
            text: qsTranslate("SettingsPanel", "Listening Preset:")
            Layout.preferredWidth: root.label_column
        }

        StyledComboBox {
            id: listening_preset

            Layout.fillWidth: true
            model: [qsTranslate("SettingsPanel", "Headphones"), qsTranslate("SettingsPanel", "Speakers"), qsTranslate("SettingsPanel", "Night")]
            currentIndex: 1
            onActivated: {
                if (root.audio)
                    root.audio.set_listening_preset(currentIndex);
            }
        }

        SettingsLabel {
            text: qsTranslate("SettingsPanel", "Master Volume:")
            Layout.preferredWidth: root.label_column
        }

        Volume {
            id: master_volume_slider

            sliderName: "master_volume_slider"
            onMoved: {
                if (root.audio)
                    root.audio.set_master_volume(value / 100);
            }
            onReleased: root.preview_audio()
        }

        SettingsLabel {
            text: qsTranslate("SettingsPanel", "Music Volume:")
            Layout.preferredWidth: root.label_column
        }

        Volume {
            id: music_volume_slider

            sliderName: "music_volume_slider"
            onMoved: {
                if (root.audio)
                    root.audio.set_music_volume(value / 100);
            }
            onReleased: root.preview_audio()
        }

        SettingsLabel {
            text: qsTranslate("SettingsPanel", "SFX Volume:")
            Layout.preferredWidth: root.label_column
        }

        Volume {
            id: sfx_volume_slider

            sliderName: "sfx_volume_slider"
            onMoved: {
                if (root.audio)
                    root.audio.set_sound_volume(value / 100);
            }
            onReleased: root.preview_audio()
        }

        SettingsLabel {
            text: qsTranslate("SettingsPanel", "Voice Volume:")
            Layout.preferredWidth: root.label_column
        }

        Volume {
            id: voice_volume_slider

            sliderName: "voice_volume_slider"
            onMoved: {
                if (root.audio)
                    root.audio.set_voice_volume(value / 100);
            }
            onReleased: root.preview_audio()
        }

        SettingsLabel {
            text: qsTranslate("SettingsPanel", "Ambience Volume:")
            Layout.preferredWidth: root.label_column
        }

        Volume {
            id: ambience_volume_slider

            sliderName: "ambience_volume_slider"
            onMoved: {
                if (root.audio)
                    root.audio.set_ambience_volume(value / 100);
            }
            onReleased: root.preview_audio()
        }
    }
}
