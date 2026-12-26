import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design

FocusScope {
    id: root

    required property var manager
    required property var labels
    readonly property var selected: manager && list.currentIndex >= 0 && list.currentIndex < manager.entries.length ? manager.entries[list.currentIndex] : null
    readonly property bool can_toggle: !!selected && !!selected.id && (selected.enabled || !selected.error)
    readonly property bool narrow: width < Design.A11y.scaled(720)
    property bool folder_error: false
    signal cancelled

    // The registry publishes a fresh snapshot after each operation, even when
    // validation rejects a selection. Keep the keyboard on the same package.
    function restore_selection(package_id) {
        for (var i = 0; i < manager.entries.length; ++i) {
            if (manager.entries[i].id === package_id) {
                list.currentIndex = i;
                list.positionViewAtIndex(i, ListView.Contain);
                return;
            }
        }
        list.currentIndex = list.count > 0 ? 0 : -1;
    }

    function refresh(explicit_request) {
        if (!manager)
            return;
        var package_id = selected ? selected.id : "";
        folder_error = false;
        manager.refresh(explicit_request);
        restore_selection(package_id);
    }

    function toggle_selected() {
        if (!can_toggle)
            return;
        var package_id = selected.id;
        folder_error = false;
        manager.set_enabled(package_id, !selected.enabled);
        restore_selection(package_id);
    }

    objectName: "modsPanel"
    onVisibleChanged: {
        if (visible && manager) {
            refresh(false);
            Design.UiSound.panelOpen();
            if (list.count)
                list.forceActiveFocus();
            else
                openFolder.forceActiveFocus();
        }
    }
    Keys.onEscapePressed: root.cancelled()

    Design.IronScreenBackdrop {
        art: StyleGuide.backdrops[2]
        z: -2
    }

    Design.IronScreenFrame {
        anchors.centerIn: parent
        width: Math.min(parent.width, Design.A11y.scaled(1060))
        height: Math.min(parent.height, Design.A11y.scaled(800))
        framePadding: root.narrow ? Design.Metrics.space12 : Design.Metrics.space32
        accessibleName: root.labels.title

        ColumnLayout {
            anchors.fill: parent
            spacing: Design.Metrics.space12

            Design.IronScreenHeader {
                Layout.fillWidth: true
                title: root.labels.title
                subtitle: root.labels.summary
                compact: root.narrow
                showSubtitle: true
                subtitleLines: root.narrow ? 3 : 2

                Design.IronButton {
                    objectName: "modsBack"
                    compact: root.narrow
                    uiSound: "back"
                    text: root.labels.back
                    onClicked: root.cancelled()
                }
            }

            Text {
                Layout.fillWidth: true
                text: root.manager ? root.manager.directory : ""
                textFormat: Text.PlainText
                color: Design.Theme.textSecondary
                font.family: Design.Typography.family
                font.pixelSize: Design.Typography.caption
                elide: Text.ElideMiddle
                ToolTip.visible: truncated && pathHover.hovered
                ToolTip.text: text

                HoverHandler {
                    id: pathHover
                }
            }

            Design.IronWell {
                Layout.fillWidth: true
                Layout.fillHeight: true

                ListView {
                    id: list

                    objectName: "installedMods"
                    anchors.fill: parent
                    anchors.margins: Design.Metrics.space8
                    clip: true
                    spacing: Design.Metrics.space8
                    model: root.manager ? root.manager.entries : []
                    keyNavigationEnabled: true
                    activeFocusOnTab: count > 0
                    Keys.onReturnPressed: root.toggle_selected()
                    Keys.onEnterPressed: root.toggle_selected()
                    Keys.onSpacePressed: root.toggle_selected()

                    ScrollBar.vertical: Design.IronScrollBar {
                        id: scrollBar
                    }

                    delegate: ItemDelegate {
                        id: entry

                        required property var modelData
                        required property int index
                        readonly property bool pending: !root.manager.error && modelData.active !== modelData.enabled
                        readonly property string status: pending ? (modelData.enabled ? root.labels.pendingOn : root.labels.pendingOff) : (modelData.active ? root.labels.active : root.labels.inactive)

                        objectName: "modEntry_" + index
                        width: ListView.view.width - scrollBar.thickness
                        highlighted: ListView.isCurrentItem
                        padding: Design.Metrics.space12
                        focusPolicy: Qt.NoFocus
                        Accessible.name: titleText.text + " · " + status
                        Accessible.description: [modelData.description, requiresText.text, modelData.error].filter(Boolean).join(" · ")
                        onClicked: {
                            list.currentIndex = index;
                            list.forceActiveFocus();
                        }

                        background: Design.IronRowFace {
                            selected: entry.highlighted
                            hovered: entry.hovered
                            focusRing: list.activeFocus && entry.highlighted
                        }

                        contentItem: ColumnLayout {
                            spacing: Design.Metrics.space4

                            GridLayout {
                                Layout.fillWidth: true
                                columns: root.narrow ? 1 : 2
                                rowSpacing: Design.Metrics.space2

                                Text {
                                    id: titleText

                                    Layout.fillWidth: true
                                    text: entry.modelData.name || entry.modelData.id || "—"
                                    textFormat: Text.PlainText
                                    color: Design.Theme.textPrimary
                                    font.family: Design.Typography.displayFamily
                                    font.pixelSize: Design.Typography.subheading
                                    font.bold: true
                                    elide: Text.ElideRight
                                }

                                Text {
                                    Layout.maximumWidth: list.width * (root.narrow ? 0.8 : 0.42)
                                    text: entry.status
                                    color: entry.pending ? Design.Theme.accent : entry.modelData.active ? Design.Theme.success : Design.Theme.textSecondary
                                    font.family: Design.Typography.family
                                    font.pixelSize: Design.Typography.label
                                    font.bold: true
                                    wrapMode: Text.Wrap
                                }
                            }

                            Text {
                                Layout.fillWidth: true
                                text: [entry.modelData.id, entry.modelData.version].filter(Boolean).join("  ·  ")
                                visible: text.length > 0
                                textFormat: Text.PlainText
                                color: Design.Theme.textSecondary
                                font.family: Design.Typography.family
                                font.pixelSize: Design.Typography.caption
                                wrapMode: Text.Wrap
                            }

                            Text {
                                Layout.fillWidth: true
                                text: entry.modelData.description
                                textFormat: Text.PlainText
                                visible: text.length > 0
                                color: Design.Theme.textPrimary
                                font.family: Design.Typography.family
                                font.pixelSize: Design.Typography.body
                                wrapMode: Text.Wrap
                                maximumLineCount: 3
                                elide: Text.ElideRight
                            }

                            Text {
                                id: requiresText

                                Layout.fillWidth: true
                                text: entry.modelData.dependencies ? root.labels.requires + " · " + entry.modelData.dependencies : ""
                                textFormat: Text.PlainText
                                visible: text.length > 0
                                color: Design.Theme.textSecondary
                                font.family: Design.Typography.family
                                font.pixelSize: Design.Typography.label
                                wrapMode: Text.Wrap
                            }

                            Text {
                                Layout.fillWidth: true
                                text: entry.modelData.error
                                textFormat: Text.PlainText
                                visible: text.length > 0
                                color: Design.Theme.warning
                                font.family: Design.Typography.family
                                font.pixelSize: Design.Typography.label
                                wrapMode: Text.Wrap
                            }
                        }
                    }

                    Design.IronEmptyState {
                        anchors.centerIn: parent
                        width: Math.min(parent.width - Design.Metrics.space16, Design.A11y.scaled(520))
                        visible: list.count === 0
                        glyph: Design.Icons.build
                        text: root.labels.empty
                    }
                }
            }

            Text {
                objectName: "modsRestartNotice"
                Layout.fillWidth: true
                visible: !!root.manager && root.manager.needs_restart && !root.manager.error
                text: root.labels.restart
                color: Design.Theme.accent
                font.family: Design.Typography.family
                font.pixelSize: Design.Typography.label
                wrapMode: Text.Wrap
            }

            ScrollView {
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(errorText.implicitHeight, root.height * 0.18)
                visible: errorText.text.length > 0
                clip: true
                contentWidth: availableWidth
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                TextArea {
                    id: errorText

                    objectName: "modsError"
                    text: root.folder_error ? root.labels.folderError : root.manager ? root.manager.error : ""
                    textFormat: TextEdit.PlainText
                    readOnly: true
                    selectByMouse: true
                    padding: 0
                    color: Design.Theme.warning
                    font.family: Design.Typography.family
                    font.pixelSize: Design.Typography.label
                    wrapMode: TextEdit.Wrap
                    background: null
                }
            }

            GridLayout {
                Layout.fillWidth: true
                columns: root.narrow ? 2 : 4
                columnSpacing: Design.Metrics.space8
                rowSpacing: Design.Metrics.space8

                Design.IronButton {
                    id: openFolder

                    objectName: "openModsFolder"
                    Layout.fillWidth: true
                    compact: root.narrow
                    text: root.labels.folder
                    enabled: !!root.manager
                    onClicked: root.folder_error = !root.manager.open_folder()
                }

                Design.IronButton {
                    objectName: "refreshMods"
                    Layout.fillWidth: true
                    compact: root.narrow
                    text: root.labels.refresh
                    enabled: !!root.manager
                    onClicked: root.refresh(true)
                }

                Design.IronButton {
                    objectName: "disableAllMods"
                    Layout.fillWidth: true
                    compact: root.narrow
                    text: root.labels.reset
                    enabled: !!root.manager && (list.count > 0 || !!root.manager.error || root.manager.has_active_mods)
                    onClicked: resetDialog.open()
                }

                Design.IronButton {
                    objectName: "toggleMod"
                    Layout.fillWidth: true
                    compact: root.narrow
                    tone: "primary"
                    text: root.selected && root.selected.enabled ? root.labels.disable : root.labels.enable
                    enabled: root.can_toggle
                    onClicked: root.toggle_selected()
                }
            }
        }
    }

    Design.IronDialog {
        id: resetDialog

        objectName: "modsResetDialog"
        anchors.centerIn: parent
        width: Math.min(implicitWidth, parent.width - Design.Metrics.space24)
        title: root.labels.reset
        message: root.labels.resetPrompt
        tone: "warning"
        primaryAction: root.labels.reset
        secondaryAction: root.labels.cancel
        onPrimaryActivated: {
            root.folder_error = false;
            root.manager.disable_all();
        }
    }
}
