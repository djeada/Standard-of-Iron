import QtQml 2.15
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.3
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0

Item {
    id: root

    signal cancelled
    property bool over_battle: false
    signal save_requested(string slot_name)

    property var saves: (typeof game !== 'undefined' && game) ? game.saves : null
    readonly property bool storage_ready: root.saves ? root.saves.storage_healthy : false

    property string name_problem: ""
    property string overwrite_target: ""

    function refresh_name_state() {
        var name = saveNameField.text.trim();
        root.name_problem = root.saves ? root.saves.slot_name_rejection(name) : "";
        root.overwrite_target = (root.name_problem === "" && saveListModel.slot_exists(name)) ? name : "";
    }

    function default_save_name() {
        return "Save_" + Qt.formatDateTime(new Date(), "yyyy-MM-dd_HH-mm");
    }

    function submit() {
        if (!root.storage_ready || root.name_problem !== "")
            return;
        var name = saveNameField.text.trim();
        if (root.overwrite_target !== "") {
            confirmOverwriteDialog.slot_name = name;
            confirmOverwriteDialog.open();
            return;
        }
        root.save_requested(name);
    }

    anchors.fill: parent
    z: 25
    onVisibleChanged: {
        if (!visible)
            return;
        saveListModel.load_from_game();
        saveNameField.text = root.default_save_name();
        root.refresh_name_state();
        saveNameField.forceActiveFocus();
    }
    Keys.onPressed: function (event) {
        if (event.key === Qt.Key_Escape) {
            root.cancelled();
            event.accepted = true;
        }
    }
    Component.onCompleted: {
        if (visible)
            forceActiveFocus();
        refresh_name_state();
    }

    Connections {
        function onSave_slots_changed() {
            saveListModel.load_from_game();
            root.refresh_name_state();
        }

        target: root.saves
    }

    Design.IronScreenBackdrop {
        art: StyleGuide.backdrops[2]
        overBattle: root.over_battle
    }

    Design.IronScreenFrame {
        id: container

        width: Math.min(parent.width * 0.7, 900)
        height: Math.min(parent.height * 0.8, 640)
        anchors.centerIn: parent
        accessibleName: qsTr("Save game")

        ColumnLayout {
            anchors.fill: parent
            spacing: Design.Metrics.space16

            Design.IronScreenHeader {
                Layout.fillWidth: true
                eyebrow: qsTr("WAR ARCHIVE · RECORD COMMAND")
                title: qsTr("Save Game")

                StyledButton {
                    uiSound: "none"
                    text: qsTr("Cancel")
                    button_style: "secondary"
                    onClicked: root.cancelled()
                }
            }

            Rectangle {
                Layout.fillWidth: true
                visible: !root.storage_ready
                radius: Design.Metrics.radiusMedium
                color: Qt.alpha(Design.Theme.danger, 0.16)
                border.color: Design.Theme.danger
                border.width: 1
                implicitHeight: storage_warning.implicitHeight + Theme.spacingMedium * 2

                Label {
                    id: storage_warning

                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.margins: Theme.spacingMedium
                    text: qsTr("Saves are unavailable: %1").arg(root.saves ? root.saves.storage_error : "")
                    color: Design.Theme.textPrimary
                    font.pixelSize: Design.Typography.body
                    wrapMode: Text.WordWrap
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingTiny
                enabled: root.storage_ready

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spacingMedium

                    Label {
                        text: qsTr("Save name")
                        color: Design.Theme.textPrimary
                        font.family: Design.Typography.family
                        font.pixelSize: Design.Typography.body
                    }

                    TextField {
                        id: saveNameField

                        Layout.fillWidth: true
                        placeholderText: qsTr("Name this save...")
                        placeholderTextColor: Design.Theme.textDisabled
                        implicitHeight: Design.Metrics.controlHeight
                        leftPadding: Design.Metrics.space12
                        font.family: Design.Typography.family
                        font.pixelSize: Design.Typography.body
                        color: Design.Theme.textPrimary
                        selectByMouse: true
                        maximumLength: 64
                        onTextChanged: root.refresh_name_state()
                        onAccepted: root.submit()

                        background: Rectangle {
                            color: Design.Theme.backgroundRaised
                            border.color: root.name_problem !== "" ? Design.Theme.danger : saveNameField.activeFocus ? Design.Theme.accent : Design.Theme.borderStrong
                            border.width: 1
                            radius: Design.Metrics.radiusSmall
                        }
                    }

                    StyledButton {
                        text: root.overwrite_target !== "" ? qsTr("Overwrite") : qsTr("Save")
                        button_style: root.overwrite_target !== "" ? "danger" : "primary"
                        blocked: root.name_problem !== ""
                        disabledReason: root.name_problem
                        onClicked: root.submit()
                    }
                }

                Label {
                    Layout.fillWidth: true
                    text: root.name_problem !== "" ? root.name_problem : root.overwrite_target !== "" ? qsTr("A save called \"%1\" already exists. Saving replaces it.").arg(root.overwrite_target) : qsTr("Press Enter to save.")
                    color: root.name_problem !== "" ? Design.Theme.danger : root.overwrite_target !== "" ? Design.Theme.warning : Design.Theme.textSecondary
                    font.pixelSize: Design.Typography.caption
                    wrapMode: Text.WordWrap
                }
            }

            Design.IronSectionHeading {
                Layout.fillWidth: true
                Layout.topMargin: Design.Metrics.space4
                text: qsTr("Existing saves")
                ruled: false

                Label {
                    text: qsTr("%n save(s)", "", saveListModel.count)
                    color: Design.Theme.textSecondary
                    font.family: Design.Typography.family
                    font.pixelSize: Design.Typography.caption
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: Design.Theme.backgroundRaised
                border.color: Design.Theme.borderSubtle
                border.width: 1
                radius: Design.Metrics.radiusMedium

                Design.IronEmptyState {
                    anchors.centerIn: parent
                    width: Math.min(parent.width - Design.Metrics.space24 * 2, Design.A11y.scaled(520))
                    visible: saveListModel.count === 0
                    glyph: Design.Icons.briefing
                    text: qsTr("No saves yet. The name above will create the first one.")
                }

                ScrollView {
                    anchors.fill: parent
                    anchors.margins: Theme.spacingSmall
                    clip: true

                    ListView {
                        id: saveListView

                        property int selected_index: -1

                        spacing: Theme.spacingSmall

                        model: ListModel {
                            id: saveListModel

                            function slot_exists(name) {
                                var wanted = (name || "").trim();
                                for (var i = 0; i < count; i++) {
                                    if (get(i).slot_name === wanted)
                                        return true;
                                }
                                return false;
                            }

                            function load_from_game() {
                                clear();
                                if (!root.saves || !root.saves.get_save_slots)
                                    return;
                                var entries = root.saves.get_save_slots();
                                for (var i = 0; i < entries.length; i++) {
                                    var entry = entries[i];
                                    append({
                                            "slot_name": entry.slot_name,
                                            "title": entry.title || entry.slot_name || qsTr("Untitled save"),
                                            "timestamp": entry.timestamp || "",
                                            "map_name": entry.map_name || qsTr("Unknown map"),
                                            "mode": entry.mode || "",
                                            "mission_label": (entry.metadata && entry.metadata.mission_title) ? entry.metadata.mission_title : "",
                                            "kind": entry.kind || "manual",
                                            "play_time_seconds": entry.play_time_seconds || 0,
                                            "loadable": entry.loadable === undefined ? true : entry.loadable,
                                            "thumbnail": entry.thumbnail || ""
                                        });
                                }
                            }

                            Component.onCompleted: load_from_game()
                        }

                        delegate: SaveSlotRow {
                            id: save_row

                            width: saveListView.width
                            selected: saveListView.selected_index === index
                            slot_name: model.slot_name
                            title: model.title
                            map_name: model.map_name
                            mode: model.mode
                            mission_label: model.mission_label
                            kind: model.kind
                            timestamp: model.timestamp
                            play_time_seconds: model.play_time_seconds
                            thumbnail: model.thumbnail
                            loadable: model.loadable
                            blocked_reason: model.loadable ? "" : qsTr("Saved by a different version of the game. It is kept, but this build cannot open it.")
                            onClicked: {
                                saveListView.selected_index = index;
                                if (model.kind === "manual")
                                    saveNameField.text = model.slot_name;
                            }

                            actions: RowLayout {
                                spacing: Theme.spacingTiny

                                Item {
                                    visible: save_row.kind !== "manual"
                                    implicitWidth: 96
                                    implicitHeight: 1
                                }

                                StyledButton {
                                    visible: save_row.kind === "manual"
                                    text: qsTr("Overwrite")
                                    button_style: "danger"
                                    implicitWidth: 96
                                    onClicked: {
                                        confirmOverwriteDialog.slot_name = save_row.slot_name;
                                        confirmOverwriteDialog.open();
                                    }
                                }

                                StyledButton {
                                    text: qsTr("Delete")
                                    button_style: "secondary"
                                    implicitWidth: 84
                                    onClicked: {
                                        confirmDeleteDialog.slot_name = save_row.slot_name;
                                        confirmDeleteDialog.display_name = save_row.display_title;
                                        confirmDeleteDialog.open();
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    Design.IronDialog {
        id: confirmOverwriteDialog

        property string slot_name: ""

        anchors.centerIn: parent
        width: Math.min(parent.width * 0.5, 460)
        title: qsTr("Replace this save?")
        tone: "danger"
        message: qsTr("\"%1\" will be replaced by the current battle. The version stored now cannot be recovered.").arg(confirmOverwriteDialog.slot_name)
        primaryAction: qsTr("Replace")
        secondaryAction: qsTr("Keep it")
        onPrimaryActivated: {
            root.save_requested(confirmOverwriteDialog.slot_name);
        }
    }

    Design.IronDialog {
        id: confirmDeleteDialog

        property string slot_name: ""
        property string display_name: ""

        anchors.centerIn: parent
        width: Math.min(parent.width * 0.5, 460)
        title: qsTr("Delete this save?")
        tone: "danger"
        message: qsTr("\"%1\" will be deleted. This cannot be undone.").arg(confirmDeleteDialog.display_name)
        primaryAction: qsTr("Delete")
        secondaryAction: qsTr("Keep it")
        onPrimaryActivated: {
            if (root.saves && root.saves.delete_save_slot)
                root.saves.delete_save_slot(confirmDeleteDialog.slot_name);
        }
    }
}
