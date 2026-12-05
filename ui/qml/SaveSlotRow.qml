import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.3
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0

Rectangle {
    id: row

    property bool selected: false
    property bool loadable: true
    property string blocked_reason: ""
    property string slot_name: ""
    property string title: ""
    property string map_name: ""
    property string mode: ""
    property string mission_label: ""
    property string kind: "manual"
    property string timestamp: ""
    property real play_time_seconds: 0
    property string thumbnail: ""
    property Component actions: null
    readonly property bool highlighted: row.selected || hover_area.containsMouse
    readonly property string display_title: row.human_title(row.title, row.slot_name)

    signal clicked
    signal double_clicked

    function human_title(title, slot_name) {
        var raw = title !== "" ? title : slot_name;
        var match = /^(autosave|quicksave)(?:[_ -]?(\d+))?$/i.exec(raw);
        if (!match)
            return raw;
        var number = match[2] !== undefined ? Number(match[2]) : 0;
        if (match[1].toLowerCase() === "quicksave")
            return number > 0 ? qsTr("Quicksave %1").arg(number) : qsTr("Quicksave");
        return number > 0 ? qsTr("Autosave %1").arg(number) : qsTr("Autosave");
    }

    function format_play_time(seconds) {
        if (!seconds || seconds <= 0)
            return "";
        var total = Math.floor(seconds);
        var hours = Math.floor(total / 3600);
        var minutes = Math.floor((total % 3600) / 60);
        if (hours > 0)
            return qsTr("%1h %2m").arg(hours).arg(minutes);
        if (minutes > 0)
            return qsTr("%1m").arg(minutes);
        return qsTr("under a minute");
    }

    function format_timestamp(value) {
        if (!value)
            return qsTr("Unknown");
        var when = new Date(value);
        if (isNaN(when.getTime()))
            return qsTr("Unknown");
        return Qt.formatDateTime(when, "d MMM yyyy · hh:mm");
    }

    function same_place(first, second) {
        var fold = function (text) {
            return String(text).normalize("NFD").replace(/[\u0300-\u036f]/g, "").toLowerCase().trim();
        };
        return fold(first) === fold(second);
    }

    function describe_mode() {
        if (row.mode === "campaign")
            return qsTr("Campaign");
        if (row.mode === "mission")
            return qsTr("Mission");
        return qsTr("Skirmish");
    }

    function kind_label() {
        if (row.kind === "autosave")
            return qsTr("Autosave");
        if (row.kind === "quicksave")
            return qsTr("Quicksave");
        return "";
    }

    height: Math.max(112, layout.implicitHeight + Theme.spacingMedium * 2)
    radius: Design.Metrics.radiusMedium
    color: Design.Theme.rowColor(row.selected, hover_area.containsMouse)
    border.color: Design.Theme.rowEdge(row.selected, hover_area.containsMouse)
    border.width: Design.Metrics.borderThin
    opacity: row.loadable ? 1 : 0.72

    MouseArea {
        id: hover_area

        anchors.fill: parent
        hoverEnabled: true
        onClicked: {
            Design.UiSound.activate();
            row.clicked();
        }
        onDoubleClicked: row.double_clicked()
        onContainsMouseChanged: {
            if (containsMouse)
                Design.UiSound.hover();
        }
    }

    RowLayout {
        id: layout

        anchors.fill: parent
        anchors.margins: Theme.spacingMedium
        spacing: Theme.spacingMedium

        Rectangle {
            Layout.preferredWidth: 128
            Layout.preferredHeight: 80
            radius: Design.Metrics.radiusSmall
            color: Design.Theme.panelIron
            border.color: Design.Theme.borderStrong
            border.width: 1
            clip: true

            Image {
                id: preview

                anchors.fill: parent
                anchors.margins: 2
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                source: row.thumbnail && row.thumbnail.length > 0 ? "data:image/png;base64," + row.thumbnail : ""
                visible: source !== "" && status === Image.Ready

                opacity: row.loadable ? 1 : 0.5
            }

            Label {
                anchors.centerIn: parent
                visible: !preview.visible
                text: qsTr("No preview")
                color: Design.Theme.textDisabled
                font.pixelSize: Design.Typography.label
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingTiny

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingSmall

                Label {
                    id: title_label

                    objectName: "saveSlotTitle"
                    text: row.display_title
                    color: Design.Theme.textPrimary
                    font.family: Design.Typography.displayFamily
                    font.pixelSize: Design.Typography.subheading
                    font.bold: true
                    Layout.fillWidth: true
                    elide: Label.ElideRight
                }

                Rectangle {
                    visible: row.kind_label() !== ""
                    radius: Design.Metrics.radiusSmall
                    color: Design.Theme.backgroundRaised
                    border.color: Design.Theme.borderStrong
                    border.width: 1
                    implicitWidth: kind_text.implicitWidth + Theme.spacingSmall * 2

                    implicitHeight: title_label.implicitHeight

                    Label {
                        id: kind_text

                        anchors.centerIn: parent
                        text: row.kind_label()
                        color: Design.Theme.textSecondary
                        font.pixelSize: Design.Typography.caption
                    }
                }
            }

            Label {
                text: row.mission_label !== "" && !row.same_place(row.mission_label, row.map_name) ? qsTr("%1 · %2 · %3").arg(row.mission_label).arg(row.describe_mode()).arg(row.map_name) : qsTr("%1 · %2").arg(row.mission_label !== "" ? row.mission_label : row.map_name).arg(row.describe_mode())
                color: row.highlighted ? Design.Theme.textPrimary : Design.Theme.textSecondary
                font.pixelSize: Design.Typography.body
                Layout.fillWidth: true
                elide: Label.ElideRight
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingLarge

                Label {
                    objectName: "saveSlotSavedAt"
                    text: qsTr("Saved %1").arg(row.format_timestamp(row.timestamp))
                    color: Design.Theme.textSecondary
                    font.pixelSize: Design.Typography.caption
                    elide: Label.ElideRight
                }

                Label {
                    objectName: "saveSlotPlayed"
                    text: qsTr("Played %1").arg(row.format_play_time(row.play_time_seconds))
                    color: Design.Theme.textSecondary
                    font.pixelSize: Design.Typography.caption
                    visible: row.format_play_time(row.play_time_seconds) !== ""
                }

                Item {
                    Layout.fillWidth: true
                }
            }

            Label {
                text: row.blocked_reason
                color: Design.Theme.danger
                font.pixelSize: Design.Typography.body
                visible: !row.loadable && row.blocked_reason !== ""
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
            }
        }

        Loader {
            sourceComponent: row.actions
            Layout.alignment: Qt.AlignVCenter
        }
    }
}
