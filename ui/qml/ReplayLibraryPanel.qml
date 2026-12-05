import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Dialogs as Dialogs
import QtQuick.Layouts 1.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design

FocusScope {
    id: root

    required property var library
    readonly property var selected: list.currentIndex >= 0 && list.currentIndex < list.count ? library.entries[list.currentIndex] : null
    property string status: ""
    property bool failed: false
    signal watch_requested(string path)
    signal cancelled

    function report(error, success) {
        failed = error.length > 0;
        status = failed ? error : success;
    }

    function watch() {
        if (selected && !selected.error)
            watch_requested(selected.path);
    }

    function duration(seconds) {
        var minutes = Math.floor(seconds / 60);
        var remainder = String(Math.floor(seconds) % 60).padStart(2, "0");
        if (minutes < 60)
            return minutes + ":" + remainder;
        return Math.floor(minutes / 60) + ":" + String(minutes % 60).padStart(2, "0") + ":" + remainder;
    }

    objectName: "replayLibraryPanel"
    onVisibleChanged: {
        if (visible && library) {
            status = "";
            library.refresh();
            list.forceActiveFocus();
        }
    }
    Keys.onEscapePressed: root.cancelled()
    Keys.onReturnPressed: root.watch()
    Keys.onEnterPressed: root.watch()

    Item {
        anchors.fill: parent
        z: -2

        Image {
            anchors.fill: parent
            source: StyleGuide.backdrops[2]
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            smooth: true
            mipmap: true
            opacity: 0.3
        }

        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0.0; color: Qt.alpha(Design.Theme.backgroundDeep, 0.88) }
                GradientStop { position: 1.0; color: Qt.alpha(Design.Theme.backgroundDeep, 0.98) }
            }
        }
    }

    Design.IronPanel {
        anchors.centerIn: parent
        width: Math.min(parent.width - Design.Metrics.space24 * 2, Design.A11y.scaled(1120))
        height: Math.min(parent.height - Design.Metrics.space24 * 2, Design.A11y.scaled(820))
        raised: true
        contentPadding: 0

        Design.IronInlay {
            anchors.fill: parent
            z: 2
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.leftMargin: Design.Metrics.space24
            anchors.rightMargin: Design.Metrics.space24
            anchors.topMargin: Design.Metrics.space24
            anchors.bottomMargin: Design.Metrics.space24
            spacing: Design.Metrics.space16

            RowLayout {
                Layout.fillWidth: true
                spacing: Design.Metrics.space16

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Design.Metrics.space4

                    Label {
                        text: qsTr("WAR ARCHIVE · RECORDED BATTLES")
                        color: Design.Theme.accent
                        font.family: Design.Typography.family
                        font.pixelSize: Design.Typography.scaled(11)
                        font.bold: true
                        font.letterSpacing: 1.8
                    }

                    Label {
                        text: qsTr("Replays")
                        color: Design.Theme.textPrimary
                        font.family: Design.Typography.titleFamily
                        font.pixelSize: Design.Typography.title
                        font.bold: true
                        font.capitalization: Font.AllUppercase
                        font.letterSpacing: Design.Typography.trackingTitle
                    }

                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Recordings stay on this device. Watching a replay requires the build and game content that recorded it.")
                        color: Design.Theme.textSecondary
                        font.pixelSize: Design.Typography.caption
                        wrapMode: Text.WordWrap
                    }
                }

                Design.IronButton {
                    Layout.alignment: Qt.AlignTop
                    text: qsTr("← Back")
                    tone: "secondary"
                    onClicked: root.cancelled()
                }
            }

            Rectangle {
                Layout.fillWidth: true
                height: 1
                color: Design.Theme.borderSubtle
                opacity: 0.85
            }

            ListView {
                id: list

                objectName: "recordedMatches"
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: Design.Metrics.space4
                model: root.library ? root.library.entries : []
                keyNavigationEnabled: true
                keyNavigationWraps: false
                ScrollBar.vertical: ScrollBar {
                }

                delegate: ItemDelegate {
                    id: entry

                    required property var modelData
                    required property int index
                    width: ListView.view.width
                    highlighted: ListView.isCurrentItem
                    padding: Design.Metrics.space12
                    Accessible.name: modelData.title
                    onClicked: list.currentIndex = index

                    background: Rectangle {
                        color: entry.highlighted ? Design.Theme.backgroundRaised : Design.Theme.panelIron
                        border.color: entry.highlighted ? Design.Theme.accent : Design.Theme.borderSubtle
                        radius: Design.Metrics.radiusSmall
                    }

                    contentItem: ColumnLayout {
                        spacing: Design.Metrics.space4

                        RowLayout {
                            Layout.fillWidth: true

                            Label {
                                Layout.fillWidth: true
                                text: entry.modelData.title
                                textFormat: Text.PlainText
                                color: Design.Theme.textPrimary
                                font.pixelSize: Design.Typography.bodyLarge
                                font.bold: true
                                elide: Text.ElideRight
                            }

                            Label {
                                text: Qt.formatDateTime(entry.modelData.date, Qt.locale(), Locale.ShortFormat)
                                color: Design.Theme.textSecondary
                            }
                        }

                        Label {
                            Layout.fillWidth: true
                            text: [entry.modelData.faction, entry.modelData.ticks > 0 ? qsTr("%1 · %2 ticks").arg(root.duration(entry.modelData.seconds)).arg(entry.modelData.ticks) : "", entry.modelData.has_view ? qsTr("Camera track") : ""].filter(Boolean).join("  ·  ")
                            textFormat: Text.PlainText
                            color: Design.Theme.textSecondary
                            visible: text.length > 0
                            wrapMode: Text.Wrap
                        }

                        Label {
                            Layout.fillWidth: true
                            text: [entry.modelData.game_version ? qsTr("Game %1").arg(entry.modelData.game_version) : "", entry.modelData.format ? qsTr("Format %1").arg(entry.modelData.format) : "", entry.modelData.build ? qsTr("Build %1").arg(entry.modelData.build) : ""].filter(Boolean).join("  ·  ")
                            textFormat: Text.PlainText
                            color: Design.Theme.textSecondary
                            visible: text.length > 0
                            wrapMode: Text.Wrap
                        }

                        Label {
                            Layout.fillWidth: true
                            text: entry.modelData.error || (entry.modelData.recovered ? qsTr("Recovered through the last complete tick") : qsTr("Compatible"))
                            textFormat: Text.PlainText
                            color: entry.modelData.error ? Design.Theme.warning : Design.Theme.textSecondary
                            wrapMode: Text.WordWrap
                        }
                    }
                }

                Label {
                    anchors.centerIn: parent
                    width: parent.width - Design.Metrics.space24
                    visible: list.count === 0
                    text: root.library && root.library.scanning ? qsTr("Checking recordings…") : qsTr("No recordings yet. Enable Record match when setting up a skirmish or mission.")
                    color: Design.Theme.textSecondary
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                }
            }

            Label {
                Layout.fillWidth: true
                visible: root.status.length > 0
                text: root.status
                color: root.failed ? Design.Theme.warning : Design.Theme.textPrimary
                wrapMode: Text.WordWrap
            }

            Rectangle {
                Layout.fillWidth: true
                height: 1
                color: Design.Theme.borderSubtle
                opacity: 0.85
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Design.Metrics.space8

                Design.IronButton {
                    text: qsTr("Import…")
                    tone: "secondary"
                    onClicked: import_dialog.open()
                }

                Design.IronButton {
                    text: qsTr("Export…")
                    tone: "secondary"
                    enabled: !!root.selected
                    onClicked: {
                        export_dialog.source = root.selected.path;
                        export_dialog.open();
                    }
                }

                Design.IronButton {
                    text: qsTr("Remove…")
                    tone: "destructive"
                    enabled: !!root.selected
                    onClicked: {
                        remove_dialog.path = root.selected.path;
                        remove_dialog.recording_name = root.selected.title;
                        remove_dialog.open();
                    }
                }

                Item { Layout.fillWidth: true }

                Design.IronButton {
                    objectName: "watchReplayButton"
                    implicitWidth: 160
                    text: qsTr("Watch Replay")
                    tone: "primary"
                    enabled: !!root.selected && !root.selected.error
                    onClicked: root.watch()
                }
            }
        }
    }

    Dialogs.FileDialog {
        id: import_dialog

        title: qsTr("Import replay")
        nameFilters: [qsTr("Standard of Iron replay (*.soireplay)"), qsTr("All files (*)")]
        onAccepted: root.report(root.library.import_replay(selectedFile), qsTr("Replay copied to the library."))
    }

    Dialogs.FileDialog {
        id: export_dialog

        property string source: ""
        title: qsTr("Export replay")
        fileMode: Dialogs.FileDialog.SaveFile
        defaultSuffix: "soireplay"
        nameFilters: [qsTr("Standard of Iron replay (*.soireplay)")]
        options: Dialogs.FileDialog.DontConfirmOverwrite
        onAccepted: root.report(root.library.export_replay(source, selectedFile), qsTr("Replay exported."))
    }

    Design.IronDialog {
        id: remove_dialog

        property string path: ""
        property string recording_name: ""
        anchors.centerIn: parent
        title: qsTr("Remove replay?")
        message: qsTr("Remove “%1” and its camera track from the library? Any copies outside the library will stay where they are.").arg(recording_name)
        tone: "danger"
        primaryAction: qsTr("Remove replay")
        secondaryAction: qsTr("Cancel")
        onPrimaryActivated: root.report(root.library.remove_replay(path), qsTr("Replay removed."))
    }
}
