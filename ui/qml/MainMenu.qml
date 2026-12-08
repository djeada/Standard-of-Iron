import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import StandardOfIron 1.0
import StandardOfIron.Core 1.0 as Core
import StandardOfIron.Design 1.0 as Design
import "ui_audio.js" as UiAudio
import StandardOfIron.Core 1.0

Item {
    id: root

    property bool game_started: false
    property bool networked: false
    readonly property bool compact: width < 820
    readonly property bool narrow: width < 620
    readonly property bool short_screen: height < 760
    readonly property int side_margin: Math.max(24, Math.min(72, width * 0.058))
    readonly property int top_margin: Math.max(20, Math.min(54, height * 0.058))
    readonly property int command_width: root.compact ? width - side_margin * 2 : Math.min(600, Math.max(460, width * 0.40))
    readonly property var hs: StyleGuide.historical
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
    readonly property int command_row_spacing: commandList.height < 560 ? 4 : 7
    readonly property real weighted_slots: primary_count + utility_count * 0.68
    readonly property int available_rows_height: Math.max(200, commandList.height - 54 - command_row_spacing * Math.max(0, menuModel.count - 1))
    readonly property int command_row_height: Math.max(46, Math.min(root.narrow ? 56 : 62, Math.floor(available_rows_height / Math.max(1, weighted_slots))))
    readonly property int utility_row_height: Math.max(32, Math.min(40, Math.floor(command_row_height * 0.66)))
    readonly property int primary_seal_size: root.narrow ? 28 : 36
    readonly property int utility_seal_size: Math.min(utility_row_height - 4, 30)
    // Every seal shares the size at which the widest numeral fits the smallest one.
    readonly property int seal_font_size: {
        var widest = 1;
        for (var i = 0; i < menuModel.count; ++i)
            widest = Math.max(widest, sealMetrics.advanceWidth(Design.Numerals.ordinal(i)));
        var fitting = Math.floor(sealMetrics.font.pixelSize * (utility_seal_size - 5) / widest);
        return Math.min(sealMetrics.font.pixelSize, fitting);
    }
    property bool tutorial_started: false
    property bool can_restart: false
    readonly property bool tutorial_pending: !Core.UiPreferences.tutorialCompleted && !root.tutorial_started && !root.game_started

    readonly property bool ambient_motion: root.visible && Design.Motion.allowAmbientLoops && Qt.application.state === Qt.ApplicationActive
    readonly property color ink: "#0B0806"
    readonly property color bronze: hs.bronze

    FontMetrics {
        id: sealMetrics

        font.family: Design.Typography.displayFamily
        font.pixelSize: root.narrow ? Design.Typography.caption : Design.Typography.label
        font.bold: true
    }

    component LaurelRule: Canvas {
        readonly property color metal: Design.Theme.accent
        readonly property color highlight: Design.Theme.focus

        onMetalChanged: requestPaint()
        onHighlightChanged: requestPaint()
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onPaint: {
            var ctx = getContext("2d");
            ctx.reset();
            var half = Math.floor(width / 2);
            ctx.translate(half, Math.floor(height / 2) + 0.5);
            // Mirror a single sprig and taper the engraved rule towards each edge.
            for (var side = 0; side < 2; ++side) {
                ctx.scale(-1, 1);
                var fade = ctx.createLinearGradient(0, 0, half, 0);
                fade.addColorStop(0, highlight);
                fade.addColorStop(1, "transparent");
                ctx.fillStyle = fade;
                ctx.fillRect(9, -0.5, Math.max(0, half - 9), 1);
                ctx.fillStyle = metal;
                for (var leaf = 0; leaf < 5; ++leaf) {
                    var x = 10 + 9 * leaf;
                    var tip = 7 - leaf * 0.7;
                    for (var sign = -1; sign <= 1; sign += 2) {
                        ctx.beginPath();
                        ctx.moveTo(x, 0);
                        ctx.quadraticCurveTo(x + 3, sign * tip, x + 11, sign * tip);
                        ctx.quadraticCurveTo(x + 6, sign, x, 0);
                        ctx.fill();
                    }
                }
            }
            ctx.rotate(Math.PI / 4);
            ctx.strokeStyle = highlight;
            ctx.strokeRect(-4, -4, 8, 8);
            ctx.fillRect(-2, -2, 4, 4);
        }
    }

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
                        "accent": entry.accent,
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
    signal open_multiplayer
    signal open_campaign
    signal open_tutorial
    signal open_help
    signal open_objectives
    signal open_settings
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
        else if (m.idStr === "multiplayer")
            root.open_multiplayer();
        else if (m.idStr === "settings")
            root.open_settings();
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

    readonly property var front_menu_order: ["continue", "skirmish", "multiplayer", "missions", "campaign", "tutorial", "load", "replays", "settings", "help", "exit"]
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
            accent: "#D9A657"
        }

        ListElement {
            idStr: "continue"
            title: QT_TR_NOOP("Continue")
            subtitle: QT_TR_NOOP("Return to the most recent save")
            detail: QT_TR_NOOP("Resume")
            requiresSave: true
            accent: "#D9A657"
        }

        ListElement {
            idStr: "skirmish"
            title: QT_TR_NOOP("Play Skirmish")
            subtitle: QT_TR_NOOP("Choose the field and deploy armies")
            detail: QT_TR_NOOP("Battle")
            requiresSave: false
            accent: "#8E2520"
        }

        ListElement {
            idStr: "missions"
            title: QT_TR_NOOP("Missions")
            subtitle: QT_TR_NOOP("One small field, one order to carry out")
            detail: QT_TR_NOOP("Detail")
            requiresSave: false
            accent: "#BA8B44"
        }

        ListElement {
            idStr: "campaign"
            title: QT_TR_NOOP("Campaign")
            subtitle: QT_TR_NOOP("March through the Second Punic War")
            detail: QT_TR_NOOP("War Map")
            requiresSave: false
            accent: "#D9A657"
        }

        ListElement {
            idStr: "multiplayer"
            title: QT_TR_NOOP("Multiplayer")
            subtitle: QT_TR_NOOP("Play against others over the network")
            detail: QT_TR_NOOP("Network")
            requiresSave: false
            accent: "#BA8B44"
        }

        ListElement {
            idStr: "replays"
            title: QT_TR_NOOP("Replays")
            subtitle: QT_TR_NOOP("Watch your recorded matches")
            detail: QT_TR_NOOP("Library")
            requiresSave: false
            accent: "#6E5536"
        }

        ListElement {
            idStr: "tutorial"
            title: QT_TR_NOOP("Tutorial")
            subtitle: QT_TR_NOOP("Learn to command in a guided first battle")
            detail: QT_TR_NOOP("Training")
            requiresSave: false
            accent: "#D9A657"
        }

        ListElement {
            idStr: "objectives"
            title: QT_TR_NOOP("Objectives")
            subtitle: QT_TR_NOOP("Review active orders")
            detail: QT_TR_NOOP("Orders")
            requiresSave: false
            accent: "#BA8B44"
        }

        ListElement {
            idStr: "save"
            title: QT_TR_NOOP("Save game")
            subtitle: QT_TR_NOOP("Record the current campaign state")
            detail: QT_TR_NOOP("Archive")
            requiresSave: false
            accent: "#6E5536"
        }

        ListElement {
            idStr: "load"
            title: QT_TR_NOOP("Load game")
            subtitle: QT_TR_NOOP("Return to a saved command")
            detail: QT_TR_NOOP("Return")
            requiresSave: false
            accent: "#6E5536"
        }

        ListElement {
            idStr: "restart"
            title: QT_TR_NOOP("Restart battle")
            subtitle: QT_TR_NOOP("Fight this battle again from the start")
            detail: QT_TR_NOOP("Again")
            requiresSave: false
            accent: "#6E5536"
        }

        ListElement {
            idStr: "settings"
            title: QT_TR_NOOP("Settings")
            subtitle: QT_TR_NOOP("Display, audio, and controls")
            detail: QT_TR_NOOP("Options")
            requiresSave: false
            accent: "#6E5536"
        }

        ListElement {
            idStr: "help"
            title: QT_TR_NOOP("Field Manual")
            subtitle: QT_TR_NOOP("How selection, economy, buildings and armies work")
            detail: QT_TR_NOOP("Help")
            requiresSave: false
            accent: "#6E5536"
        }

        ListElement {
            idStr: "abandon"
            title: QT_TR_NOOP("Quit to main menu")
            subtitle: QT_TR_NOOP("Abandon this battle and return to the war table")
            detail: QT_TR_NOOP("Abandon")
            requiresSave: false
            accent: "#8E2520"
        }

        ListElement {
            idStr: "exit"
            title: QT_TR_NOOP("Exit")
            subtitle: QT_TR_NOOP("Leave the war table")
            detail: QT_TR_NOOP("Retire")
            requiresSave: false
            accent: "#8E2520"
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
        visible: !root.game_started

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
                    mipmap: true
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
                color: "#DB0B0806"
            }

            GradientStop {
                position: root.compact ? 0.75 : 0.34
                color: "#C40B0806"
            }

            GradientStop {
                position: root.compact ? 0.92 : 0.62
                color: "#570B0806"
            }

            GradientStop {
                position: 1
                color: "#140B0806"
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop {
                position: 0
                color: "#800B0806"
            }

            GradientStop {
                position: 0.34
                color: "#000B0806"
            }

            GradientStop {
                position: 0.76
                color: "#400B0806"
            }

            GradientStop {
                position: 1
                color: "#D90B0806"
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

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 2
        transform: Scale {
            origin.x: root.width / 2
            xScale: root.LayoutMirroring.enabled ? -1 : 1
        }
        gradient: Gradient {
            orientation: Gradient.Horizontal

            GradientStop {
                position: 0
                color: Theme.accentBright
            }

            GradientStop {
                position: 0.55
                color: root.bronze
            }

            GradientStop {
                position: 1
                color: "#00000000"
            }
        }
        opacity: 0.9
    }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 1
        color: root.bronze
        opacity: 0.35
    }

    // Keep the command surface fixed while the painted landscape moves behind it.
    Rectangle {
        id: commandPanel

        readonly property int overhang: Math.min(24, root.side_margin - 7)

        x: stage.x + commandColumn.x - overhang
        y: stage.y - Math.min(24, root.top_margin - 5)
        width: commandColumn.width + 2 * overhang
        height: root.height - y * 2
        gradient: Gradient {
            GradientStop {
                position: 0
                color: Qt.alpha(Design.Theme.panelLeather, 0.94)
            }

            GradientStop {
                position: 0.22
                color: Qt.alpha(Design.Theme.panelIron, 0.93)
            }

            GradientStop {
                position: 0.85
                color: Qt.alpha(root.ink, 0.94)
            }

            GradientStop {
                position: 1
                color: Qt.alpha(Design.Theme.backgroundRaised, 0.96)
            }
        }

        Design.IronInlay {
            anchors.fill: parent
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
            spacing: Math.max(14, Math.min(26, root.height * 0.026))

            Item {
                id: titleBlock

                Layout.fillWidth: true
                Layout.preferredHeight: (root.narrow || root.short_screen) ? 120 : 156

                Column {
                    id: titleStack

                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: root.short_screen || root.narrow ? 3 : 6
                    opacity: 0

                    transform: Translate {
                        id: titleSlide

                        x: -26
                    }

                    Row {
                        anchors.horizontalCenter: parent.horizontalCenter
                        height: 30
                        spacing: root.narrow ? 6 : 11

                        Image {
                            anchors.verticalCenter: parent.verticalCenter
                            width: 28
                            height: 28
                            source: "qrc:/StandardOfIron/assets/visuals/emblems/rome.png"
                            fillMode: Image.PreserveAspectFit
                            smooth: true
                            mipmap: true
                        }

                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("SPQR")
                            color: Theme.accentBright
                            font.pixelSize: root.narrow ? Design.Typography.caption : Design.Typography.label
                            font.bold: true
                            font.family: Design.Typography.displayFamily
                            font.letterSpacing: root.narrow ? 1.5 : 3.2
                        }

                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            width: 1
                            height: 14
                            color: root.bronze
                            opacity: 0.7
                        }

                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("QART-HADAST")
                            color: Theme.accentBright
                            font.pixelSize: root.narrow ? Design.Typography.caption : Design.Typography.label
                            font.bold: true
                            font.family: Design.Typography.displayFamily
                            font.letterSpacing: root.narrow ? 1.5 : 3.2
                        }

                        Image {
                            anchors.verticalCenter: parent.verticalCenter
                            width: 28
                            height: 28
                            source: "qrc:/StandardOfIron/assets/visuals/emblems/cartaghe.png"
                            fillMode: Image.PreserveAspectFit
                            smooth: true
                            mipmap: true
                        }
                    }

                    Text {
                        width: parent.width
                        height: (root.narrow || root.short_screen) ? 44 : 62
                        text: qsTr("STANDARD OF IRON")
                        color: Design.Theme.textPrimary
                        style: Text.Raised
                        styleColor: root.ink
                        font.family: Design.Typography.titleFamily
                        font.capitalization: Font.AllUppercase
                        font.pixelSize: Design.Typography.display((root.narrow || root.short_screen) ? 42 : 54)
                        font.weight: Design.Typography.bold
                        font.hintingPreference: Design.Typography.titleHinting
                        font.kerning: true
                        font.letterSpacing: root.narrow ? Design.Typography.trackingTitle : Design.Typography.trackingHero
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        fontSizeMode: Text.HorizontalFit
                        minimumPixelSize: 16
                        elide: Text.ElideRight
                        maximumLineCount: 1
                    }

                    LaurelRule {
                        width: parent.width
                        height: 16
                    }

                    Text {
                        width: parent.width
                        text: qsTr("Rome and Carthage at the edge of empire")
                        horizontalAlignment: Text.AlignHCenter
                        color: Theme.textSubLite
                        font.pixelSize: root.narrow ? Design.Typography.caption : Design.Typography.label
                        font.letterSpacing: 0.8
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
                    height: section === "utility" ? 28 : 22

                    RowLayout {
                        anchors.fill: parent
                        anchors.topMargin: section === "utility" ? 8 : 2
                        anchors.bottomMargin: 2
                        spacing: 10

                        Text {
                            text: section === "play" ? (root.game_started ? qsTr("COMMAND") : qsTr("CAMPAIGN & BATTLE")) : qsTr("ARCHIVE & OPTIONS")
                            color: Design.Theme.textDisabled
                            font.family: Design.Typography.family
                            font.pixelSize: Design.Typography.scaled(11)
                            font.bold: true
                            font.letterSpacing: 1.8
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignVCenter
                            height: 1
                            color: Design.Theme.borderSubtle
                            opacity: 0.7
                        }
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
                    required property string accent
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
                    readonly property bool show_description: is_primary_tier ? (height >= Design.Typography.bodyLarge + Design.Typography.caption + 12) : (commandItem.selected && height >= Design.Typography.body + Design.Typography.caption + 8)
                    readonly property bool tight_description: show_description && height < 52

                    width: commandList.width - commandList.gutter
                    height: is_primary_tier ? root.command_row_height : (commandItem.selected ? Math.max(root.utility_row_height, 50) : root.utility_row_height)
                    opacity: item_enabled ? 1 : 0.36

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

                        Rectangle {
                            anchors.fill: parent
                            radius: Design.Metrics.radiusSmall
                            border.width: 1
                            border.color: commandItem.selected ? Design.Theme.focus : (commandItem.hovered ? Design.Theme.borderStrong : (commandItem.is_primary_tier ? Design.Theme.borderSubtle : Qt.alpha(Design.Theme.borderSubtle, 0.55)))

                            gradient: Gradient {
                                orientation: Gradient.Horizontal

                                GradientStop {
                                    position: 0
                                    color: commandItem.selected ? Qt.darker(Design.Theme.selection, 1.32) : (commandItem.is_primary_tier ? Design.Theme.panelLeather : Qt.alpha(Design.Theme.panelIron, 0.72))
                                }

                                GradientStop {
                                    position: 0.55
                                    color: commandItem.selected ? Qt.darker(Design.Theme.selection, 2.7) : (commandItem.is_primary_tier ? Qt.alpha(Design.Theme.panelIron, 0.92) : Qt.alpha(Design.Theme.backgroundDeep, 0.62))
                                }

                                GradientStop {
                                    position: 1
                                    color: Qt.alpha(root.ink, commandItem.is_primary_tier ? 0.84 : 0.55)
                                }
                            }

                            Rectangle {
                                anchors.fill: parent
                                anchors.margins: 3
                                visible: commandItem.selected
                                color: "transparent"
                                border.color: Qt.alpha(Design.Theme.focus, 0.42)
                            }

                            Rectangle {
                                anchors.fill: parent
                                anchors.margins: 1
                                gradient: Gradient {
                                    GradientStop {
                                        position: 0
                                        color: Qt.alpha(Design.Theme.focus, commandItem.pressed ? 0 : 0.13)
                                    }

                                    GradientStop {
                                        position: 0.45
                                        color: "transparent"
                                    }

                                    GradientStop {
                                        position: 1
                                        color: Qt.alpha(root.ink, commandItem.pressed ? 0.7 : 0.34)
                                    }
                                }
                            }

                            // Enamel at the spine ties the wax seal to its command.
                            Rectangle {
                                anchors.top: parent.top
                                anchors.bottom: parent.bottom
                                anchors.left: parent.left
                                anchors.margins: 3
                                width: commandItem.selected ? 5 : 3
                                color: commandItem.selected ? Design.Theme.focus : commandItem.accent

                                Behavior on width  {
                                    NumberAnimation {
                                        duration: Design.Motion.fast
                                    }
                                }
                            }

                            Behavior on border.color  {
                                ColorAnimation {
                                    duration: Design.Motion.normal
                                }
                            }
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 14
                            anchors.rightMargin: 16
                            anchors.topMargin: 2
                            anchors.bottomMargin: 2
                            spacing: 13

                            Rectangle {
                                readonly property int diameter: commandItem.is_primary_tier ? Math.min(commandItem.height - 10, root.primary_seal_size) : root.utility_seal_size

                                Layout.preferredWidth: diameter
                                Layout.preferredHeight: diameter
                                Layout.alignment: Qt.AlignVCenter
                                radius: diameter / 2
                                opacity: commandItem.is_primary_tier || commandItem.selected ? 1.0 : 0.72
                                gradient: Gradient {
                                    GradientStop {
                                        position: 0
                                        color: commandItem.selected ? Design.Theme.textPrimary : Qt.darker(commandItem.accent, 1.25)
                                    }

                                    GradientStop {
                                        position: 0.6
                                        color: commandItem.selected ? Design.Theme.focus : Qt.darker(commandItem.accent, 2.8)
                                    }

                                    GradientStop {
                                        position: 1
                                        color: commandItem.selected ? root.bronze : root.ink
                                    }
                                }
                                border.color: commandItem.selected ? root.ink : root.bronze
                                visible: !root.narrow || commandItem.width > 330

                                Rectangle {
                                    anchors.fill: parent
                                    anchors.margins: 3
                                    radius: width / 2
                                    color: "transparent"
                                    border.color: commandItem.selected ? root.bronze : Qt.alpha(root.bronze, 0.42)
                                }

                                Text {
                                    anchors.centerIn: parent
                                    text: Design.Numerals.ordinal(commandItem.index)
                                    color: commandItem.selected ? root.ink : Design.Theme.textSecondary
                                    font.family: sealMetrics.font.family
                                    font.pixelSize: root.seal_font_size
                                    font.bold: true
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                spacing: 0

                                Text {
                                    Layout.fillWidth: true
                                    text: qsTr(commandItem.title)
                                    color: commandItem.selected ? Design.Theme.textPrimary : Theme.textBright
                                    font.family: Design.Typography.displayFamily
                                    font.pixelSize: commandItem.tight_description ? Design.Typography.scaled(17) : (root.narrow || root.command_row_height < 56 ? Design.Typography.bodyLarge : Design.Typography.subheading)
                                    font.bold: true
                                    font.letterSpacing: Design.Typography.trackingTitle
                                    elide: Text.ElideRight
                                    maximumLineCount: 1
                                }

                                Text {
                                    Layout.fillWidth: true
                                    objectName: "menuCommandDescription"
                                    visible: commandItem.show_description
                                    text: commandItem.idStr === "continue" && root.continue_label !== "" ? root.continue_label : qsTr(commandItem.subtitle)
                                    color: commandItem.selected ? Design.Theme.focus : Design.Theme.textSecondary
                                    font.pixelSize: root.narrow || commandItem.height < 56 ? Design.Typography.caption : Design.Typography.label
                                    elide: Text.ElideRight
                                    maximumLineCount: 1
                                }
                            }

                            Rectangle {
                                Layout.alignment: Qt.AlignVCenter
                                Layout.preferredWidth: detailLabel.implicitWidth + 16
                                Layout.maximumWidth: commandItem.width * 0.3
                                Layout.preferredHeight: detailLabel.implicitHeight + 5
                                visible: commandItem.width > 400
                                radius: 2
                                color: commandItem.recommends_tutorial ? Qt.darker(commandItem.accent, 1.9) : Qt.alpha(root.ink, 0.4)
                                border.color: commandItem.recommends_tutorial || commandItem.selected ? Design.Theme.focus : Qt.alpha(root.bronze, 0.6)

                                Text {
                                    id: detailLabel

                                    anchors.centerIn: parent
                                    width: parent.width - 12
                                    horizontalAlignment: Text.AlignHCenter
                                    text: (commandItem.recommends_tutorial ? qsTr("Start here") : qsTr(commandItem.detail)).toUpperCase()
                                    color: commandItem.recommends_tutorial || commandItem.selected ? Design.Theme.focus : Design.Theme.textSecondary
                                    font.pixelSize: Design.Typography.caption
                                    font.bold: commandItem.recommends_tutorial
                                    font.letterSpacing: Design.Typography.trackingTitle
                                    elide: Text.ElideRight
                                }
                            }

                            Item {
                                objectName: "mainMenuRowChevron"
                                Layout.alignment: Qt.AlignVCenter
                                Layout.preferredWidth: 12
                                Layout.preferredHeight: 16
                                opacity: commandItem.selected ? 1 : 0.65
                                transform: Scale {
                                    origin.x: 6
                                    xScale: root.LayoutMirroring.enabled ? -1 : 1
                                }

                                Repeater {
                                    model: 2

                                    Rectangle {
                                        required property int index

                                        x: commandItem.selected ? 5 : 2
                                        y: index === 0 ? 5 : 10
                                        width: 9
                                        height: 2
                                        rotation: index === 0 ? 40 : -40
                                        color: commandItem.selected ? Design.Theme.focus : root.bronze

                                        Behavior on x  {
                                            NumberAnimation {
                                                duration: Design.Motion.normal
                                                easing.type: Easing.OutCubic
                                            }
                                        }
                                    }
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

                    delegate: GridLayout {
                        required property string modelData

                        Layout.minimumWidth: hintKey.implicitWidth + 12
                        Layout.maximumWidth: implicitWidth
                        columns: hintRow.stacked ? 1 : 2
                        columnSpacing: 7
                        rowSpacing: 2

                        Rectangle {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.preferredWidth: hintKey.implicitWidth + 12
                            Layout.preferredHeight: 18
                            radius: 2
                            color: "#99120D09"
                            border.width: 1
                            border.color: Qt.rgba(0.65, 0.49, 0.28, 0.45)

                            Text {
                                id: hintKey

                                anchors.centerIn: parent
                                text: modelData === "navigate" ? "↑ ↓" : (modelData === "confirm" ? qsTr("Enter") : qsTr("Esc"))
                                color: Theme.textSubLite
                                font.pixelSize: Design.Typography.caption
                                font.bold: true
                                font.letterSpacing: 1
                            }
                        }

                        Text {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: modelData === "navigate" ? qsTr("Navigate") : (modelData === "confirm" ? qsTr("Confirm") : qsTr("Resume battle"))
                            color: Design.Theme.textSecondary
                            font.pixelSize: Design.Typography.caption
                            font.letterSpacing: 0.6
                        }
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

                Item {
                    id: crestFrame

                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    readonly property real crest_size: Math.min(parent.width * 0.8, crestFrame.height * 0.8, 385)

                    Canvas {
                        id: crestGlow

                        anchors.centerIn: crest
                        width: crestFrame.crest_size * 1.75
                        height: crestFrame.crest_size * 1.75
                        onPaint: {
                            var ctx = getContext("2d");
                            ctx.clearRect(0, 0, width, height);
                            var grad = ctx.createRadialGradient(width / 2, height / 2, 0, width / 2, height / 2, width / 2);
                            grad.addColorStop(0, "rgba(226,168,88,0.30)");
                            grad.addColorStop(0.42, "rgba(178,116,54,0.14)");
                            grad.addColorStop(1, "rgba(178,116,54,0)");
                            ctx.fillStyle = grad;
                            ctx.beginPath();
                            ctx.arc(width / 2, height / 2, width / 2, 0, Math.PI * 2);
                            ctx.fill();
                        }
                        Component.onCompleted: requestPaint()
                        onWidthChanged: requestPaint()
                        onHeightChanged: requestPaint()

                        SequentialAnimation on opacity  {
                            running: root.ambient_motion
                            loops: Animation.Infinite

                            NumberAnimation {
                                from: 0.72
                                to: 1
                                duration: 3200
                                easing.type: Easing.InOutSine
                            }

                            NumberAnimation {
                                from: 1
                                to: 0.72
                                duration: 3200
                                easing.type: Easing.InOutSine
                            }
                        }
                    }

                    Design.IronWreath {
                        anchors.centerIn: parent
                        width: Math.min(crestFrame.width, crestFrame.height, 510)
                        height: width
                    }

                    Image {
                        id: crest

                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.verticalCenter: parent.verticalCenter
                        width: crestFrame.crest_size
                        height: crestFrame.crest_size
                        source: "qrc:/StandardOfIron/assets/visuals/standard_of_iron.png"
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true
                        smooth: true
                        mipmap: true

                        transform: Translate {
                            id: crestBob
                        }

                        SequentialAnimation {
                            running: root.ambient_motion
                            loops: Animation.Infinite

                            NumberAnimation {
                                target: crestBob
                                property: "y"
                                from: -5
                                to: 5
                                duration: 5200
                                easing.type: Easing.InOutSine
                            }

                            NumberAnimation {
                                target: crestBob
                                property: "y"
                                from: 5
                                to: -5
                                duration: 5200
                                easing.type: Easing.InOutSine
                            }
                        }
                    }
                }

                LaurelRule {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 26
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
                    font.pixelSize: Design.Typography.bodyLarge
                    font.bold: true
                    font.letterSpacing: 3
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
                        width: Math.min(parent.width, taglineText.contentWidth + 28)
                        height: parent.height
                        radius: 2
                        color: Qt.alpha(root.ink, 0.8)
                        border.width: 1
                        border.color: Qt.rgba(root.bronze.r, root.bronze.g, root.bronze.b, 0.25)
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
                        color: Theme.textSubLite
                        style: Text.Raised
                        styleColor: root.ink
                        font.pixelSize: Design.Typography.caption
                        font.letterSpacing: 0.4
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
                            radius: 2
                            color: plaque.hovered ? "#F0221710" : "#E0140E09"
                            border.width: 1
                            border.color: Qt.rgba(root.bronze.r, root.bronze.g, root.bronze.b, plaque.hovered ? 0.95 : 0.55)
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

                            Behavior on color  {
                                ColorAnimation {
                                    duration: Design.Motion.fast
                                }
                            }

                            Rectangle {
                                anchors.fill: parent
                                anchors.margins: 4
                                border.color: Qt.alpha(root.bronze, 0.46)
                                gradient: Gradient {
                                    orientation: Gradient.Horizontal

                                    GradientStop {
                                        position: 0
                                        color: Qt.alpha(Design.FactionTheme.accentFor(plaque.carthaginian ? "carthage" : "roman_republic"), 0.38)
                                    }

                                    GradientStop {
                                        position: 1
                                        color: "transparent"
                                    }
                                }
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.margins: 10
                                spacing: 10

                                Rectangle {
                                    Layout.preferredWidth: Math.max(40, Math.min(58, plaque.width - 150))
                                    Layout.preferredHeight: Layout.preferredWidth
                                    visible: plaque.width >= 190
                                    radius: 1
                                    color: "#0C0806"
                                    border.width: 1
                                    border.color: root.bronze

                                    Image {
                                        id: portrait

                                        anchors.fill: parent
                                        anchors.margins: 2
                                        source: "qrc:/StandardOfIron/assets/visuals/" + plaque.modelData + ".png"
                                        fillMode: Image.PreserveAspectCrop
                                        smooth: true
                                        mipmap: true
                                    }

                                    Rectangle {
                                        anchors.fill: portrait
                                        color: "#4A2A12"
                                        opacity: 0.3
                                    }

                                    Rectangle {
                                        anchors.fill: portrait
                                        gradient: Gradient {
                                            GradientStop {
                                                position: 0
                                                color: "#000C0806"
                                            }

                                            GradientStop {
                                                position: 1
                                                color: "#990C0806"
                                            }
                                        }
                                    }
                                }

                                Column {
                                    Layout.fillWidth: true
                                    spacing: 4

                                    Text {
                                        width: parent.width
                                        text: plaque.carthaginian ? qsTr("Hannibal Barca") : qsTr("Scipio Africanus")
                                        color: Theme.textBright
                                        font.family: Design.Typography.displayFamily
                                        font.pixelSize: Design.Typography.caption
                                        font.bold: true
                                        elide: Text.ElideRight
                                        maximumLineCount: 1
                                    }

                                    Rectangle {
                                        width: 26
                                        height: 1
                                        color: root.bronze
                                        opacity: 0.7
                                    }

                                    Text {
                                        width: parent.width
                                        text: plaque.hovered ? (plaque.carthaginian ? qsTr("Campaign  ›") : qsTr("Skirmish  ›")) : (plaque.carthaginian ? qsTr("CARTHAGE") : qsTr("ROME"))
                                        color: plaque.hovered ? Design.Theme.focus : Design.Theme.textSecondary
                                        font.pixelSize: Design.Typography.caption
                                        font.letterSpacing: 1.6
                                        elide: Text.ElideRight
                                        maximumLineCount: 1
                                    }
                                }

                                Image {
                                    Layout.preferredWidth: 24
                                    Layout.preferredHeight: 24
                                    visible: plaque.width >= 250
                                    source: plaque.carthaginian ? "qrc:/StandardOfIron/assets/visuals/emblems/cartaghe.png" : "qrc:/StandardOfIron/assets/visuals/emblems/rome.png"
                                    fillMode: Image.PreserveAspectFit
                                    smooth: true
                                    mipmap: true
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
        anchors.bottomMargin: root.compact ? commandPanel.y + 16 : 8
        text: "v" + Qt.application.version
        color: Theme.textDim
        font.pixelSize: Design.Typography.caption
        font.letterSpacing: 0.8
        opacity: 0.8
        z: 12
    }
}
