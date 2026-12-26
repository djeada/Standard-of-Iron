import QtQml 2.15
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.3
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0

ColumnLayout {
    id: root


    Layout.fillWidth: true
    spacing: Theme.spacingMedium

    Design.IronSectionHeading {
        Layout.fillWidth: true
        text: qsTranslate("SettingsPanel", "Diagnostics")
    }

    Label {
        Layout.fillWidth: true
        text: qsTranslate("SettingsPanel", "A support bundle is one zip with this build, the graphics adapter, the saved preferences and the end of the console log. Paths, addresses and anything that looks like a credential are replaced before it is written, and nothing is uploaded: you attach the file to the bug report yourself.")
        color: Design.Theme.textSecondary
        font.pixelSize: Design.Typography.body
        wrapMode: Text.WordWrap
    }

    ColumnLayout {
        id: support_entries

        Layout.fillWidth: true
        spacing: Design.Metrics.space4
        property string preferred_name: ""
        readonly property string selected_name: {
            const files = support_bundle.entries;
            if (files.some(entry => entry.name === preferred_name))
                return preferred_name;
            return files.length > 0 ? files[0].name : "";
        }

        Label {
            text: qsTranslate("SettingsPanel", "In the bundle")
            color: Design.Theme.textPrimary
            font.pixelSize: Design.Typography.bodyLarge
            font.bold: true
        }

        Repeater {
            model: support_bundle.entries

            delegate: Design.IronRowFace {
                required property var modelData

                Layout.fillWidth: true
                implicitHeight: support_entry_name.implicitHeight + Design.Metrics.space8
                selected: support_entries.selected_name === modelData.name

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
                    onClicked: support_entries.preferred_name = modelData.name
                }
            }
        }

        Label {
            Layout.fillWidth: true
            text: qsTranslate("SettingsPanel", "Select a file to see what it will contain.")
            color: Design.Theme.textSecondary
            font.pixelSize: Design.Typography.caption
            visible: support_entries.selected_name.length === 0
        }
    }

    Design.IronWell {
        Layout.fillWidth: true
        Layout.preferredHeight: Design.A11y.scaled(180)
        visible: support_entries.selected_name.length > 0

        ScrollView {
            anchors.fill: parent
            anchors.margins: Design.Metrics.space8
            clip: true
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

            TextArea {
                text: support_entries.selected_name ? support_bundle.preview(support_entries.selected_name, 4000) : ""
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
        text: qsTranslate("SettingsPanel", "Include a screenshot of the window")
        checked: support_bundle.include_screenshot
        onToggled: support_bundle.include_screenshot = checked
    }

    Label {
        Layout.fillWidth: true
        text: qsTranslate("SettingsPanel", "Save to")
        color: Design.Theme.textSecondary
        font.pixelSize: Design.Typography.body
    }

    Design.IronSearchField {
        id: support_path

        Layout.fillWidth: true
        text: support_bundle.default_path
        placeholderText: qsTranslate("SettingsPanel", "Path for the support bundle")
        Accessible.name: qsTranslate("SettingsPanel", "Support bundle path")
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.spacingMedium

        StyledButton {
            text: qsTranslate("SettingsPanel", "Export support bundle")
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
