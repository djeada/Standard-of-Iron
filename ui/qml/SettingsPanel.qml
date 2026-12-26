import QtQml 2.15
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.3
import QtQuick.Window 2.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0
import "ui_audio.js" as UiAudio
import "settings_values.js" as Values

Item {
    id: root

    signal cancelled
    // True while a battle is running underneath: the panel then dims the field
    // instead of standing on the menu's camp.
    property bool over_battle: false
    property int current_page: 0
    readonly property int credits_page: pages.findIndex(page => page.content === credits_page_item)
    readonly property var active_page: pages[current_page] ? pages[current_page].content : null
    property alias controls_subpage: control_page_item.controls_subpage
    readonly property int rail_width: Math.round(Math.max(Design.A11y.scaled(150), Math.min(Design.A11y.scaled(236), container.width * 0.24)))
    readonly property int label_column: Math.round(Math.max(Design.A11y.scaled(170), Math.min(Design.A11y.scaled(240), container.width * 0.24)))
    readonly property var pages: [{
            "content": audio_page_item,
            "label": qsTr("Audio"),
            "caption": qsTr("Volumes and listening preset")
        }, {
            "content": display_page_item,
            "label": qsTr("Display"),
            "caption": qsTr("Window, frame pacing and graphics quality")
        }, {
            "content": control_page_item,
            "label": qsTr("Controls"),
            "caption": qsTr("Camera, commander view and key bindings")
        }, {
            "content": accessibility_page_item,
            "label": qsTr("Accessibility"),
            "caption": qsTr("Scale, colour vision, prompts and motion")
        }, {
            "content": system_page_item,
            "label": qsTr("System & Saves"),
            "caption": qsTr("Autosaves, language and diagnostics")
        }, {
            "content": credits_page_item,
            "label": qsTr("Credits"),
            "caption": qsTr("Contributors, software and audio")
        }]

    function percent_text(value) {
        return Values.percent_text(value);
    }

    function show_page(index) {
        root.current_page = Math.max(0, Math.min(root.pages.length - 1, index));
        if (settings_scroll.contentItem)
            settings_scroll.contentItem.contentY = 0;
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
    Component.onCompleted: forceActiveFocus()

    Design.IronScreenBackdrop {
        art: StyleGuide.backdrops[0]
        overBattle: root.over_battle
    }

    Design.IronScreenFrame {
        id: container

        width: Math.min(parent.width - Design.Metrics.space24 * 2, Design.A11y.scaled(1120))
        height: Math.min(parent.height - Design.Metrics.space24 * 2, Design.A11y.scaled(840))
        anchors.centerIn: parent
        accessibleName: root.current_page === root.credits_page ? root.pages[root.credits_page].label : qsTr("Settings")

        ColumnLayout {
            anchors.fill: parent
            spacing: Design.Metrics.space16

            Design.IronScreenHeader {
                Layout.fillWidth: true
                title: container.accessibleName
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
                    id: section_nav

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
                            text: modelData.label
                            caption: root.rail_width >= Design.A11y.scaled(200) && section_nav.height >= Design.A11y.scaled(550) ? modelData.caption : ""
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
                        // The scrollbar is on the left in right-to-left layouts.
                        x: settings_scroll.mirrored ? Design.Metrics.scrollBarThickness + Theme.spacingSmall : 0
                        width: settings_scroll.availableWidth - Design.Metrics.scrollBarThickness - Theme.spacingSmall
                        spacing: Design.Metrics.space24

                        AudioSettings {
                            id: audio_page_item

                            visible: root.active_page === audio_page_item
                            label_column: root.label_column
                        }

                        DisplaySettings {
                            id: display_page_item

                            visible: root.active_page === display_page_item
                            label_column: root.label_column
                        }

                        ControlSettings {
                            id: control_page_item

                            visible: root.active_page === control_page_item
                            label_column: root.label_column
                        }

                        AccessibilitySettings {
                            id: accessibility_page_item

                            visible: root.active_page === accessibility_page_item
                            label_column: root.label_column
                        }

                        SystemSettings {
                            id: system_page_item

                            visible: root.active_page === system_page_item
                            label_column: root.label_column
                        }

                        CreditsSettings {
                            id: credits_page_item

                            visible: root.active_page === credits_page_item
                        }
                    }
                }
            }
        }
    }
}
