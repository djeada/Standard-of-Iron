import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.3
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0

ColumnLayout {
    id: root

    required property int label_column

    Layout.fillWidth: true
    spacing: Design.Metrics.space24

    ColumnLayout {
        Layout.fillWidth: true
        spacing: Theme.spacingMedium

        Design.IronSectionHeading {
            Layout.fillWidth: true
            text: qsTranslate("SettingsPanel", "Language")
        }

        GridLayout {
            Layout.fillWidth: true
            columns: 2
            rowSpacing: Theme.spacingMedium
            columnSpacing: Theme.spacingMedium

            SettingsLabel {
                text: qsTranslate("SettingsPanel", "Select Language:")
                Layout.preferredWidth: root.label_column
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
                text: qsTranslate("SettingsPanel", "Language changes apply immediately")
                color: Design.Theme.textSecondary
                font.pixelSize: Design.Typography.body
                opacity: 0.7
                Layout.columnSpan: 2
            }
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: Theme.spacingMedium

        Design.IronSectionHeading {
            Layout.fillWidth: true
            text: qsTranslate("SettingsPanel", "Autosave")
        }

        GridLayout {
            Layout.fillWidth: true
            columns: 2
            rowSpacing: Theme.spacingMedium
            columnSpacing: Theme.spacingMedium

            SettingsLabel {
                text: qsTranslate("SettingsPanel", "Autosaves to keep:")
                Layout.preferredWidth: root.label_column
            }

            SettingsSlider {
                from: 1
                to: 10
                stepSize: 1
                value: typeof game !== 'undefined' ? game.saves.autosave_slot_count : 3
                onMoved: {
                    if (typeof game !== 'undefined')
                        game.saves.autosave_slot_count = Math.round(value);
                }
                readout: Math.round(value)
            }

            SettingsLabel {
                text: qsTranslate("SettingsPanel", "Autosave every:")
                Layout.preferredWidth: root.label_column
            }

            SettingsSlider {
                from: 0
                to: 60
                stepSize: 5
                value: typeof game !== 'undefined' ? game.saves.autosave_interval_minutes : 5
                onMoved: {
                    if (typeof game !== 'undefined')
                        game.saves.autosave_interval_minutes = Math.round(value);
                }
                readout: value <= 0 ? qsTranslate("SettingsPanel", "Off") : qsTranslate("SettingsPanel", "%1 min").arg(Math.round(value))
            }

            Label {
                text: qsTranslate("SettingsPanel", "Older autosaves beyond this count are deleted automatically.")
                color: Design.Theme.textSecondary
                font.pixelSize: Design.Typography.body
                opacity: 0.7
                wrapMode: Text.WordWrap
                Layout.columnSpan: 2
                Layout.fillWidth: true
            }
        }
    }

    DiagnosticsSettings {
        Layout.fillWidth: true
    }
}
