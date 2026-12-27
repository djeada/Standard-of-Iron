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
    readonly property bool selection_valid: !!manager && manager.selection_valid !== false
    readonly property int active_count: manager ? manager.active_count || 0 : 0
    readonly property int selected_count: manager ? manager.selected_count || 0 : 0
    property bool folder_error: false
    signal cancelled

    // The registry publishes a fresh snapshot after each operation, even when
    // validation rejects a selection. Keep the keyboard on the same package.
    function restore_selection(previous) {
        var index = -1;
        if (previous) {
            for (var i = 0; i < manager.entries.length; ++i) {
                var current = manager.entries[i];
                if (previous.folder && current.folder === previous.folder) {
                    index = i;
                    break;
                }
                if (previous.id && previous.id === current.id && index < 0)
                    index = i;
            }
        }
        list.currentIndex = index >= 0 ? index : list.count ? 0 : -1;
        if (list.currentIndex >= 0)
            list.positionViewAtIndex(list.currentIndex, ListView.Contain);
    }

    function focus_packages() {
        if (list.count)
            list.forceActiveFocus();
        else
            openFolder.forceActiveFocus();
    }

    function refresh(explicit_request) {
        if (!manager)
            return;
        var previous = selected;
        folder_error = false;
        manager.refresh(explicit_request);
        restore_selection(previous);
        focus_packages();
    }

    function toggle_selected() {
        if (!can_toggle)
            return;
        var previous = selected;
        folder_error = false;
        manager.set_enabled(previous.id, !previous.enabled);
        restore_selection(previous);
        focus_packages();
    }

    objectName: "modsPanel"
    onVisibleChanged: {
        if (visible && manager) {
            refresh(false);
            Design.UiSound.panelOpen();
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

            GridLayout {
                Layout.fillWidth: true
                columns: root.narrow ? 1 : 2
                columnSpacing: Design.Metrics.space16
                rowSpacing: Design.Metrics.space4

                TextField {
                    objectName: "modsDirectory"
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    text: root.manager ? root.manager.directory : ""
                    readOnly: true
                    selectByMouse: true
                    clip: true
                    padding: 0
                    color: Design.Theme.textSecondary
                    font.family: Design.Typography.family
                    font.pixelSize: Design.Typography.caption
                    background: null
                    onActiveFocusChanged: {
                        if (activeFocus)
                            selectAll();
                        else
                            deselect();
                    }
                }

                Text {
                    objectName: "modsCounts"
                    visible: list.count > 0 || root.active_count > 0 || root.selected_count > 0
                    text: root.labels.counts.arg(root.active_count).arg(root.selected_count)
                    color: Design.Theme.textPrimary
                    font.family: Design.Typography.family
                    font.pixelSize: Design.Typography.label
                    font.bold: true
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
                    activeFocusOnTab: true
                    enabled: count > 0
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
                        readonly property bool blocked: !root.selection_valid && modelData.enabled
                        readonly property bool pending: root.selection_valid && modelData.active !== modelData.enabled
                        readonly property string status: {
                            if (blocked)
                                return modelData.active ? root.labels.active + " · " + root.labels.invalid : root.labels.invalid;
                            if (pending)
                                return modelData.enabled ? root.labels.pendingOn : root.labels.pendingOff;
                            return modelData.active ? root.labels.active : root.labels.inactive;
                        }

                        objectName: "modEntry_" + index
                        width: ListView.view.width - scrollBar.thickness
                        highlighted: ListView.isCurrentItem
                        padding: Design.Metrics.space12
                        focusPolicy: Qt.NoFocus
                        Accessible.name: titleText.text + " · " + status
                        Accessible.description: [metadata.text, modelData.description, requiresText.text, modelData.error].filter(Boolean).join(" · ")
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
                                    wrapMode: entry.highlighted ? Text.Wrap : Text.NoWrap
                                    elide: entry.highlighted ? Text.ElideNone : Text.ElideRight
                                }

                                Text {
                                    Layout.maximumWidth: list.width * (root.narrow ? 0.8 : 0.42)
                                    text: entry.status
                                    color: entry.blocked ? Design.Theme.warning : entry.pending ? Design.Theme.accent : entry.modelData.active ? Design.Theme.success : Design.Theme.textSecondary
                                    font.family: Design.Typography.family
                                    font.pixelSize: Design.Typography.label
                                    font.bold: true
                                    wrapMode: Text.Wrap
                                }
                            }

                            Text {
                                id: metadata

                                objectName: "modMetadata_" + entry.index
                                Layout.fillWidth: true
                                text: {
                                    var mod = entry.modelData;
                                    var details = [mod.id, mod.version, mod.author];
                                    if (mod.error && mod.folder)
                                        details.push(mod.folder + "/");
                                    if (root.selection_valid && mod.enabled && mod.load_position > 0)
                                        details.push(root.labels.order.arg(mod.load_position));
                                    return details.filter(Boolean).join("  ·  ");
                                }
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
                                maximumLineCount: entry.highlighted ? 500 : 2
                                elide: entry.highlighted ? Text.ElideNone : Text.ElideRight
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
                visible: root.selection_valid && root.manager.needs_restart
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
            var previous = root.selected;
            root.manager.disable_all();
            root.restore_selection(previous);
        }
        onClosed: root.focus_packages()
    }
}
