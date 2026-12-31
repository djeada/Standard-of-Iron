import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import "skirmish_map.js" as Generator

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

    signal generated(var entry)

    function reroll() {
        seed.text = String(1 + Math.floor(Math.random() * 999999999));
        problem = "";
    }

    function generate() {
        if (!seed.acceptableInput || !setup)
            return;
        const options = {
            "size": [240, 324, 400][size_choice.selected],
            "biome": ["meadow", "pine", "alpine", "olive", "canyon"][biome.selected],
            "landscape": ["river", "lakes", "highlands"][landscape.selected],
            "players": players,
            "barracks": barracks,
            "seed": Number(seed.text)
        };
        const name = qsTr("%1 · %2 · %3").arg(biome.value).arg(landscape.value).arg(seed.text);
        const description = qsTr("%1 × %1 · %2 players · %3 barracks · Seed %4").arg(options.size).arg(players).arg(barracks).arg(seed.text);
        const entry = setup.save_generated_map(Generator.generate(options, name, description));
        if (entry.error) {
            problem = entry.error;
            return;
        }
        root.generated(entry);
        root.answeredByButton = true;
        root.close();
    }

    onAboutToShow: reroll()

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

    contentItem: ScrollView {
        id: scroll

        clip: true
        implicitHeight: fields.implicitHeight
        contentWidth: availableWidth
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

        ColumnLayout {
            id: fields

            width: scroll.availableWidth
            spacing: Design.Metrics.space12

            GridLayout {
                Layout.fillWidth: true
                columns: width < Design.A11y.scaled(500) ? 2 : 3
                columnSpacing: Design.Metrics.space12
                rowSpacing: Design.Metrics.space12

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
                    choices: [qsTr("Meadow"), qsTr("Pine forest"), qsTr("Alpine"), qsTr("Olive groves"), qsTr("Canyon")]
                }

                Choice {
                    id: landscape

                    objectName: "generatorLandscape"
                    caption: qsTr("Landscape")
                    choices: [qsTr("River"), qsTr("Lakes"), qsTr("Highlands")]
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
                spacing: Design.Metrics.space12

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
                    onAccepted: root.generate()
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
                text: qsTr("Use the same settings and seed to recreate a battlefield. Generated maps are saved in My Maps.")
                color: Design.Theme.inkMuted
                font.pixelSize: Design.Typography.label
                wrapMode: Text.WordWrap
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
            Layout.alignment: Qt.AlignRight
            Layout.rightMargin: Design.Metrics.space16
            Layout.bottomMargin: Design.Metrics.space8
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
                enabled: seed.acceptableInput && !!root.setup
                uiSound: "confirm"
                onClicked: root.generate()
            }
        }
    }
}
