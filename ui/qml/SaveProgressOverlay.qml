import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.3
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0

Item {
    id: root

    readonly property var saves: (typeof game !== 'undefined' && game) ? game.saves : null

    property bool top_anchored: false
    property real top_margin: 0
    property string notice_text: ""
    property bool notice_shown: false
    property bool notice_is_bad: false
    readonly property bool saving: root.saves ? root.saves.save_in_progress : false
    readonly property bool autosaving: saving && is_autosave(saves.save_progress_slot)
    property bool compact_notice: false
    property bool slow_autosave: false
    readonly property bool compact: autosaving || (!saving && compact_notice)

    function is_autosave(slot) {
        return /^autosave([_ -]?\d+)?$/i.test(slot || "");
    }

    // Leave the actual schedule alone. Only a long autosave needs a progress card.
    onAutosavingChanged: {
        slow_autosave = false;
        if (autosaving)
            progress_delay.restart();
        else
            progress_delay.stop();
    }

    Timer {
        id: progress_delay
        interval: 800
        onTriggered: root.slow_autosave = root.autosaving
    }

    Timer {
        id: autosave_cooldown
        interval: 120000
    }

    function display_name(slot_name) {
        if (/^quicksave([_ -]?\d+)?$/i.test(slot_name || ""))
            return qsTr("Quicksave");
        return root.is_autosave(slot_name) ? qsTr("Autosave") : slot_name;
    }

    function show_notice(text, bad, compact = false) {
        root.compact_notice = compact && !bad;
        root.notice_text = text;
        root.notice_shown = true;
        root.notice_is_bad = bad === true;
        notice_timer.restart();
    }

    anchors.fill: parent
    visible: root.saving ? !root.autosaving || root.slow_autosave : root.notice_shown

    function finished(slot_name, success, error) {
        if (!success) {
            root.show_notice(error || qsTr("Saving \"%1\" failed.").arg(root.display_name(slot_name)), true);
        } else if (root.is_autosave(slot_name)) {
            if (autosave_cooldown.running || (root.notice_shown && !root.compact_notice))
                return;
            autosave_cooldown.restart();
            root.show_notice("", false, true);
        } else {
            root.show_notice(root.display_name(slot_name) === slot_name ? qsTr("Saved \"%1\"").arg(slot_name) : "", false);
        }
    }

    Connections {
        function onSave_completed(slot_name, success, error) {
            root.finished(slot_name, success, error);
        }

        target: root.saves
    }

    Timer {
        id: notice_timer

        interval: root.notice_is_bad ? 9000 : root.compact_notice ? 1250 : 2600
        onTriggered: {
            root.notice_shown = false;
            root.notice_text = "";
        }
    }

    Design.IronPanel {
        id: card

        objectName: "saveProgressCard"
        x: root.top_anchored ? Math.round((root.width - width) / 2) : root.width - width - Theme.spacingLarge
        y: root.top_anchored ? root.top_margin + Theme.spacingLarge : root.height - height - Theme.spacingLarge
        readonly property real inset: root.compact ? Theme.spacingSmall : Theme.spacingLarge
        width: root.compact ? Design.A11y.scaled(root.saving ? 184 : 136) : 320
        height: content.implicitHeight + inset * 2
        contentPadding: 0

        ColumnLayout {
            id: content

            anchors.fill: parent
            anchors.margins: card.inset
            spacing: Theme.spacingSmall

            Label {
                text: root.compact ? (root.saving ? qsTr("Autosaving…") : qsTr("Autosaved")) : root.saving ? qsTr("Saving \"%1\"").arg(root.saves ? root.display_name(root.saves.save_progress_slot) : "") : root.notice_is_bad ? qsTr("Save failed") : qsTr("Saved")
                color: Design.Theme.ink
                font.pixelSize: root.compact ? Design.Typography.body : Design.Typography.bodyLarge
                font.bold: true
                Layout.fillWidth: true
                elide: Label.ElideRight
            }

            Label {
                text: root.saving ? (root.saves ? root.saves.save_progress_stage : "") : root.notice_text
                color: root.notice_is_bad && !root.saving ? Design.Theme.danger : Design.Theme.inkMuted
                font.pixelSize: Design.Typography.body
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
                visible: !root.compact && text !== ""
            }

            Design.IronProgressBar {
                visible: root.saving
                from: 0
                to: 100
                value: root.saves ? root.saves.save_progress_percent : 0
                Layout.fillWidth: true
            }

            StyledButton {
                text: qsTr("Cancel")
                button_style: "secondary"
                visible: root.saving
                Layout.alignment: Qt.AlignRight
                onClicked: {
                    if (root.saves && root.saves.cancel_active_save)
                        root.saves.cancel_active_save();
                }
            }
        }
    }
}
