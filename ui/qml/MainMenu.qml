import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import StandardOfIron 1.0
import StandardOfIron.Core 1.0 as Core
import StandardOfIron.Design 1.0 as Design
import "ui_audio.js" as UiAudio
import "mod_labels.js" as ModLabels
import StandardOfIron.Core 1.0

Item {
    id: root

    property bool game_started: false
    property bool networked: false
    property bool mods_active: false
    property string mods_error: ""
    readonly property var mod_labels: ModLabels.forLanguage(typeof language_manager !== "undefined" ? language_manager.current_language : "en")
    readonly property bool compact: width < 820
    readonly property bool narrow: width < 620
    readonly property bool short_screen: height < 800
    readonly property int side_margin: Math.max(24, Math.min(72, width * 0.058))
    readonly property int top_margin: Math.max(16, Math.min(54, height * (root.short_screen ? 0.034 : 0.054)))
    readonly property int command_width: root.compact ? width - side_margin * 2 : Math.min(600, Math.max(460, width * 0.40))
    readonly property var primary_entries: ["resume", "continue", "skirmish", "campaign", "multiplayer", "missions", "tutorial", "objectives"]
    readonly property int primary_count: {
        var c = 0;
        for (var i = 0; i < menuModel.count; ++i) {
            if (menuModel.get(i).section === "play")
                c++;
        }
        return c;
    }
    readonly property int utility_count: Math.max(0, menuModel.count - primary_count)
    readonly property int command_row_spacing: commandList.height < 560 ? 3 : 6
    readonly property int section_height: root.short_screen ? 16 : 26
    readonly property real weighted_slots: primary_count + utility_count * 0.68
    readonly property int available_rows_height: Math.max(200, commandList.height - section_height - 4 - command_row_spacing * Math.max(0, menuModel.count - 1))
    readonly property int command_row_height: Math.max(40, Math.min(root.narrow ? 56 : 64, Math.floor(available_rows_height / Math.max(1, weighted_slots))))
    readonly property int utility_row_height: Math.max(27, Math.min(42, Math.floor(command_row_height * 0.66)))
    property bool tutorial_started: false
    property bool can_restart: false
    readonly property bool tutorial_pending: !Core.UiPreferences.tutorialCompleted && !root.tutorial_started && !root.game_started

    readonly property bool ambient_motion: root.visible && Design.Motion.allowAmbientLoops && Qt.application.state === Qt.ApplicationActive
    readonly property color ink: Design.Theme.backgroundDeep

    property bool has_continue_save: false
    property string continue_label: ""

    function reselect_if_unavailable() {
        if (typeof commandList === 'undefined' || !commandList)
            return;
        if (!root.entry_available(menuModel.get(commandList.currentIndex)))
            commandList.select_first_available();
    }

    function rebuild_menu(reset_selection) {
        var order = root.game_started ? root.match_menu_order : root.front_menu_order;
        var previous = !reset_selection && menuModel.count > 0 && commandList.currentIndex >= 0 && commandList.currentIndex < menuModel.count ? menuModel.get(commandList.currentIndex).idStr : "";
        menuModel.clear();
        for (var i = 0; i < order.length; ++i) {
            for (var j = 0; j < menuCatalog.count; ++j) {
                var entry = menuCatalog.get(j);
                if (entry.idStr !== order[i])
                    continue;
                menuModel.append({
                        "idStr": entry.idStr,
                        "title": entry.title,
                        "subtitle": root.game_started && root.leaves_battle.indexOf(entry.idStr) !== -1 ? (entry.idStr === "exit" ? QT_TR_NOOP("Abandon this battle and close the game") : QT_TR_NOOP("Leaves the battle in progress - you will be asked first")) : entry.subtitle,
                        "detail": entry.detail,
                        "requiresSave": entry.requiresSave,
                        "section": root.primary_entries.indexOf(entry.idStr) !== -1 ? "play" : "utility"
                    });
            }
        }
        if (typeof commandList === 'undefined' || !commandList)
            return;
        var restored = previous !== "" ? root.index_of_entry(previous) : -1;
        if (restored >= 0 && root.entry_available(menuModel.get(restored)))
            commandList.currentIndex = restored;
        else
            commandList.select_first_available();
    }

    function index_of_entry(id_str) {
        for (var i = 0; i < menuModel.count; ++i) {
            if (menuModel.get(i).idStr === id_str)
                return i;
        }
        return -1;
    }

    onHas_continue_saveChanged: reselect_if_unavailable()
    onMods_activeChanged: reselect_if_unavailable()
    onCan_restartChanged: reselect_if_unavailable()
    onGame_startedChanged: rebuild_menu(true)
    onMatch_menu_orderChanged: rebuild_menu(true)
    onVisibleChanged: {
        if (visible && root.game_started && typeof commandList !== 'undefined' && commandList)
            commandList.select_first_available();
    }

    signal continue_requested
    signal open_skirmish
    signal open_missions
    signal open_replays
    signal open_mods
    signal open_multiplayer
    signal open_campaign
    signal open_tutorial
    signal open_help
    signal open_objectives
    signal open_settings
    signal open_credits
    signal load_save
    signal save_game
    signal exit_requested
    signal resume_requested
    signal restart_requested
    signal abandon_requested
    signal open_commander(string commander_key)

    anchors.fill: parent
    z: 10
    focus: true

    function entry_available(entry) {
        if (!entry)
            return false;
        if (entry.idStr === "restart" && !root.can_restart)
            return false;
        if (entry.idStr === "multiplayer" && root.mods_active)
            return false;
        if (entry.requiresSave && !root.has_continue_save)
            return false;
        return true;
    }

    function trigger_selection(index) {
        var m = menuModel.get(index);
        if (!entry_available(m))
            return;
        if (m.idStr === "resume")
            root.resume_requested();
        else if (m.idStr === "restart")
            root.restart_requested();
        else if (m.idStr === "abandon")
            root.abandon_requested();
        else if (m.idStr === "continue")
            root.continue_requested();
        else if (m.idStr === "skirmish")
            root.open_skirmish();
        else if (m.idStr === "missions")
            root.open_missions();
        else if (m.idStr === "campaign")
            root.open_campaign();
        else if (m.idStr === "tutorial")
            root.open_tutorial();
        else if (m.idStr === "help")
            root.open_help();
        else if (m.idStr === "objectives")
            root.open_objectives();
        else if (m.idStr === "save")
            root.save_game();
        else if (m.idStr === "load")
            root.load_save();
        else if (m.idStr === "replays")
            root.open_replays();
        else if (m.idStr === "mods")
            root.open_mods();
        else if (m.idStr === "multiplayer")
            root.open_multiplayer();
        else if (m.idStr === "settings")
            root.open_settings();
        else if (m.idStr === "credits")
            root.open_credits();
        else if (m.idStr === "exit")
            root.exit_requested();
    }

    function move_selection(direction) {
        var next = commandList.currentIndex + direction;
        while (next >= 0 && next < menuModel.count) {
            if (entry_available(menuModel.get(next))) {
                commandList.currentIndex = next;
                if (typeof game !== "undefined")
                    UiAudio.play_hover(game.audio_system);
                return;
            }
            next += direction;
        }
    }

    Keys.onPressed: function (event) {
        if (event.key === Qt.Key_Down) {
            move_selection(1);
            event.accepted = true;
        } else if (event.key === Qt.Key_Up) {
            move_selection(-1);
            event.accepted = true;
        } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
            if (typeof game !== "undefined")
                UiAudio.play_click(game.audio_system);
            trigger_selection(commandList.currentIndex);
            event.accepted = true;
        } else if (event.key === Qt.Key_Escape) {
            if (root.game_started) {
                if (typeof game !== "undefined")
                    UiAudio.play_back(game.audio_system);
                root.resume_requested();
                event.accepted = true;
            }
        }
    }

    readonly property var front_menu_order: ["continue", "skirmish", "multiplayer", "missions", "campaign", "tutorial", "load", "replays", "mods", "settings", "help", "credits", "exit"]
    // A match shared with others cannot be saved, loaded or restarted.
    readonly property var match_menu_order: root.networked ? ["resume", "objectives", "settings", "help", "abandon", "exit"] : ["resume", "objectives", "save", "load", "restart", "settings", "help", "abandon", "exit"]
    readonly property var leaves_battle: ["exit"]

    ListModel {
        id: menuCatalog

        ListElement {
            idStr: "resume"
            title: QT_TR_NOOP("Resume battle")
            subtitle: QT_TR_NOOP("Close this menu and carry on fighting")
            detail: QT_TR_NOOP("Battle")
            requiresSave: false
        }

        ListElement {
            idStr: "continue"
            title: QT_TR_NOOP("Continue")
            subtitle: QT_TR_NOOP("Resume from your latest save")
            detail: QT_TR_NOOP("Resume")
            requiresSave: true
        }

        ListElement {
            idStr: "skirmish"
            title: QT_TR_NOOP("Play Skirmish")
            subtitle: QT_TR_NOOP("Choose a battlefield and deploy your armies")
            detail: QT_TR_NOOP("Battle")
            requiresSave: false
        }

        ListElement {
            idStr: "missions"
            title: QT_TR_NOOP("Missions")
            subtitle: QT_TR_NOOP("Choose a standalone mission and complete its objectives")
            detail: QT_TR_NOOP("Detail")
            requiresSave: false
        }

        ListElement {
            idStr: "campaign"
            title: QT_TR_NOOP("Campaign")
            subtitle: QT_TR_NOOP("Fight the battles of the Second Punic War")
            detail: QT_TR_NOOP("War Map")
            requiresSave: false
        }

        ListElement {
            idStr: "multiplayer"
            title: QT_TR_NOOP("Multiplayer")
            subtitle: QT_TR_NOOP("Play against others over the network")
            detail: QT_TR_NOOP("Network")
            requiresSave: false
        }

        ListElement {
            idStr: "replays"
            title: QT_TR_NOOP("Replays")
            subtitle: QT_TR_NOOP("Watch your recorded matches")
            detail: QT_TR_NOOP("Library")
            requiresSave: false
        }

        ListElement {
            idStr: "tutorial"
            title: QT_TR_NOOP("Tutorial")
            subtitle: QT_TR_NOOP("Learn to command your troops in a guided battle")
            detail: QT_TR_NOOP("Training")
            requiresSave: false
        }

        ListElement {
            idStr: "objectives"
            title: QT_TR_NOOP("Objectives")
            subtitle: QT_TR_NOOP("Review active orders")
            detail: QT_TR_NOOP("Orders")
            requiresSave: false
        }

        ListElement {
            idStr: "save"
            title: QT_TR_NOOP("Save Game")
            subtitle: QT_TR_NOOP("Save your progress in this battle")
            detail: QT_TR_NOOP("Archive")
            requiresSave: false
        }

        ListElement {
            idStr: "load"
            title: QT_TR_NOOP("Load Game")
            subtitle: QT_TR_NOOP("Choose a saved game to resume")
            detail: QT_TR_NOOP("Return")
            requiresSave: false
        }

        ListElement {
            idStr: "restart"
            title: QT_TR_NOOP("Restart Battle")
            subtitle: QT_TR_NOOP("Restart this battle from the beginning")
            detail: QT_TR_NOOP("Again")
            requiresSave: false
        }

        ListElement {
            idStr: "mods"
            title: ""
            subtitle: ""
            detail: ""
            requiresSave: false
        }

        ListElement {
            idStr: "settings"
            title: QT_TR_NOOP("Settings")
            subtitle: QT_TR_NOOP("Display, audio, and controls")
            detail: QT_TR_NOOP("Options")
            requiresSave: false
        }

        ListElement {
            idStr: "help"
            title: QT_TR_NOOP("Field Manual")
            subtitle: QT_TR_NOOP("How selection, economy, buildings and armies work")
            detail: QT_TR_NOOP("Help")
            requiresSave: false
        }

        ListElement {
            idStr: "credits"
            title: QT_TR_NOOP("Credits")
            subtitle: QT_TR_NOOP("Meet the contributors to Standard of Iron")
            detail: QT_TR_NOOP("Contributors")
            requiresSave: false
        }

        ListElement {
            idStr: "abandon"
            title: QT_TR_NOOP("Quit to Main Menu")
            subtitle: QT_TR_NOOP("Abandon this battle and return to the war table")
            detail: QT_TR_NOOP("Abandon")
            requiresSave: false
        }

        ListElement {
            idStr: "exit"
            title: QT_TR_NOOP("Exit")
            subtitle: QT_TR_NOOP("Leave the war table")
            detail: QT_TR_NOOP("Retire")
            requiresSave: false
        }
    }

    ListModel {
        id: menuModel
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        hoverEnabled: true
        onWheel: wheel => wheel.accepted = true
    }

    Rectangle {
        objectName: "mainMenuBase"

        anchors.fill: parent
        color: root.ink
        opacity: root.game_started ? 0.42 : 1
    }

    Item {
        objectName: "mainMenuBackdrop"

        anchors.fill: parent
        clip: true
        visible: !root.game_started && !Design.Theme.highContrast

        Item {
            id: backdrop

            property int shown: Math.floor(Math.random() * StyleGuide.backdrops.length)

            anchors.centerIn: parent
            width: parent.width
            height: parent.height

            Timer {
                interval: 16000
                running: root.ambient_motion
                repeat: true
                onTriggered: backdrop.shown = (backdrop.shown + 1) % StyleGuide.backdrops.length
            }

            Repeater {
                model: StyleGuide.backdrops

                Image {
                    required property int index
                    required property string modelData

                    anchors.fill: parent
                    source: modelData
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    smooth: true
                    mipmap: false
                    opacity: index === backdrop.shown ? 1 : 0

                    Behavior on opacity  {
                        NumberAnimation {
                            duration: 2400
                            easing.type: Easing.InOutSine
                        }
                    }
                }
            }

            SequentialAnimation on scale  {
                running: root.ambient_motion
                loops: Animation.Infinite

                NumberAnimation {
                    from: 1
                    to: 1.05
                    duration: 24000
                    easing.type: Easing.InOutSine
                }

                NumberAnimation {
                    from: 1.05
                    to: 1
                    duration: 24000
                    easing.type: Easing.InOutSine
                }
            }
        }
    }

    Rectangle {
        objectName: "mainMenuScrimHorizontal"
        anchors.fill: parent
        transform: Scale {
            origin.x: root.width / 2
            xScale: root.LayoutMirroring.enabled ? -1 : 1
        }
        gradient: Gradient {
            orientation: Gradient.Horizontal

            GradientStop {
                position: 0
                color: Qt.alpha(root.ink, 0.86)
            }

            GradientStop {
                position: root.compact ? 0.75 : 0.29
                color: Qt.alpha(root.ink, root.game_started || Design.Theme.highContrast ? 0.99 : 0.86)
            }

            GradientStop {
                position: root.compact ? 0.92 : 0.60
                color: Qt.alpha(root.ink, root.compact || root.game_started ? 0.62 : 0.04)
            }

            GradientStop {
                position: 1
                color: Qt.alpha(root.ink, 0.08)
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop {
                position: 0
                color: Qt.alpha(root.ink, 0.17)
            }

            GradientStop {
                position: 0.34
                color: Qt.alpha(root.ink, 0.00)
            }

            GradientStop {
                position: 0.62
                color: Qt.alpha(root.ink, 0.12)
            }

            GradientStop {
                position: 1
                color: Qt.alpha(root.ink, 0.97)
            }
        }
    }

    Canvas {
        id: vignette

        anchors.fill: parent
        onPaint: {
            var ctx = getContext("2d");
            ctx.clearRect(0, 0, width, height);
            var grad = ctx.createRadialGradient(width * 0.5, height * 0.48, Math.min(width, height) * 0.24, width * 0.5, height * 0.48, Math.max(width, height) * 0.76);
            grad.addColorStop(0, "rgba(11,8,6,0)");
            grad.addColorStop(0.58, "rgba(11,8,6,0.12)");
            grad.addColorStop(1, "rgba(11,8,6,0.55)");
            ctx.fillStyle = grad;
            ctx.fillRect(0, 0, width, height);
        }
        Component.onCompleted: requestPaint()
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
    }

    RowLayout {
        id: stage

        anchors.fill: parent
        anchors.leftMargin: root.side_margin
        anchors.rightMargin: root.side_margin
        anchors.topMargin: root.top_margin
        anchors.bottomMargin: root.top_margin
        spacing: root.compact ? 0 : Math.max(28, root.width * 0.04)

        ColumnLayout {
            id: commandColumn

            Layout.fillHeight: true
            Layout.preferredWidth: root.compact ? stage.width : root.command_width
            Layout.maximumWidth: root.compact ? stage.width : root.command_width
            spacing: root.short_screen ? 12 : Math.min(24, root.height * 0.024)

            Item {
                id: titleBlock

                Layout.fillWidth: true
                Layout.preferredHeight: (root.narrow || root.short_screen) ? 98 : 124

                Column {
                    id: titleStack

                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: root.short_screen || root.narrow ? 6 : 12
                    opacity: 0

                    transform: Translate {
                        id: titleSlide

                        x: -26
                    }

                    Design.IronHeading {
                        objectName: "mainMenuTitle"
                        anchors.left: parent.left
                        width: parent.width
                        text: qsTr("STANDARD OF IRON")
                        pixelSize: Design.Typography.display((root.narrow || root.short_screen) ? 38 : 48)
                        padding: Math.round(pixelSize * 0.42)
                    }

                    Text {
                        width: parent.width
                        text: qsTr("Rome and Carthage at the edge of empire")
                        horizontalAlignment: Text.AlignLeft
                        color: Design.Theme.textSecondary
                        font.family: Design.Typography.family
                        font.italic: true
                        font.pixelSize: root.narrow ? Design.Typography.label : Design.Typography.bodyLarge
                        elide: Text.ElideRight
                        maximumLineCount: 1
                    }
                }

                ParallelAnimation {
                    running: true

                    NumberAnimation {
                        target: titleStack
                        property: "opacity"
                        from: 0
                        to: 1
                        duration: Design.Motion.cinematic
                        easing.type: Easing.OutCubic
                    }

                    NumberAnimation {
                        target: titleSlide
                        property: "x"
                        from: -26
                        to: 0
                        duration: Design.Motion.cinematic
                        easing.type: Easing.OutCubic
                    }
                }
            }

            ListView {
                id: commandList

                Layout.fillWidth: true
                Layout.fillHeight: true
                model: menuModel
                currentIndex: 0

                function select_first_available() {
                    for (var i = 0; i < menuModel.count; ++i) {
                        if (root.entry_available(menuModel.get(i))) {
                            currentIndex = i;
                            return;
                        }
                    }
                }

                Component.onCompleted: {
                    root.rebuild_menu();
                    var tutorial_index = root.tutorial_pending ? root.index_of_entry("tutorial") : -1;
                    if (tutorial_index >= 0)
                        commandList.currentIndex = tutorial_index;
                    else
                        select_first_available();
                }
                readonly property int gutter: menuScrollBar.overflowing ? menuScrollBar.thickness + 6 : 0

                spacing: root.command_row_spacing
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                interactive: contentHeight > height

                section.property: "section"
                section.criteria: ViewSection.FullString
                section.delegate: Item {
                    required property string section

                    width: commandList.width - commandList.gutter
                    height: section === "utility" ? root.section_height : 0

                    Design.IronRule {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        visible: section === "utility"
                        strong: false
                    }
                }

                ScrollBar.vertical: Design.IronScrollBar {
                    id: menuScrollBar

                    objectName: "mainMenuScrollBar"
                }
                highlightFollowsCurrentItem: true
                highlightMoveDuration: 0
                onCurrentIndexChanged: commandList.positionViewAtIndex(commandList.currentIndex, ListView.Contain)

                delegate: Item {
                    id: commandItem

                    required property int index
                    required property string idStr
                    required property string title
                    required property string subtitle
                    required property string detail
                    required property bool requiresSave
                    required property string section

                    readonly property bool is_primary_tier: section === "play"
                    readonly property bool item_enabled: root.entry_available({
                            "idStr": idStr,
                            "requiresSave": requiresSave
                        })
                    readonly property bool selected: ListView.isCurrentItem && item_enabled
                    readonly property bool hovered: menuMouse.containsMouse && item_enabled
                    readonly property bool pressed: menuMouse.pressed && item_enabled
                    readonly property bool recommends_tutorial: idStr === "tutorial" && root.tutorial_pending
                    readonly property bool mods_warning: idStr === "mods" && root.mods_error.length > 0
                    readonly property bool blocked_by_mods: idStr === "multiplayer" && root.mods_active
                    readonly property bool show_description: (commandItem.selected || commandItem.blocked_by_mods) && is_primary_tier && height >= 44
                    readonly property bool tight_description: show_description && height < 52

                    width: commandList.width - commandList.gutter
                    height: is_primary_tier ? root.command_row_height : root.utility_row_height
                    opacity: item_enabled ? 1 : 0.52

                    Behavior on height  {
                        NumberAnimation {
                            duration: Design.Motion.fast
                            easing.type: Easing.OutCubic
                        }
                    }

                    Item {
                        id: rowBody

                        anchors.fill: parent
                        opacity: 0
                        scale: commandItem.pressed ? 0.985 : 1

                        Behavior on scale  {
                            NumberAnimation {
                                duration: Design.Motion.fast
                            }
                        }

                        transform: Translate {
                            id: rowSlide

                            x: 30
                        }

                        Design.IronRowFace {
                            anchors.fill: parent
                            visible: commandItem.selected || commandItem.hovered
                            selected: commandItem.selected
                            hovered: commandItem.hovered
                            pressed: commandItem.pressed
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 16
                            anchors.topMargin: 2
                            anchors.bottomMargin: 2
                            spacing: 10

                            Item {
                                Layout.preferredWidth: commandItem.is_primary_tier ? 22 : 18
                                Layout.preferredHeight: 16
                                Layout.alignment: Qt.AlignVCenter

                                Design.IronHedera {
                                    anchors.centerIn: parent
                                    width: parent.width
                                    height: Math.round(width * 0.74)
                                    visible: commandItem.selected
                                    color: Design.Theme.accent
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                spacing: 0

                                Item {
                                    Layout.fillHeight: true
                                }

                                Text {
                                    Layout.fillWidth: true
                                    text: commandItem.idStr === "mods" ? root.mod_labels.title : qsTr(commandItem.title)
                                    color: commandItem.selected ? Design.Theme.focus : (commandItem.is_primary_tier ? Design.Theme.textPrimary : Design.Theme.textSecondary)
                                    style: commandItem.selected ? Text.Sunken : Text.Normal
                                    styleColor: Qt.rgba(0, 0, 0, 0.85)
                                    font.family: Design.Typography.displayFamily
                                    font.pixelSize: commandItem.is_primary_tier ? (root.narrow || root.command_row_height < 56 ? Design.Typography.bodyLarge : Design.Typography.subheading) : Design.Typography.body
                                    font.bold: true
                                    elide: Text.ElideRight
                                    maximumLineCount: 1
                                }

                                Text {
                                    Layout.fillWidth: true
                                    objectName: "menuCommandDescription"
                                    visible: commandItem.show_description
                                    text: commandItem.blocked_by_mods ? root.mod_labels.blocked : commandItem.idStr === "continue" && root.continue_label !== "" ? root.continue_label : qsTr(commandItem.subtitle)
                                    color: commandItem.selected ? Design.Theme.textPrimary : Design.Theme.textSecondary
                                    font.family: Design.Typography.family
                                    font.italic: true
                                    font.pixelSize: root.narrow || commandItem.height < 56 ? Design.Typography.caption : Design.Typography.label
                                    elide: Text.ElideRight
                                    maximumLineCount: 1
                                }

                                Item {
                                    Layout.fillHeight: true
                                }
                            }

                            // Only the advice that matters gets a word at the end of
                            // the line; the rest of the commands need no tag.
                            Text {
                                Layout.alignment: Qt.AlignVCenter
                                visible: commandItem.recommends_tutorial || commandItem.mods_warning || (commandItem.blocked_by_mods && !commandItem.show_description)
                                text: commandItem.mods_warning ? Design.Icons.warning : commandItem.blocked_by_mods ? root.mod_labels.title : qsTr("Start here")
                                color: commandItem.mods_warning ? Design.Theme.warning : Design.Theme.accent
                                font.family: Design.Typography.displayFamily
                                font.italic: false
                                font.bold: true
                                font.pixelSize: Design.Typography.label
                            }
                        }
                    }

                    SequentialAnimation {
                        running: true

                        PauseAnimation {
                            duration: Design.Motion.reducedMotion ? 0 : 40 + commandItem.index * 26
                        }

                        ParallelAnimation {
                            NumberAnimation {
                                target: rowBody
                                property: "opacity"
                                from: 0
                                to: 1
                                duration: Design.Motion.deliberate
                                easing.type: Easing.OutCubic
                            }

                            NumberAnimation {
                                target: rowSlide
                                property: "x"
                                from: 30
                                to: 0
                                duration: Design.Motion.cinematic
                                easing.type: Easing.OutCubic
                            }
                        }
                    }

                    MouseArea {
                        id: menuMouse

                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton
                        cursorShape: commandItem.item_enabled ? Qt.PointingHandCursor : Qt.ForbiddenCursor
                        ToolTip.visible: commandItem.blocked_by_mods && containsMouse
                        ToolTip.text: root.mod_labels.blocked
                        ToolTip.delay: Design.Metrics.tooltipDelay
                        onEntered: {
                            if (commandItem.item_enabled) {
                                commandList.currentIndex = commandItem.index;
                                if (typeof game !== "undefined")
                                    UiAudio.play_hover(game.audio_system);
                            }
                        }
                        onClicked: {
                            if (typeof game === "undefined") {
                                if (commandItem.item_enabled)
                                    root.trigger_selection(commandItem.index);
                                return;
                            }
                            if (!commandItem.item_enabled) {
                                UiAudio.play_error(game.audio_system);
                                return;
                            }
                            UiAudio.play_click(game.audio_system);
                            root.trigger_selection(commandItem.index);
                        }
                    }
                }
            }

            RowLayout {
                id: hintRow

                readonly property bool stacked: root.game_started && width < 400

                Layout.minimumWidth: 0
                Layout.fillWidth: true
                Layout.preferredHeight: stacked ? 40 : 20
                spacing: stacked ? 10 : 16

                Repeater {
                    model: root.game_started ? ["navigate", "confirm", "resume"] : ["navigate", "confirm"]

                    delegate: Design.IronKeyHint {
                        required property string modelData

                        Layout.maximumWidth: implicitWidth
                        stacked: hintRow.stacked
                        key: modelData === "navigate" ? "↑ ↓" : (modelData === "confirm" ? qsTr("Enter") : qsTr("Esc"))
                        action: modelData === "navigate" ? qsTr("Navigate") : (modelData === "confirm" ? qsTr("Confirm") : qsTr("Resume battle"))
                    }
                }

                Item {
                    Layout.fillWidth: true
                }
            }
        }

        Item {
            id: visualColumn

            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: !root.compact && !root.game_started

            ColumnLayout {
                anchors.fill: parent
                spacing: 0
                opacity: 0

                // Leave the battlefield visible above the two commanders.
                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                }

                Text {
                    Layout.fillWidth: true
                    Layout.topMargin: 12
                    text: qsTr("SECOND PUNIC WAR")
                    color: Design.Theme.textPrimary
                    style: Text.Raised
                    styleColor: root.ink
                    font.family: Design.Typography.titleFamily
                    font.capitalization: Font.AllUppercase
                    font.hintingPreference: Design.Typography.titleHinting
                    font.kerning: true
                    font.pixelSize: Design.Typography.heading
                    font.bold: true
                    font.letterSpacing: Design.Typography.trackingTitle
                    fontSizeMode: Text.HorizontalFit
                    minimumPixelSize: Design.Typography.caption
                    horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }

                Item {
                    Layout.fillWidth: true
                    Layout.topMargin: 5
                    implicitHeight: taglineText.implicitHeight + 8

                    Rectangle {
                        objectName: "mainMenuTaglineScrim"
                        anchors.centerIn: parent
                        width: Math.min(parent.width, taglineText.contentWidth + 48)
                        height: parent.height
                        color: Qt.alpha(root.ink, 0.74)
                    }

                    Text {
                        id: taglineText

                        objectName: "mainMenuTagline"
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.leftMargin: 14
                        anchors.rightMargin: 14
                        text: qsTr("Legions, war elephants, walled towns, and contested supply lines")
                        color: Design.Theme.textPrimary
                        font.family: Design.Typography.family
                        font.italic: true
                        font.pixelSize: Design.Typography.label
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        maximumLineCount: 3
                        elide: Text.ElideRight
                    }
                }

                GridLayout {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.fillWidth: true
                    Layout.maximumWidth: 550
                    Layout.topMargin: 22
                    columns: visualColumn.width < 290 ? 1 : 2
                    columnSpacing: 14
                    rowSpacing: 8

                    Repeater {
                        model: ["hannibal", "scipio"]

                        delegate: Rectangle {
                            id: plaque

                            required property string modelData

                            readonly property bool carthaginian: modelData === "hannibal"
                            readonly property bool hovered: plaqueMouse.containsMouse

                            objectName: "mainMenuHeroPlaque_" + modelData
                            Layout.fillWidth: true
                            Layout.preferredWidth: 268
                            Layout.preferredHeight: 82
                            color: "transparent"
                            Accessible.role: Accessible.Button
                            Accessible.name: plaque.carthaginian ? qsTr("March with Hannibal Barca on The Barcid Road") : qsTr("Command Scipio's legions in a skirmish")

                            function activate() {
                                if (typeof game !== "undefined")
                                    UiAudio.play_click(game.audio_system);
                                root.open_commander(plaque.modelData);
                            }

                            MouseArea {
                                id: plaqueMouse

                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onEntered: {
                                    if (typeof game !== "undefined")
                                        UiAudio.play_hover(game.audio_system);
                                }
                                onClicked: plaque.activate()
                            }

                            ToolTip.visible: plaque.hovered
                            ToolTip.delay: 450
                            ToolTip.text: plaque.Accessible.name

                            Rectangle {
                                anchors.fill: parent
                                color: Qt.alpha(root.ink, 0.73)
                            }

                            Design.IronRowFace {
                                anchors.fill: parent
                                hovered: plaque.hovered
                                pressed: plaqueMouse.pressed
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.margins: 10
                                spacing: 10

                                Rectangle {
                                    Layout.preferredWidth: Math.max(40, Math.min(58, plaque.width - 150))
                                    Layout.preferredHeight: Layout.preferredWidth
                                    visible: plaque.width >= 190
                                    color: root.ink

                                    Image {
                                        id: portrait

                                        anchors.fill: parent
                                        source: "qrc:/assets/visuals/" + plaque.modelData + ".png"
                                        fillMode: Image.PreserveAspectCrop
                                        smooth: true
                                        mipmap: false
                                    }
                                }

                                Column {
                                    Layout.fillWidth: true
                                    spacing: 4

                                    Text {
                                        width: parent.width
                                        text: plaque.carthaginian ? qsTr("Hannibal Barca") : qsTr("Scipio Africanus")
                                        color: Design.Theme.textPrimary
                                        font.family: Design.Typography.displayFamily
                                        font.pixelSize: Design.Typography.body
                                        font.bold: true
                                        elide: Text.ElideRight
                                        maximumLineCount: 1
                                    }

                                    Text {
                                        width: parent.width
                                        text: plaque.carthaginian ? qsTr("March the campaign") : qsTr("Fight a skirmish")
                                        color: plaque.hovered ? Design.Theme.accent : Design.Theme.textSecondary
                                        font.family: Design.Typography.family
                                        font.italic: true
                                        font.pixelSize: Design.Typography.label
                                        elide: Text.ElideRight
                                        maximumLineCount: 1
                                    }
                                }

                                Image {
                                    Layout.preferredWidth: 24
                                    Layout.preferredHeight: 24
                                    visible: plaque.width >= 250
                                    source: plaque.carthaginian ? "qrc:/assets/visuals/emblems/cartaghe.png" : "qrc:/assets/visuals/emblems/rome.png"
                                    fillMode: Image.PreserveAspectFit
                                    smooth: true
                                    mipmap: false
                                    opacity: 0.9
                                }
                            }
                        }
                    }
                }

                Item {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 8
                }

                NumberAnimation on opacity  {
                    running: true
                    from: 0
                    to: 1
                    duration: Design.Motion.cinematic
                    easing.type: Easing.OutCubic
                }
            }
        }
    }

    Text {
        objectName: "mainMenuVersionLabel"

        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.rightMargin: root.compact ? root.side_margin : 14
        anchors.bottomMargin: root.compact ? root.top_margin : 8
        text: "v" + Qt.application.version
        color: Theme.textDim
        font.pixelSize: Design.Typography.caption
        font.letterSpacing: 0.8
        opacity: 0.8
        z: 12
    }
}
