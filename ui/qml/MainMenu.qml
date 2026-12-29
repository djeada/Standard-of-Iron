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
    property string battleDuration: ""

    Timer {
        interval: 1000
        repeat: true
        triggeredOnStart: true
        running: root.visible && root.game_started
        onTriggered: {
            if (typeof game === "undefined" || !game || !game.setup || !game.setup.elapsed_match_seconds)
                return;
            const elapsed = Math.floor(game.setup.elapsed_match_seconds());
            if (elapsed < 0)
                return;
            root.battleDuration = qsTr("Time played %1:%2").arg(Math.floor(elapsed / 60)).arg(("0" + elapsed % 60).slice(-2));
        }
    }
    property bool networked: false
    property bool mods_active: false
    property string mods_error: ""
    readonly property var mod_labels: ModLabels.forLanguage(typeof language_manager !== "undefined" ? language_manager.current_language : "en")
    readonly property bool compact: width < 820
    readonly property bool narrow: width < 620
    readonly property bool short_screen: height < 800
    readonly property int side_margin: Math.max(24, Math.min(72, width * 0.058))
    readonly property int top_margin: Math.max(16, Math.min(54, height * (root.short_screen ? 0.034 : 0.054)))
    readonly property int command_width: root.compact ? width - side_margin * 2 : Math.min(560, Math.max(440, width * 0.32))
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
        color: Design.Theme.night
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

    // The words stand in the painting itself, where the smoke of the camp lies thickest.
    Rectangle {
        readonly property real reach: root.compact ? 1 : Math.min(1, (stage.anchors.leftMargin + commandColumn.width) * 1.75 / root.width)

        objectName: "mainMenuSmoke"
        x: root.LayoutMirroring.enabled ? root.width - width : 0
        width: root.width * reach
        height: root.height
        transform: Scale {
            origin.x: root.width * (root.compact ? 0.5 : Math.min(0.5, (stage.anchors.leftMargin + commandColumn.width) * 0.875 / root.width))
            xScale: root.LayoutMirroring.enabled ? -1 : 1
        }
        gradient: Gradient {
            orientation: Gradient.Horizontal

            GradientStop {
                position: 0
                color: Qt.alpha(Design.Theme.night, 0.84)
            }

            GradientStop {
                position: 0.42
                color: Qt.alpha(Design.Theme.night, 0.72)
            }

            GradientStop {
                position: 0.72
                color: Qt.alpha(Design.Theme.night, root.compact ? 0.66 : 0.3)
            }

            GradientStop {
                position: 1
                color: Qt.alpha(Design.Theme.night, root.compact ? 0.6 : 0)
            }
        }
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
                        color: Design.Theme.limewash
                        pixelSize: Design.Typography.display((root.narrow || root.short_screen) ? 38 : 48)
                        padding: Math.round(pixelSize * 0.42)
                    }

                    Text {
                        width: parent.width
                        text: qsTr("Rome and Carthage at the edge of empire")
                        horizontalAlignment: Text.AlignLeft
                        color: Design.Theme.limewashMuted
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

                        Design.IronStroke {
                            anchors.fill: parent
                            visible: commandItem.selected || commandItem.hovered
                            taper: !commandItem.selected
                            color: !commandItem.selected ? Qt.alpha(Design.Theme.limewash, 0.14) : commandItem.pressed ? Qt.darker(Design.Theme.pigment, 1.25) : Design.Theme.pigment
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
                                    color: Design.Theme.limewash
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                spacing: 0

                                Item {
                                    Layout.fillHeight: true
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    Layout.topMargin: commandItem.tight_description ? -3 : 0
                                    spacing: 10

                                    Text {
                                        Layout.fillWidth: true
                                        text: commandItem.idStr === "mods" ? root.mod_labels.title : qsTr(commandItem.title)
                                        color: commandItem.selected || commandItem.is_primary_tier ? Design.Theme.limewash : Design.Theme.limewashMuted
                                        font.family: Design.Typography.displayFamily
                                        font.pixelSize: commandItem.is_primary_tier ? (root.narrow || root.command_row_height < 56 ? Design.Typography.bodyLarge : Design.Typography.subheading) : Design.Typography.body
                                        font.bold: true
                                        elide: Text.ElideRight
                                        maximumLineCount: 1
                                    }

                                    // Only the advice that matters gets a word at the end of
                                    // the line; the rest of the commands need no tag.
                                    Text {
                                        Layout.alignment: Qt.AlignVCenter
                                        visible: commandItem.recommends_tutorial || commandItem.mods_warning || (commandItem.blocked_by_mods && !commandItem.show_description)
                                        text: commandItem.mods_warning ? Design.Icons.warning : commandItem.blocked_by_mods ? root.mod_labels.title : qsTr("Start here")
                                        color: Design.Theme.ochre
                                        font.family: Design.Typography.displayFamily
                                        font.italic: false
                                        font.bold: true
                                        font.pixelSize: Design.Typography.label
                                    }
                                }

                                Text {
                                    Layout.fillWidth: true
                                    objectName: "menuCommandDescription"
                                    visible: commandItem.show_description
                                    text: commandItem.idStr === "resume" && root.battleDuration ? root.battleDuration : commandItem.blocked_by_mods ? root.mod_labels.blocked : commandItem.idStr === "continue" && root.continue_label !== "" ? root.continue_label : qsTr(commandItem.subtitle)
                                    color: commandItem.selected ? Design.Theme.limewash : Design.Theme.limewashMuted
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
                        lime: true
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
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: !root.compact
        }
    }

    // The two who fight the war, each on a stone of his own people.
    Row {
        id: captains

        readonly property real unit: WallStyle.unit_for(root.height)

        anchors.bottom: parent.bottom
        anchors.right: parent.right
        anchors.rightMargin: root.side_margin
        visible: !root.compact && !root.game_started

        WallEnd {
            anchors.bottom: parent.bottom
            leftward: true
            unit: captains.unit
            nation: "carthage"
        }

        Repeater {
            model: ["hannibal", "scipio"]

            delegate: WallStone {
                id: captain

                required property string modelData
                required property int index
                readonly property bool carthaginian: modelData === "hannibal"

                objectName: "mainMenuCaptain_" + modelData
                unit: captains.unit
                nation: carthaginian ? "carthage" : "roman_republic"
                pattern: index
                least_width: 250
                words: carthaginian ? qsTr("Hannibal Barca") : qsTr("Scipio Africanus")
                small_words: carthaginian ? qsTr("March the campaign") : qsTr("Fight a skirmish")
                about: carthaginian ? qsTr("March with Hannibal Barca on The Barcid Road") : qsTr("Command Scipio's legions in a skirmish")
                tooltip.summary: about
                onLitChanged: {
                    if (lit && typeof game !== "undefined")
                        UiAudio.play_hover(game.audio_system);
                }
                onTaken: {
                    if (typeof game !== "undefined")
                        UiAudio.play_click(game.audio_system);
                    root.open_commander(captain.modelData);
                }

                Miniature {
                    x: -width / 2
                    y: below_feet - height
                    picture: WallStyle.figure(captain.carthaginian ? "carthage_sword_commander" : "roman_veteran_consul")
                    nation: captain.nation
                    unit: captains.unit * 1.25
                }
            }
        }

        WallEnd {
            anchors.bottom: parent.bottom
            unit: captains.unit
            nation: "roman_republic"
        }
    }

    Text {
        objectName: "mainMenuVersionLabel"

        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.rightMargin: root.compact ? root.side_margin : 14
        anchors.bottomMargin: root.compact ? root.top_margin : 8
        text: "v" + Qt.application.version
        color: Design.Theme.limewash
        style: Text.Outline
        styleColor: Design.Theme.limewashEdge
        font.pixelSize: Design.Typography.caption
        font.letterSpacing: 0.8
        opacity: 0.8
        z: 12
    }
}
