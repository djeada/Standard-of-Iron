import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import StandardOfIron.Design 1.0 as Design

Column {
    id: section

    required property var panel
    readonly property var research: panel.research_state
    readonly property var topics: ["housing", "masonry"]
    readonly property bool finished: visible && !!research.housing.complete && !!research.masonry.complete

    function trigger(slot) {
        if (slot < 0 || slot >= topics.length)
            return false;
        const key = topics[slot];
        const study = research[key];
        if (study.active || study.complete || !research.available)
            Design.UiSound.warning();
        else {
            Design.UiSound.activate();
            panel.production.start_research(key);
        }
        return true;
    }

    objectName: "buildingResearch"
    visible: !!research.housing
    width: parent.width
    spacing: Design.Metrics.space4

    RowLayout {
        width: parent.width
        spacing: Design.Metrics.space4

        Text {
            text: qsTr("RESEARCH")
            color: Design.Theme.accent
            font.pixelSize: Design.Typography.caption
            font.bold: true
        }

        Text {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignRight
            wrapMode: Text.WordWrap
            text: section.finished ? qsTr("All upgrades complete") : section.research.available ? qsTr("Idle · %1").arg(section.research.available) : qsTr("Studying")
            color: Design.Theme.textSecondary
            font.pixelSize: Design.Typography.caption
        }
    }

    Repeater {
        model: section.visible ? section.topics : []

        delegate: Design.IronPlate {
            id: row

            required property string modelData
            required property int index
            readonly property bool housing: modelData === "housing"
            readonly property string title: housing ? qsTr("Housing") : qsTr("Masonry")
            readonly property var study: section.research[modelData] || ({})
            readonly property int remaining: Math.ceil((section.research.duration || 0) - (study.elapsed || 0))
            readonly property string benefit: housing ? qsTr("%1 → %2 civilians per home").arg(section.research.basic_capacity).arg(section.research.upgraded_capacity) : qsTr("Other buildings +%1% HP").arg(section.research.health_bonus)

            width: section.width
            height: layout.implicitHeight + 2 * Design.Metrics.space4
            fill: study.complete ? Design.Theme.panelIron : Design.Theme.panelLeather
            edge: study.complete ? Design.Theme.borderStrong : "transparent"
            edgeWidth: study.complete ? 1 : 0
            chamfer: Design.Metrics.chamferSmall

            RowLayout {
                id: layout

                anchors.fill: parent
                anchors.margins: Design.Metrics.space4
                spacing: Design.Metrics.space8

                Image {
                    Layout.preferredWidth: Design.Metrics.iconSmall * 2
                    Layout.preferredHeight: Layout.preferredWidth
                    visible: row.width > Design.A11y.scaled(310)
                    source: section.panel.unit_icon_source(row.housing ? "home" : "defense_tower", section.research.nation_id)
                    fillMode: Image.PreserveAspectFit
                    smooth: true
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Design.Metrics.space2

                    Text {
                        Layout.fillWidth: true
                        text: row.title
                        color: row.study.complete ? Design.Theme.accent : Design.Theme.textPrimary
                        font.family: Design.Typography.displayFamily
                        font.pixelSize: Design.Typography.label
                        font.bold: true
                        wrapMode: Text.WordWrap
                    }

                    Text {
                        Layout.fillWidth: true
                        text: row.benefit
                        font.pixelSize: Design.Typography.caption
                        color: Design.Theme.textSecondary
                        wrapMode: Text.WordWrap
                    }

                    Design.IronProgressBar {
                        objectName: "researchProgress_" + row.modelData
                        Layout.fillWidth: true
                        visible: row.study.active === true
                        value: (row.study.elapsed || 0) / (section.research.duration || 1)
                        label: row.study.selected ? qsTr("Studying · %1s").arg(row.remaining) : qsTr("In progress · %1s").arg(row.remaining)
                        fillColor: section.panel.workFill
                    }
                }

                Design.IronButton {
                    objectName: "researchButton_" + row.modelData
                    visible: !row.study.complete && !row.study.active
                    compact: true
                    tone: "primary"
                    text: row.study.elapsed > 0 ? qsTr("Resume · %1s").arg(row.remaining) : qsTr("Study · %1s").arg(row.remaining)
                    accessibleName: qsTr("%1 · %2").arg(row.title).arg(text)
                    blocked: !section.research.available
                    disabledReason: qsTr("Select another idle philosopher or wait for this study to finish.")
                    ToolTip.visible: hovered
                    ToolTip.text: blocked ? disabledReason : qsTr("Upgrade current and future buildings. Alt+%1").arg(row.index + 1)
                    onClicked: {
                        if (interactive)
                            section.panel.production.start_research(row.modelData);
                    }
                }

                Text {
                    objectName: "researchComplete_" + row.modelData
                    visible: row.study.complete === true
                    text: qsTr("Upgraded")
                    color: Design.Theme.accent
                    font.pixelSize: Design.Typography.caption
                    font.bold: true
                }
            }
        }
    }
}
