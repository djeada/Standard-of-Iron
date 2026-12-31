import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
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
    readonly property var draft: visible && seed.acceptableInput ? build_map() : null

    readonly property int biomeIndex: resolve(biome, 1)
    readonly property int landscapeIndex: resolve(landscape, 256)

    signal generated(var entry)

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
        if (!draft || !setup)
            return;
        const entry = setup.save_generated_map(draft);
        if (entry.error) {
            problem = entry.error;
            return;
        }
        root.generated(entry);
        root.answeredByButton = true;
        root.close();
    }

    onAboutToShow: reroll()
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

                        objectName: "generatorPreview"
                        anchors.fill: parent
                        anchors.margins: Design.Metrics.space4
                        Accessible.role: Accessible.Graphic
                        Accessible.name: battlefield && battlefield.grid ? battlefield.description : ""
                        onBattlefieldChanged: requestPaint()
                        onPaint: Preview.paint(getContext("2d"), battlefield, width)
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
                    text: qsTr("Each player starts with one barracks. Capture neutral camps during the battle.")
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

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Design.Metrics.space16
            Layout.rightMargin: Design.Metrics.space16
            Layout.bottomMargin: Design.Metrics.space8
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

            Item {
                Layout.fillWidth: true
            }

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
                enabled: !!root.draft && !!root.setup
                uiSound: "confirm"
                onClicked: root.generate()
            }
        }
    }
}
