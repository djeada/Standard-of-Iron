import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import QtQuick.Window 2.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import "skirmish_map.js" as Generator
import "skirmish_preview.js" as Preview

Design.IronDialog {
    id: root

    objectName: "skirmishMapGenerator"
    title: qsTr("New Map")
    primaryAction: qsTr("Generate")
    secondaryAction: qsTranslate("SaveGamePanel", "Cancel")

    property var setup: typeof game !== "undefined" ? game.setup : null
    property string problem: ""
    readonly property int players: player_count.selected + 2
    readonly property int barracks: players + neutral.selected
    property var earlier: []
    property var later: []
    property int startingPlayer: 0
    property var pinned: null
    property bool swapping: false
    readonly property var menus: [size_choice, biome, landscape, woodland, player_count, neutral, time_choice]
    readonly property var draft: visible && !swapping && seed.acceptableInput ? build_map() : null
    readonly property bool validDraft: !!draft && !!draft.grid
    readonly property bool showingPin: !!pinned && pinned.seed === seed.text && pinned.start === startingPlayer && menus.every((menu, i) => menu.selected === pinned.choices[i])

    readonly property int biomeIndex: resolve(biome, 1)
    readonly property int landscapeIndex: resolve(landscape, 256)

    signal generated(var entry, int startingPlayer)

    function snapshot() {
        return {
            "seed": seed.text,
            "choices": menus.map(menu => menu.selected),
            "start": startingPlayer,
            "earlier": earlier,
            "later": later,
            "name": draft.name
        };
    }

    // Only the two sets of choices need to be held in memory. Restore
    // everything before rebuilding so no intermediate world is generated.
    function swap_maps() {
        if (!pinned || !validDraft || showingPin)
            return;
        const previous = pinned;
        pinned = snapshot();
        swapping = true;
        menus.forEach((menu, i) => menu.selected = previous.choices[i]);
        seed.text = previous.seed;
        startingPlayer = previous.start;
        earlier = previous.earlier;
        later = previous.later;
        swapping = false;
    }

    // The last choice in each menu is Random. Read different parts of the
    // mixed seed so the two picks vary independently and replay exactly.
    function resolve(choice, stride) {
        const count = choice.choices.length - 1;
        if (choice.selected !== count)
            return choice.selected;
        const roll = Math.imul(Number(seed.text), 2654435761) >>> 0;
        return Math.floor(roll / stride) % count;
    }

    function remember(history) {
        return seed.acceptableInput ? history.slice(-31).concat([seed.text]) : history;
    }

    function browse(back) {
        const history = back ? earlier : later;
        if (history.length === 0)
            return;
        earlier = back ? earlier.slice(0, -1) : remember(earlier);
        later = back ? remember(later) : later.slice(0, -1);
        seed.text = history[history.length - 1];
    }

    function reroll() {
        earlier = remember(earlier);
        later = [];
        const next = 1 + Math.floor(Math.random() * 999999999);
        seed.text = String(next === Number(seed.text) ? next % 999999999 + 1 : next);
    }

    function build_map() {
        const options = {
            "size": [240, 324, 400][size_choice.selected],
            "biome": ["meadow", "pine", "alpine", "olive", "canyon"][biomeIndex],
            "landscape": ["river", "lakes", "highlands", "twin", "pass"][landscapeIndex],
            "woodland": ["sparse", "natural", "dense"][woodland.selected],
            "startTime": ["natural", "dawn", "midday", "sunset"][time_choice.selected],
            "players": players,
            "barracks": barracks,
            "seed": Number(seed.text)
        };
        const name = qsTr("%1 · %2 · %3").arg(biome.choices[biomeIndex]).arg(landscape.choices[landscapeIndex]).arg(seed.text);
        const description = qsTr("%1 × %1 · %2 players · %3 barracks · Seed %4").arg(options.size).arg(players).arg(barracks).arg(seed.text);
        const details = [description];
        if (options.woodland !== "natural")
            details.push(woodland.caption + " · " + woodland.value);
        if (options.startTime !== "natural")
            details.push(time_choice.value);
        return Generator.generate(options, name, details.join(" · "));
    }

    function generate() {
        if (!validDraft || !setup)
            return;
        const entry = setup.save_generated_map(draft);
        if (entry.error) {
            problem = entry.error;
            return;
        }
        root.generated(entry, startingPlayer);
        root.answeredByButton = true;
        root.close();
    }

    onAboutToShow: reroll()
    onPlayersChanged: {
        if (startingPlayer > players)
            startingPlayer = 0;
    }
    onDraftChanged: {
        problem = "";
        copied.stop();
    }

    Timer {
        id: copied

        interval: 1800
    }

    component Choice: ColumnLayout {
        property alias caption: label.text
        property alias choices: dropdown.model
        property alias selected: dropdown.currentIndex
        readonly property string value: dropdown.currentText

        Layout.fillWidth: true
        Layout.preferredWidth: 1
        spacing: Design.Metrics.space4

        Label {
            id: label

            Layout.fillWidth: true
            color: Design.Theme.inkMuted
            font.pixelSize: Design.Typography.label
            elide: Text.ElideRight
        }

        Design.IronDropdown {
            id: dropdown

            Layout.fillWidth: true
            accessibleName: label.text
        }
    }

    component MapKey: RowLayout {
        property alias caption: key_text.text
        property alias ink: key_mark.color
        property alias roundness: key_mark.radius
        property alias angle: key_mark.rotation

        spacing: Design.Metrics.space4

        Rectangle {
            id: key_mark

            implicitWidth: Design.Metrics.space12
            implicitHeight: implicitWidth
            border.color: "#493727"
            border.width: Design.Metrics.borderThin
        }

        Label {
            id: key_text

            font.pixelSize: Design.Typography.caption
            color: Design.Theme.ink
        }
    }

    contentItem: ScrollView {
        id: scroll

        clip: true
        implicitHeight: fields.implicitHeight
        contentWidth: availableWidth
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

        // Keyboard navigation can cross the fold on a scaled or narrow display.
        Connections {
            target: fields.Window.window

            function onActiveFocusItemChanged() {
                const item = target.activeFocusItem;
                let ancestor = item;
                while (ancestor && ancestor !== fields)
                    ancestor = ancestor.parent;
                if (!ancestor || !item.visualFocus)
                    return;
                const view = scroll.contentItem;
                const y = item.mapToItem(fields, 0, 0).y;
                if (y < view.contentY)
                    view.contentY = y;
                else if (y + item.height > view.contentY + view.height)
                    view.contentY = y + item.height - view.height;
            }
        }

        GridLayout {
            id: fields

            readonly property bool stacked: width < Design.A11y.scaled(624)
            readonly property real side: Math.floor(Math.min(width * (stacked ? 1 : 0.43), Design.A11y.scaled(stacked ? 248 : 352)))

            width: scroll.availableWidth
            columns: stacked ? 1 : 2
            columnSpacing: Design.Metrics.space24
            rowSpacing: Design.Metrics.space12

            ColumnLayout {
                Layout.preferredWidth: fields.side
                Layout.alignment: Qt.AlignHCenter | Qt.AlignVCenter
                spacing: Design.Metrics.space8

                Label {
                    Layout.fillWidth: true
                    text: root.draft && (biome.selected !== root.biomeIndex || landscape.selected !== root.landscapeIndex) ? biome.choices[root.biomeIndex] + " · " + landscape.choices[root.landscapeIndex] : qsTr("Live preview")
                    elide: Text.ElideRight
                    color: Design.Theme.ink
                    font.pixelSize: Design.Typography.subheading
                    font.family: Design.Typography.displayFamily
                }

                Rectangle {
                    Layout.preferredWidth: fields.side
                    Layout.preferredHeight: fields.side
                    color: Design.Theme.wash
                    border.color: Design.Theme.inkMuted

                    Canvas {
                        id: chart

                        readonly property var battlefield: root.draft
                        readonly property real unit: battlefield && battlefield.grid ? width / battlefield.grid.width : 0

                        objectName: "generatorPreview"
                        anchors.fill: parent
                        anchors.margins: Design.Metrics.space4
                        Accessible.role: Accessible.Graphic
                        Accessible.name: battlefield && battlefield.grid ? battlefield.description : ""
                        onBattlefieldChanged: requestPaint()
                        onPaint: Preview.paint(getContext("2d"), battlefield, width)

                        Repeater {
                            model: chart.unit ? chart.battlefield.structures.filter(s => s.player_id > 0) : []

                            AbstractButton {
                                id: camp

                                required property var modelData
                                readonly property bool chosen: root.startingPlayer === modelData.player_id

                                objectName: "generatorCamp" + modelData.player_id
                                x: modelData.x * chart.unit - width / 2
                                y: modelData.z * chart.unit - height / 2
                                width: Math.min(Design.A11y.scaled(32), chart.unit * 36)
                                height: width
                                hoverEnabled: true
                                Accessible.name: qsTr("Starting camp %1").arg(modelData.player_id)
                                Accessible.role: Accessible.RadioButton
                                Accessible.checked: chosen
                                onClicked: root.startingPlayer = modelData.player_id

                                contentItem: Item {
                                    Rectangle {
                                        anchors.centerIn: parent
                                        width: Math.min(parent.width, Design.A11y.scaled(camp.chosen || camp.hovered || camp.visualFocus ? 26 : 20))
                                        height: width
                                        radius: width / 2
                                        color: camp.chosen ? "#ffda50" : "#fff4d6"
                                        border.color: "#422b1f"
                                        border.width: Design.Metrics.borderThin

                                        Rectangle {
                                            anchors.fill: parent
                                            anchors.margins: Design.A11y.scaled(camp.chosen ? 4 : 3)
                                            radius: width / 2
                                            color: camp.chosen ? "#762016" : "#a43121"

                                            Text {
                                                anchors.centerIn: parent
                                                text: camp.modelData.player_id
                                                color: "#fff4d6"
                                                font.pixelSize: Design.Typography.caption
                                                font.bold: true
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                Flow {
                    Layout.preferredWidth: fields.side
                    Layout.preferredHeight: childrenRect.height
                    spacing: Design.Metrics.space8

                    MapKey {
                        caption: qsTr("Starting camps")
                        ink: "#a43121"
                        roundness: Design.Metrics.space8
                    }

                    MapKey {
                        caption: qsTr("Neutral barracks")
                        ink: "#fff4d6"
                    }

                    MapKey {
                        caption: qsTr("Gold veins")
                        ink: "#ffda50"
                        angle: 45
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignVCenter
                spacing: Design.Metrics.space8

                GridLayout {
                    Layout.fillWidth: true
                    columns: 2
                    columnSpacing: Design.Metrics.space12
                    rowSpacing: Design.Metrics.space8

                    Choice {
                        id: size_choice

                        objectName: "generatorSize"
                        caption: qsTr("Map size")
                        choices: ["240 × 240", "324 × 324", "400 × 400"]
                        selected: 1
                    }

                    Choice {
                        id: biome

                        objectName: "generatorBiome"
                        caption: qsTr("Biome")
                        choices: [qsTr("Meadow"), qsTr("Pine forest"), qsTr("Alpine"), qsTr("Olive groves"), qsTr("Canyon"), qsTr("Random")]
                    }

                    Choice {
                        id: landscape

                        objectName: "generatorLandscape"
                        caption: qsTr("Landscape")
                        choices: [qsTr("River"), qsTr("Lakes"), qsTr("Highlands"), qsTr("Twin rivers"), qsTr("Mountain pass"), qsTr("Random")]
                    }

                    Choice {
                        id: woodland

                        objectName: "generatorWoodland"
                        caption: qsTr("Woodland")
                        choices: [qsTr("Sparse"), qsTr("Natural"), qsTr("Dense")]
                        selected: 1
                    }

                    Choice {
                        id: player_count

                        objectName: "generatorPlayers"
                        caption: qsTr("Players")
                        choices: ["2", "3", "4", "5", "6"]
                    }

                    Choice {
                        id: neutral

                        objectName: "generatorNeutral"
                        caption: qsTr("Neutral barracks")
                        choices: ["0", "1", "2", "3", "4", "5", "6"]
                        selected: 2
                    }

                    Choice {
                        id: time_choice

                        objectName: "generatorTime"
                        caption: qsTr("Start time")
                        choices: [qsTr("Natural"), qsTr("Dawn"), qsTr("Midday"), qsTr("Sunset")]
                    }

                    SkirmishChip {
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        caption: qsTr("Total barracks")
                        value: Design.Numerals.grouped(root.barracks)
                    }
                }

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Choose a red camp to start there. Capture neutral barracks during battle.")
                    font.pixelSize: Design.Typography.label
                    color: Design.Theme.inkMuted
                    wrapMode: Text.WordWrap
                }

                Design.IronRule {
                    Layout.fillWidth: true
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Design.Metrics.space4

                    Label {
                        id: seed_label

                        text: qsTr("Seed")
                        font.pixelSize: Design.Typography.label
                        color: Design.Theme.ink
                    }

                    Design.IronTextField {
                        id: seed

                        objectName: "generatorSeed"
                        Layout.fillWidth: true
                        Accessible.name: seed_label.text
                        inputMethodHints: Qt.ImhDigitsOnly
                        validator: RegularExpressionValidator {
                            regularExpression: /[1-9][0-9]{0,8}/
                        }
                        placeholderText: "1–999999999"
                        invalid: !acceptableInput
                        onTextChanged: root.startingPlayer = 0
                        onTextEdited: root.later = []
                        onAccepted: root.generate()
                    }

                    Design.IronIconButton {
                        objectName: "generatorPrevious"
                        iconText: "‹"
                        tooltip: qsTr("Previous seed")
                        tone: "secondary"
                        enabled: root.earlier.length > 0
                        onClicked: root.browse(true)
                    }

                    Design.IronIconButton {
                        objectName: "generatorNext"
                        iconText: "›"
                        tooltip: qsTr("Next seed")
                        tone: "secondary"
                        enabled: root.later.length > 0
                        onClicked: root.browse(false)
                    }

                    StyledButton {
                        objectName: "generatorReroll"
                        button_style: "small"
                        text: qsTr("Reroll")
                        onClicked: root.reroll()
                    }
                }

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Use the same settings and seed to recreate this map. Only generated maps are saved in My Maps.")
                    color: Design.Theme.inkMuted
                    font.pixelSize: Design.Typography.label
                    wrapMode: Text.WordWrap
                }
            }
        }
    }

    // Keep the choices and seed available for a retry if the map could not be saved.
    footer: ColumnLayout {
        spacing: Design.Metrics.space8

        Label {
            visible: root.problem !== ""
            Layout.fillWidth: true
            Layout.leftMargin: Design.Metrics.space16
            Layout.rightMargin: Design.Metrics.space16
            text: root.problem
            textFormat: Text.PlainText
            color: Design.Theme.danger
            font.pixelSize: Design.Typography.label
            wrapMode: Text.WordWrap
        }

        Design.IronDivider {
            Layout.fillWidth: true
        }

        GridLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Design.Metrics.space16
            Layout.rightMargin: Design.Metrics.space16
            Layout.bottomMargin: Design.Metrics.space8
            columns: root.width < Design.A11y.scaled(700) ? 1 : 2
            columnSpacing: Design.Metrics.space8
            rowSpacing: Design.Metrics.space8

            RowLayout {
                Layout.fillWidth: true
                spacing: Design.Metrics.space8

                StyledButton {
                    objectName: "generatorCopySeed"
                    text: copied.running ? qsTr("Seed copied") : qsTr("Copy seed")
                    button_style: "small"
                    enabled: seed.acceptableInput
                    onClicked: {
                        seed.selectAll();
                        seed.copy();
                        seed.deselect();
                        copied.restart();
                    }
                }

                StyledButton {
                    objectName: "generatorPin"
                    text: root.pinned ? qsTr("Unpin") : qsTr("Pin map")
                    button_style: "small"
                    enabled: !!root.pinned || root.validDraft
                    onClicked: root.pinned = root.pinned ? null : root.snapshot()
                }

                StyledButton {
                    objectName: "generatorSwap"
                    text: qsTr("Swap maps")
                    button_style: "small"
                    visible: !!root.pinned
                    enabled: root.validDraft && !root.showingPin
                    ToolTip.visible: hovered && !!root.pinned
                    ToolTip.text: root.pinned ? root.pinned.name : ""
                    onClicked: root.swap_maps()
                }

                Item {
                    Layout.fillWidth: true
                }
            }

            RowLayout {
                Layout.alignment: Qt.AlignRight
                spacing: Design.Metrics.space8

                StyledButton {
                    text: root.secondaryAction
                    button_style: "secondary"
                    uiSound: "back"
                    onClicked: {
                        root.answeredByButton = true;
                        root.reject();
                    }
                }

                StyledButton {
                    objectName: "generateMap"
                    text: root.primaryAction
                    enabled: root.validDraft && !!root.setup
                    uiSound: "confirm"
                    onClicked: root.generate()
                }
            }
        }
    }
}
