import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design

Item {
    id: root

    property var panel: null
    property var prod: ({})
    property var allyCall: ({})

    readonly property int queueSlots: 10
    readonly property int queueTotal: (root.prod.in_progress ? 1 : 0) + (root.prod.queue_size || 0)
    readonly property int cardHeight: Math.max(Design.A11y.scaled(56), Design.Typography.caption * 4 + Design.Metrics.space8)
    readonly property int cardGap: Design.Metrics.space4
    readonly property int listGutter: Design.Metrics.scrollBarThickness + Design.Metrics.space4
    readonly property int minCardWidth: Math.max(Design.A11y.scaled(172), cardHeight + cardGap + Design.Metrics.space4 * 2 + costColumns * Design.A11y.scaled(28))
    readonly property int maxColumns: 3
    readonly property var cards: root.filtered_cards()
    readonly property int costColumns: root.max_cost_entries()

    signal recruit_requested(string unit_type)
    signal details_requested(string unit_type, string nation)
    signal rally_requested
    signal ally_call_requested

    function filtered_cards() {
        if (!root.panel)
            return [];
        var out = [];
        for (var i = 0; i < root.panel.recruit_unit_cards.length; ++i) {
            var entry = root.panel.recruit_unit_cards[i];
            if (entry.carthage_only === true && root.prod.nation_id !== "carthage")
                continue;
            var info = root.panel.get_unit_production_info(entry.unit_type, root.prod.nation_id);
            if (info && (info.recruitable === false || (info.recruited_at && info.recruited_at !== "barracks")))
                continue;
            out.push(entry);
        }
        return out;
    }

    function max_cost_entries() {
        if (!root.panel)
            return 1;
        var widest = 1;
        var list = root.cards;
        for (var i = 0; i < list.length; ++i) {
            var info = root.panel.get_unit_production_info(list[i].unit_type, root.prod.nation_id);
            var count = root.panel.cost_entries(root.panel.reserve_cost(info), (info && info.resource_costs) || {}, true).length;
            if (count > widest)
                widest = count;
        }
        return widest;
    }

    function queue_type(slot) {
        if (slot < 0 || slot >= root.queueTotal)
            return "";
        if (slot === 0 && root.prod.in_progress)
            return root.prod.product_type || "archer";
        var queueIndex = root.prod.in_progress ? slot - 1 : slot;
        if (root.prod.production_queue && root.prod.production_queue[queueIndex])
            return root.prod.production_queue[queueIndex];
        return "archer";
    }

    function progress_value() {
        if (!root.prod.in_progress || !root.prod.build_time || root.prod.build_time <= 0)
            return 0;
        return Math.max(0, Math.min(1, 1 - Math.max(0, root.prod.time_remaining || 0) / root.prod.build_time));
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Design.Metrics.space4

        Design.IronPanel {
            id: barracksHeader

            objectName: "barracksHeader"
            Layout.fillWidth: true
            Layout.preferredHeight: headerColumn.implicitHeight + barracksHeader.contentPadding * 2
            contentPadding: Design.Metrics.space4
            raised: true
            accessibleName: qsTr("Barracks production queue")

            ColumnLayout {
                id: headerColumn

                anchors.fill: parent
                spacing: Design.Metrics.space4

                RowLayout {
                    id: headerRow

                    Layout.fillWidth: true
                    spacing: Design.Metrics.space8

                    Column {
                        id: identityColumn

                        Layout.preferredWidth: Math.min(Math.max(Design.A11y.scaled(92), reserveReadout.implicitWidth), Math.round(barracksHeader.width * 0.6))
                        Layout.alignment: Qt.AlignVCenter
                        spacing: 0

                        Text {
                            width: parent.width
                            text: qsTr("BARRACKS")
                            color: Design.Theme.textSecondary
                            font.family: Design.Typography.family
                            font.pixelSize: Design.Typography.caption
                            font.weight: Design.Typography.bold
                            elide: Text.ElideRight
                        }

                        Text {
                            objectName: "levyCountdown"
                            width: parent.width
                            visible: root.prod.has_barracks === true && (root.prod.levy_seconds || -1) >= 0
                            text: qsTr("Levy in %1s").arg(Math.ceil(root.prod.levy_seconds || 0))
                            color: Design.Theme.textSecondary
                            font.family: Design.Typography.family
                            font.pixelSize: Design.Typography.caption
                            elide: Text.ElideRight
                        }

                        Text {
                            id: reserveReadout

                            width: parent.width
                            text: qsTr("Reserve %1 / %2").arg(root.prod.manpower_available || 0).arg(root.prod.max_units || 0)
                            color: root.prod.reserve_short ? Design.Theme.danger : Design.Theme.textPrimary
                            font.family: Design.Typography.family
                            font.pixelSize: Design.Typography.caption
                            elide: Text.ElideRight

                            ToolTip.visible: reserveMouse.containsMouse
                            ToolTip.delay: Design.Metrics.tooltipDelay
                            ToolTip.text: root.prod.reserve_short ? qsTr("Reserve exhausted: %1 men held, the cheapest recruit needs %2. Civilians raised at a Home deliver more men.").arg(root.prod.manpower_available || 0).arg(root.prod.cheapest_recruit_cost || 0) : qsTr("Men this barracks still holds. Every recruit spends the men in its squad; civilians raised at a Home deliver more.")

                            MouseArea {
                                id: reserveMouse

                                anchors.fill: parent
                                hoverEnabled: true
                                acceptedButtons: Qt.NoButton
                            }
                        }
                    }

                    Item {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                    }

                    Column {
                        id: queueColumn

                        readonly property int slotSize: Design.A11y.scaled(18)

                        objectName: "barracksQueueColumn"
                        Layout.alignment: Qt.AlignVCenter
                        visible: root.queueTotal > 0
                        spacing: Design.Metrics.space2

                        Row {
                            id: queueRow

                            objectName: "barracksQueueRow"
                            spacing: Design.Metrics.space2

                            Repeater {
                                model: root.queueSlots

                                delegate: Rectangle {
                                    id: queueSlot

                                    required property int index
                                    readonly property string unitType: root.queue_type(index)
                                    readonly property bool occupied: unitType !== ""
                                    readonly property bool producing: index === 0 && root.prod.in_progress === true

                                    width: queueColumn.slotSize
                                    height: width
                                    color: "transparent"
                                    opacity: queueSlot.occupied ? 1 : 0.6

                                    // An empty slot is a socket in the plate; the one in
                                    // the forge is set down like a chosen row.
                                    Design.IronPlate {
                                        anchors.fill: parent
                                        fill: queueSlot.occupied ? Design.Theme.panelIron : Design.Theme.backgroundDeep
                                        recessed: !queueSlot.occupied || queueSlot.producing
                                        grain: queueSlot.occupied ? Design.Theme.grainStrength : 0
                                        chamfer: Design.Metrics.chamferSmall
                                        edge: queueSlot.producing ? Qt.alpha(Design.Theme.accent, 0.55) : "transparent"
                                        edgeWidth: queueSlot.producing ? 1 : 0
                                    }

                                    Image {
                                        id: queueArt

                                        anchors.fill: parent
                                        anchors.margins: Design.Metrics.space2
                                        source: queueSlot.occupied && root.panel ? root.panel.unit_icon_source(queueSlot.unitType, root.prod.nation_id) : ""
                                        fillMode: Image.PreserveAspectFit
                                        smooth: true
                                        mipmap: false
                                        visible: status === Image.Ready
                                    }

                                    Text {
                                        anchors.centerIn: parent
                                        visible: queueSlot.occupied && !queueArt.visible
                                        text: root.panel ? root.panel.unit_icon_emoji(queueSlot.unitType) : ""
                                        color: Design.Theme.textSecondary
                                        font.family: Design.Typography.family
                                        font.pixelSize: Design.Typography.caption
                                    }

                                    ToolTip.visible: queueMouse.containsMouse
                                    ToolTip.text: queueSlot.producing ? qsTr("Recruiting now") : queueSlot.occupied ? qsTr("Queued unit %1").arg(index + 1) : qsTr("Free queue slot: up to %1 recruits can wait in line").arg(root.queueSlots)
                                    ToolTip.delay: Design.Metrics.tooltipDelay

                                    MouseArea {
                                        id: queueMouse

                                        anchors.fill: parent
                                        hoverEnabled: true
                                        acceptedButtons: Qt.NoButton
                                    }
                                }
                            }
                        }

                        Design.IronProgressBar {
                            id: productionProgress

                            objectName: "barracksProductionProgress"
                            width: queueRow.width
                            height: Design.Metrics.space4
                            visible: root.prod.in_progress === true
                            value: root.progress_value()
                            fillColor: Design.Theme.accent
                        }

                        Text {
                            id: activeTrainingLabel

                            readonly property string activeType: root.prod.product_type || ""
                            readonly property var activeInfo: (root.prod.in_progress === true && activeType !== "" && root.panel) ? root.panel.get_unit_production_info(activeType, root.prod.nation_id) : null
                            readonly property string activeName: (activeInfo && activeInfo.display_name) ? activeInfo.display_name : activeType

                            objectName: "barracksActiveTrainingLabel"
                            width: queueRow.width
                            visible: root.prod.in_progress === true
                            text: qsTr("%1 · %2% (%3s)").arg(activeName).arg(Math.round(root.progress_value() * 100)).arg(Math.max(0, Number(root.prod.time_remaining || 0)).toFixed(1))
                            color: Design.Theme.textPrimary
                            font.family: Design.Typography.family
                            font.pixelSize: Design.Typography.caption
                            maximumLineCount: 1
                            elide: Text.ElideRight
                        }
                    }

                    Design.IronButton {
                        objectName: "barracksAllyCallButton"
                        Layout.alignment: Qt.AlignVCenter
                        Layout.preferredWidth: implicitWidth
                        visible: root.allyCall.kind === "defend" && (root.allyCall.allies || 0) > 0
                        text: qsTr("Call allies")
                        onClicked: root.ally_call_requested()
                        ToolTip.visible: hovered
                        ToolTip.delay: Design.Metrics.tooltipDelay
                        ToolTip.text: root.allyCall.reason ? qsTr("Ask allies to defend this barracks.") + "\n" + root.allyCall.reason : qsTr("Ask allies to defend this barracks.")
                    }

                    Design.IronIconButton {
                        id: rallyButton

                        objectName: "barracksRallyButton"
                        Layout.preferredWidth: Design.Metrics.minTouchTarget
                        Layout.preferredHeight: Design.Metrics.minTouchTarget
                        Layout.alignment: Qt.AlignVCenter
                        padding: 0
                        tooltip: qsTr("Set where newly recruited units will gather")
                        accessibleName: qsTr("Set barracks rally point")
                        blocked: root.prod.has_barracks !== true
                        disabledReason: qsTr("Select a barracks before setting a rally point")
                        onClicked: root.rally_requested()

                        contentItem: Item {
                            Design.IronVectorIcon {
                                anchors.centerIn: parent
                                width: Design.Metrics.iconMedium
                                height: width
                                iconId: "rally"
                                tint: rallyButton.interactive ? Design.Theme.textPrimary : Design.Theme.textDisabled
                                monochrome: !rallyButton.interactive
                            }
                        }
                    }
                }
            }
        }

        Item {
            id: gridViewport

            Layout.fillWidth: true
            Layout.fillHeight: true

            GridView {
                id: recruitGrid

                objectName: "barracksRecruitGrid"
                readonly property int trackWidth: Math.max(1, width - root.listGutter)
                readonly property int columns: Math.max(1, Math.min(root.maxColumns, Math.floor(trackWidth / root.minCardWidth)))
                readonly property int cardWidth: cellWidth - root.cardGap
                readonly property int bodyWidth: Math.max(Design.A11y.scaled(40), cardWidth - root.cardHeight - Design.Metrics.space4 * 2)
                readonly property int costPitch: Math.min(Design.A11y.scaled(46), Math.floor(bodyWidth / Math.max(1, root.costColumns)))
                readonly property int wholeRows: Math.max(1, Math.floor(gridViewport.height / cellHeight))
                readonly property bool overflowing: contentHeight > height

                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                height: Math.min(parent.height, wholeRows * cellHeight)
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                snapMode: GridView.SnapToRow
                keyNavigationWraps: false
                model: root.cards

                cacheBuffer: contentHeight
                cellWidth: Math.floor(trackWidth / columns)
                cellHeight: root.cardHeight + root.cardGap

                ScrollBar.vertical: Design.IronScrollBar {
                    objectName: "barracksRecruitScrollBar"
                }

                delegate: Item {
                    required property var modelData
                    required property int index

                    width: recruitGrid.cellWidth
                    height: recruitGrid.cellHeight

                    RecruitCard {
                        objectName: "recruitCard_" + modelData.unit_type
                        anchors.left: parent.left
                        anchors.top: parent.top
                        width: recruitGrid.cardWidth
                        height: root.cardHeight

                        panel: root.panel
                        prod: root.prod
                        unit_type: modelData.unit_type
                        fallback_name: modelData.fallback_name
                        fallback_build_time: modelData.build_time
                        cost_pitch: recruitGrid.costPitch
                        hotkey_text: index < 9 ? ("Alt+" + (index + 1)) : ""
                        tooltip_text: panel ? panel.recruit_tooltip(unit_info, modelData.fallback_name, modelData.build_time, modelData.carthage_only === true) : ""
                        onRecruit_requested: function (unitType) {
                            root.recruit_requested(unitType);
                        }
                        onDetails_requested: function (unitType, nation) {
                            root.details_requested(unitType, nation);
                        }
                    }
                }
            }
        }
    }
}
