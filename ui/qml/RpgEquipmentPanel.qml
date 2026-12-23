import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// The commander's equipment, opened with the bag key: the two hands on the
// left, the pack in the middle, and on the right everything about the weapon
// picked, with its numbers against the one in hand. Every number comes from
// the simulation through the status map, so what is printed is what fights.
Item {
    id: panel

    // The overlay that hosts the panel: its scaling, colours and key names.
    property var host: null
    property var equipment: ({})
    property bool open: false
    property int tab: 0
    readonly property var progress: equipment && equipment.progress ? equipment.progress : ({})
    readonly property var market: equipment && equipment.market ? equipment.market : ({})
    readonly property int tabCount: progress.level > 0 ? 3 : 1
    property string selectedKey: ""
    property var pendingOrder: null
    property string feedback: ""
    property color feedbackColor: Design.Theme.parchment

    signal equipRequested(string key)
    signal dropRequested(string key)
    signal learnRequested(string key)
    signal buyRequested(string key)
    signal closeRequested

    // The HUD polls the status every 100 ms and every poll is a new object.
    // The models below change only when what they show changes, so cards are
    // not rebuilt under the pointer and icons are not repainted for nothing.
    property var hands: []
    property var bag: []
    property string handsSignature: ""
    property string bagSignature: ""
    readonly property int capacity: equipment && equipment.capacity !== undefined ? Number(equipment.capacity) : 0
    readonly property int count: equipment && equipment.count !== undefined ? Number(equipment.count) : 0
    readonly property bool full: equipment && equipment.full === true
    readonly property var selectedItem: find_item(selectedKey)
    readonly property int packIndex: bag.findIndex(item => item.key === selectedKey)
    readonly property bool narrow: width < s(940)

    readonly property color ordinaryColor: Qt.rgba(0.86, 0.82, 0.72, 1.0)
    readonly property color improvedColor: Qt.rgba(0.38, 0.66, 1.0, 1.0)
    readonly property color rareColor: Qt.rgba(1.0, 0.74, 0.24, 1.0)
    readonly property color plate: Design.Theme.backgroundDeep
    readonly property color bronze: Design.Theme.accent
    readonly property color bronzeBright: Design.Theme.focus
    readonly property color bone: Design.Theme.parchment

    function s(value) {
        return host ? host.scaled(value) : value;
    }

    function fs(rung) {
        return host ? host.fontSize(rung) : rung;
    }

    function alpha(base, a) {
        return Qt.rgba(base.r, base.g, base.b, a);
    }

    function key_for(actionId) {
        return host ? host.key_for(actionId) : "?";
    }

    function tier_color(tier) {
        if (tier === "rare")
            return panel.rareColor;
        if (tier === "improved")
            return panel.improvedColor;
        return panel.ordinaryColor;
    }

    function find_item(key) {
        if (!key || key.length === 0)
            return null;
        for (var i = 0; i < hands.length; ++i) {
            if (hands[i].filled && hands[i].item.key === key)
                return hands[i].item;
        }
        for (var j = 0; j < bag.length; ++j) {
            if (bag[j].key === key)
                return bag[j];
        }
        return null;
    }

    function first_selection() {
        var newest = null;
        for (var j = 0; j < bag.length; ++j) {
            if (bag[j].is_new && (!newest || bag[j].serial > newest.serial))
                newest = bag[j];
        }
        if (newest)
            return newest.key;
        if (find_item(selectedKey))
            return selectedKey;
        for (var i = 0; i < hands.length; ++i) {
            if (hands[i].filled)
                return hands[i].item.key;
        }
        return bag.length > 0 ? bag[0].key : "";
    }

    function select(key) {
        if (panel.selectedKey !== key)
            Design.UiSound.hover();
        panel.selectedKey = key;
        panel.feedback = "";
    }

    function reveal_selection() {
        if (open && tab === 0 && packIndex >= 0)
            packGrid.positionViewAtIndex(packIndex, GridView.Contain);
    }

    onPackIndexChanged: Qt.callLater(reveal_selection)
    onSelectedKeyChanged: detailScroll.contentY = 0

    // The simulation can decline an order. Only acknowledge the change
    // when the next inventory actually contains the requested result.
    function expect_order(action, key) {
        feedback = "";
        pendingOrder = {
            "action": action,
            "key": key
        };
        feedbackTimer.restart();
    }

    function confirm_order(previousBag) {
        if (!open || !pendingOrder || !hands.length)
            return;
        var key = pendingOrder.key;
        var now = find_item(key);
        if (pendingOrder.action === "buy") {
            var received = bag.find(item => item.id === key);
            if (!received)
                return;
            selectedKey = received.key;
            show_feedback(qsTr("Added to pack · %1").arg(received.name), Design.Theme.success);
        } else if (pendingOrder.action === "equip" && now && now.equipped) {
            show_feedback(qsTr("Now in hand: %1").arg(now.name), Design.Theme.success);
        } else if (pendingOrder.action === "drop" && !now) {
            var index = previousBag.findIndex(item => item.key === key);
            if (index < 0)
                return;
            if (selectedKey === key && bag.length)
                selectedKey = bag[Math.min(index, bag.length - 1)].key;
            show_feedback(qsTr("Left on the ground: %1").arg(previousBag[index].name), Design.Theme.textSecondary);
        } else {
            return;
        }
        pendingOrder = null;
    }

    function try_equip(item) {
        if (!item)
            return;
        if (item.equipped === true) {
            panel.show_feedback(qsTr("Already in hand."), Design.Theme.textSecondary);
            return;
        }
        if (item.can_wield !== true) {
            Design.UiSound.warning();
            panel.show_feedback(String(item.refusal), Design.Theme.warning);
            return;
        }
        Design.UiSound.activate();
        panel.expect_order("equip", item.key);
        panel.equipRequested(item.key);
    }

    function try_drop(item) {
        if (!item || item.equipped === true)
            return;
        Design.UiSound.activate();
        panel.expect_order("drop", item.key);
        panel.dropRequested(item.key);
    }

    function switch_tab(step) {
        tab = (tab + tabCount + step) % tabCount;
    }

    onTabChanged: {
        feedback = "";
        Qt.callLater(reveal_selection);
        if (open)
            Design.UiSound.tabSwitch();
    }

    // Keyboard: the arrows (or the movement keys) walk the selection over
    // the hand slots and the pack grid, as the eye reads them.
    function navigate(dx, dy) {
        if (tab !== 0)
            return choices.navigate(dx, dy);
        var filledHands = [];
        for (var i = 0; i < hands.length; ++i) {
            if (hands[i].filled)
                filledHands.push(hands[i].item.key);
        }
        var columns = packGrid.columns;
        var handIndex = filledHands.indexOf(selectedKey);
        var bagIndex = packIndex;
        var next = "";
        if (handIndex < 0 && bagIndex < 0) {
            next = first_selection();
        } else if (handIndex >= 0) {
            if (dy !== 0 && handIndex + dy >= 0 && handIndex + dy < filledHands.length)
                next = filledHands[handIndex + dy];
            else if (dx > 0 && bag.length > 0)
                next = bag[Math.min(bag.length - 1, handIndex * columns)].key;
        } else {
            var column = bagIndex % columns;
            if (dx < 0 && column === 0 && filledHands.length > 0)
                next = filledHands[Math.min(filledHands.length - 1, Math.floor(bagIndex / columns))];
            else if (dx < 0 && column > 0)
                next = bag[bagIndex - 1].key;
            else if (dx > 0 && column < columns - 1 && bagIndex + 1 < bag.length)
                next = bag[bagIndex + 1].key;
            else if (dy !== 0 && bagIndex + dy * columns >= 0 && bagIndex + dy * columns < bag.length)
                next = bag[bagIndex + dy * columns].key;
            else if (dy > 0 && bagIndex - column + columns < bag.length)
                next = bag[bag.length - 1].key;
        }
        if (next.length === 0)
            return false;
        select(next);
        return true;
    }

    function equip_selected() {
        if (tab === 0)
            try_equip(selectedItem);
        else
            choices.activate();
    }

    function drop_selected() {
        if (tab === 0)
            try_drop(selectedItem);
    }

    function show_feedback(text, color) {
        panel.feedback = text;
        panel.feedbackColor = color;
        feedbackTimer.restart();
    }

    onOpenChanged: {
        if (open) {
            // The prompt at a stall offers its merchant, so that is what opens.
            tab = market.in_reach === true ? tabCount - 1 : 0;
            if (hands.length || bag.length)
                selectedKey = first_selection();
            Qt.callLater(reveal_selection);
        } else {
            pendingOrder = null;
            feedback = "";
        }
    }
    function refresh_models() {
        var previousBag = panel.bag;
        var empty = !panel.hands.length && !panel.bag.length;
        var nextHands = equipment && equipment.slots ? equipment.slots : [];
        var nextBag = equipment && equipment.bag ? equipment.bag : [];
        var handsKey = JSON.stringify(nextHands);
        if (handsKey !== panel.handsSignature) {
            panel.handsSignature = handsKey;
            panel.hands = nextHands;
        }
        var bagKey = JSON.stringify(nextBag);
        if (bagKey !== panel.bagSignature) {
            panel.bagSignature = bagKey;
            panel.bag = nextBag;
        }
        if (open && (hands.length || bag.length)) {
            confirm_order(previousBag);
            if (empty || !find_item(selectedKey))
                selectedKey = first_selection();
        }
    }

    onEquipmentChanged: refresh_models()
    Component.onCompleted: refresh_models()

    opacity: open ? 1.0 : 0.0
    enabled: open
    visible: opacity > 0.0
    scale: open ? 1.0 : 0.97

    Behavior on opacity  {
        NumberAnimation {
            duration: Design.Motion.fast
        }
    }
    Behavior on scale  {
        NumberAnimation {
            duration: Design.Motion.fast
            easing.type: Easing.OutCubic
        }
    }

    Timer {
        id: feedbackTimer
        interval: 2600
        onTriggered: {
            panel.feedback = "";
            panel.pendingOrder = null;
        }
    }

    // Swallows clicks so nothing behind the panel is ordered about.
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        hoverEnabled: true
        cursorShape: Qt.ArrowCursor
        onWheel: function (wheel) {
            wheel.accepted = true;
        }
    }

    // Enchanted steel glows through the plate it lies on.
    component MagicGlow: Rectangle {
        property string magic: ""

        visible: magic.length > 0
        height: width
        radius: width / 2
        color: visible ? alpha(Qt.color(magic), 0.12 + 0.06 * (host ? host.slowPulse : 0)) : "transparent"
    }

    // A slot for a weapon: the picked one is pressed in on leather, the rest are
    // sockets, and the grade is a band of colour along the foot.
    component WeaponSlot: Item {
        property bool filled: false
        property bool selected: false
        property bool hovered: false
        property color grade: "transparent"

        anchors.fill: parent

        Design.IronWell {
            anchors.fill: parent
            visible: !parent.filled
            fillOpacity: 0.6
            chamfer: s(5)
        }

        Design.IronRowFace {
            anchors.fill: parent
            visible: parent.filled
            selected: parent.selected
            hovered: parent.hovered
        }

        Rectangle {
            visible: parent.filled
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.leftMargin: s(6)
            anchors.rightMargin: s(6)
            anchors.bottomMargin: 2
            height: s(parent.selected ? 4 : 3)
            color: parent.grade
        }
    }

    Design.IronPlate {
        id: frame
        anchors.fill: parent
        fillOpacity: 0.97
        chamfer: s(14)
        rivets: true

        Design.IronShadow {
            chamfer: s(14)
            spread: s(16)
        }
    }

    // Header: title, pack count, close hint.
    Item {
        id: header
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: s(18)
        height: s(40)

        Row {
            id: tabs
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            spacing: s(6)

            Repeater {
                model: panel.tabCount
                delegate: Design.IronButton {
                    required property int index
                    objectName: "rpgBagTab_" + index
                    focusPolicy: Qt.NoFocus
                    width: Math.min(panel.s(176), (header.width - capacityBadge.width - closeButton.width - panel.s(46)) / panel.tabCount)
                    height: header.height
                    flat: true
                    lit: panel.tab === index
                    uiSound: "none"
                    text: index === 0 ? qsTr("Equipment") : index === 2 ? qsTr("Merchant") : panel.progress.points > 0 ? qsTr("Skills +%1").arg(panel.progress.points) : qsTr("Skills")
                    onClicked: panel.tab = index
                }
            }
        }

        Design.IronBadge {
            id: capacityBadge
            objectName: "rpgEquipmentCapacity"
            anchors.left: tabs.right
            anchors.leftMargin: s(18)
            anchors.verticalCenter: parent.verticalCenter
            text: panel.full ? qsTr("Pack full %1 / %2").arg(panel.count).arg(panel.capacity) : qsTr("Pack %1 / %2").arg(panel.count).arg(panel.capacity)
            tone: panel.full ? Design.Theme.warning : panel.bone
            pixelSize: panel.fs(Design.Typography.caption)
        }

        Text {
            visible: x > capacityBadge.x + capacityBadge.width + s(8)
            anchors.right: closeButton.left
            anchors.rightMargin: s(12)
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("[%1] close").arg(panel.key_for("commander.equipment_bag"))
            color: alpha(panel.bone, 0.6)
            font.family: Design.Typography.family
            font.pixelSize: panel.fs(Design.Typography.caption)
        }

        Item {
            id: closeButton
            objectName: "rpgEquipmentClose"
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            width: s(30)
            height: s(30)

            Design.IronPlate {
                anchors.fill: parent
                fill: Qt.lighter(Design.Theme.panelIron, closeArea.containsMouse ? 1.5 : 1.16)
                recessed: closeArea.pressed
                chamfer: s(3)
            }

            Text {
                anchors.centerIn: parent
                text: "✕"
                color: panel.bone
                font.pixelSize: panel.fs(Design.Typography.label)
            }

            MouseArea {
                id: closeArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: panel.closeRequested()
            }
        }
    }

    Design.IronDivider {
        id: headerRule
        anchors.top: header.bottom
        anchors.topMargin: s(10)
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: s(18)
        anchors.rightMargin: s(18)
    }

    // ── Hands ────────────────────────────────────────────────────────────
    Column {
        id: handsColumn
        visible: panel.tab === 0
        objectName: "rpgEquipmentHands"
        anchors.left: parent.left
        anchors.leftMargin: s(18)
        anchors.top: headerRule.bottom
        anchors.topMargin: s(14)
        width: Math.min(s(250), panel.width * 0.23)
        spacing: s(12)
        readonly property real available: footer.y - y - s(10)
        readonly property real slotHeight: Math.min(s(150), (available - handsTitle.height - 2 * spacing) / 2)

        Text {
            id: handsTitle
            text: qsTr("IN HAND")
            color: alpha(panel.bone, 0.7)
            font.family: Design.Typography.family
            font.pixelSize: panel.fs(Design.Typography.label)
            font.weight: Design.Typography.bold
        }

        Repeater {
            model: panel.hands

            Item {
                id: handCard
                objectName: "rpgEquipmentHand_" + modelData.slot
                readonly property var item: modelData.filled ? modelData.item : null
                readonly property bool selected: item !== null && item.key === panel.selectedKey
                readonly property color tierColor: item !== null ? panel.tier_color(item.tier) : alpha(panel.bone, 0.3)

                width: handsColumn.width
                height: handsColumn.slotHeight

                WeaponSlot {
                    filled: handCard.item !== null
                    selected: handCard.selected
                    hovered: handArea.containsMouse
                    grade: handCard.tierColor
                }

                MagicGlow {
                    anchors.centerIn: handIcon
                    width: handIcon.width * 0.8
                    magic: handCard.item !== null ? String(handCard.item.magic_color) : ""
                }

                WeaponIcon {
                    id: handIcon
                    anchors.left: parent.left
                    anchors.leftMargin: s(8)
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.min(s(118), parent.width * 0.4, parent.height * 0.8)
                    height: width
                    icon: handCard.item !== null ? handCard.item.icon : ({
                            "kind": modelData.slot === "ranged" ? "bow" : "sword"
                        })
                    dimmed: handCard.item === null
                }

                Column {
                    anchors.left: handIcon.right
                    anchors.leftMargin: s(6)
                    anchors.right: parent.right
                    anchors.rightMargin: s(10)
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: s(4)

                    Text {
                        width: parent.width
                        elide: Text.ElideRight
                        text: String(modelData.slot_label)
                        color: alpha(panel.bone, 0.55)
                        font.family: Design.Typography.family
                        font.pixelSize: panel.fs(Design.Typography.eyebrow)
                    }

                    Text {
                        width: parent.width
                        text: handCard.item !== null ? handCard.item.name : (modelData.usable ? qsTr("Empty") : qsTr("Not carried"))
                        color: handCard.item !== null ? panel.bone : alpha(panel.bone, 0.45)
                        wrapMode: Text.WordWrap
                        maximumLineCount: handsColumn.slotHeight < s(120) ? 2 : 3
                        elide: Text.ElideRight
                        font.family: Design.Typography.family
                        font.pixelSize: panel.fs(Design.Typography.label)
                        font.weight: Design.Typography.bold
                    }

                    Text {
                        visible: handCard.item !== null && handsColumn.slotHeight >= s(120)
                        width: parent.width
                        elide: Text.ElideRight
                        text: handCard.item !== null ? [handCard.item.tier_label, handCard.item.magic_label].filter(part => String(part).length > 0).join(", ") : ""
                        color: handCard.tierColor
                        font.family: Design.Typography.family
                        font.pixelSize: panel.fs(Design.Typography.caption)
                        font.weight: Design.Typography.bold
                    }

                    Text {
                        visible: handCard.item === null && !modelData.usable && handsColumn.slotHeight >= s(140) && !panel.narrow
                        width: parent.width
                        wrapMode: Text.WordWrap
                        text: qsTr("This commander fights without a bow.")
                        color: alpha(panel.bone, 0.45)
                        font.family: Design.Typography.family
                        font.pixelSize: panel.fs(Design.Typography.caption)
                    }
                }

                MouseArea {
                    id: handArea
                    anchors.fill: parent
                    hoverEnabled: true
                    enabled: handCard.item !== null
                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onClicked: panel.select(handCard.item.key)
                }
            }
        }

        Text {
            width: handsColumn.width
            visible: handsTitle.height + 2 * handsColumn.slotHeight + 3 * handsColumn.spacing + implicitHeight <= handsColumn.available
            wrapMode: Text.WordWrap
            text: qsTr("A commander always holds a weapon: taking one from the pack puts the one in hand in its place.")
            color: alpha(panel.bone, 0.45)
            font.family: Design.Typography.family
            font.pixelSize: panel.fs(Design.Typography.caption)
        }
    }

    // ── Details ──────────────────────────────────────────────────────────
    Design.IronWell {
        id: details
        visible: panel.tab === 0
        objectName: "rpgEquipmentDetails"
        readonly property var item: panel.selectedItem
        readonly property color tierColor: item !== null ? panel.tier_color(item.tier) : panel.bronze

        anchors.right: parent.right
        anchors.rightMargin: s(18)
        anchors.top: headerRule.bottom
        anchors.topMargin: s(14)
        anchors.bottom: footer.top
        anchors.bottomMargin: s(10)
        width: Math.min(s(370), panel.width * 0.39)
        chamfer: s(8)

        Text {
            visible: details.item === null
            anchors.centerIn: parent
            width: parent.width - s(40)
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: qsTr("Pick a weapon to see what it does.")
            color: alpha(panel.bone, 0.5)
            font.family: Design.Typography.family
            font.pixelSize: panel.fs(Design.Typography.body)
        }

        Flickable {
            id: detailScroll
            objectName: "rpgEquipmentDetailScroll"
            visible: details.item !== null
            anchors.fill: parent
            anchors.margins: s(14)
            anchors.bottomMargin: actions.height + s(22)
            contentHeight: detailColumn.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds

            Column {
                id: detailColumn
                width: detailScroll.width
                spacing: s(8)

                Item {
                    width: parent.width
                    height: s(92)

                    MagicGlow {
                        anchors.centerIn: bigIcon
                        width: bigIcon.width * 0.85
                        magic: details.item !== null ? String(details.item.magic_color) : ""
                    }

                    WeaponIcon {
                        id: bigIcon
                        objectName: "rpgEquipmentDetailIcon"
                        anchors.centerIn: parent
                        width: s(92)
                        height: s(92)
                        icon: details.item !== null ? details.item.icon : ({})
                        dimmed: details.item !== null && details.item.can_wield !== true
                    }
                }

                Text {
                    objectName: "rpgEquipmentDetailName"
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    maximumLineCount: 3
                    elide: Text.ElideRight
                    text: details.item !== null ? details.item.name : ""
                    color: panel.bone
                    font.family: Design.Typography.titleFamily
                    font.pixelSize: panel.fs(Design.Typography.subheading)
                    font.weight: Design.Typography.bold
                    font.capitalization: Font.AllUppercase
                    font.hintingPreference: Design.Typography.titleHinting
                    font.kerning: true
                }

                Flow {
                    width: parent.width
                    spacing: s(6)
                    layoutDirection: Qt.LeftToRight

                    Repeater {
                        model: details.item === null ? [] : [{
                                "text": details.item.tier_label,
                                "color": details.tierColor
                            }, {
                                "text": details.item.family_label,
                                "color": panel.bone
                            }].concat(String(details.item.magic_label).length > 0 ? [{
                                    "text": details.item.magic_label,
                                    "color": Qt.color(details.item.magic_color)
                                }] : []).concat([{
                                    "text": details.item.equipped ? qsTr("In hand") : qsTr("In pack"),
                                    "color": details.item.equipped ? panel.bronzeBright : alpha(panel.bone, 0.7)
                                }])

                        Design.IronBadge {
                            text: String(modelData.text)
                            tone: modelData.color
                            pixelSize: panel.fs(Design.Typography.caption)
                        }
                    }
                }

                Text {
                    objectName: "rpgEquipmentMastery"
                    visible: text.length > 0
                    width: parent.width
                    wrapMode: Text.WordWrap
                    text: details.item !== null && details.item.mastery ? details.item.mastery : ""
                    color: details.item !== null && details.item.favoured === true ? Design.Theme.success : alpha(panel.bone, 0.68)
                    font.family: Design.Typography.family
                    font.pixelSize: panel.fs(Design.Typography.caption)
                    font.weight: Design.Typography.bold
                }

                Text {
                    visible: details.item !== null && details.item.compared === true
                    width: parent.width
                    wrapMode: Text.WordWrap
                    text: qsTr("Compared with the weapon in hand")
                    color: alpha(panel.bone, 0.5)
                    font.family: Design.Typography.family
                    font.pixelSize: panel.fs(Design.Typography.caption)
                    font.italic: true
                }

                Repeater {
                    objectName: "rpgEquipmentStats"
                    model: details.item !== null ? details.item.stats : []

                    Item {
                        objectName: "rpgEquipmentStat_" + modelData.key
                        width: detailColumn.width
                        height: s(31)

                        Text {
                            id: statLabel
                            anchors.left: parent.left
                            anchors.top: parent.top
                            text: modelData.label
                            color: alpha(panel.bone, 0.78)
                            font.family: Design.Typography.family
                            font.pixelSize: panel.fs(Design.Typography.caption)
                        }

                        Text {
                            id: statDelta
                            anchors.right: parent.right
                            anchors.top: parent.top
                            visible: String(modelData.delta).length > 0
                            text: (modelData.trend > 0 ? "▲ " : (modelData.trend < 0 ? "▼ " : "")) + modelData.delta
                            color: modelData.trend > 0 ? Design.Theme.success : (modelData.trend < 0 ? Design.Theme.danger : alpha(panel.bone, 0.6))
                            font.family: Design.Typography.family
                            font.pixelSize: panel.fs(Design.Typography.caption)
                            font.weight: Design.Typography.bold
                        }

                        Text {
                            anchors.right: statDelta.visible ? statDelta.left : parent.right
                            anchors.rightMargin: statDelta.visible ? s(8) : 0
                            anchors.top: parent.top
                            text: modelData.value
                            color: panel.bone
                            font.family: Design.Typography.family
                            font.pixelSize: panel.fs(Design.Typography.label)
                            font.weight: Design.Typography.bold
                        }

                        RpgMeter {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: s(2)
                            height: Math.max(6, s(7))
                            value: Math.max(0.04, Number(modelData.bar))
                            fillColor: modelData.trend > 0 ? Design.Theme.success : (modelData.trend < 0 ? Design.Theme.danger : details.tierColor)
                            crest: false
                        }
                    }
                }

                Design.IronPlate {
                    visible: details.item !== null && String(details.item.magic_text).length > 0
                    width: parent.width
                    height: magicText.implicitHeight + s(16)
                    fill: visible ? Qt.tint(Design.Theme.panelIron, alpha(Qt.color(details.item.magic_color), 0.14)) : Design.Theme.panelIron
                    chamfer: s(4)

                    Text {
                        id: magicText
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.margins: s(8)
                        wrapMode: Text.WordWrap
                        text: details.item !== null ? details.item.magic_text : ""
                        color: details.item !== null && String(details.item.magic_color).length > 0 ? Qt.lighter(Qt.color(details.item.magic_color), 1.25) : panel.bone
                        font.family: Design.Typography.family
                        font.pixelSize: panel.fs(Design.Typography.caption)
                        font.weight: Design.Typography.bold
                    }
                }

                Text {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    text: details.item !== null ? details.item.description : ""
                    visible: text.length > 0
                    color: alpha(panel.bone, 0.68)
                    font.family: Design.Typography.displayFamily
                    font.pixelSize: panel.fs(Design.Typography.caption)
                    font.italic: true
                }

                Text {
                    objectName: "rpgEquipmentRefusal"
                    visible: details.item !== null && details.item.can_wield !== true
                    width: parent.width
                    wrapMode: Text.WordWrap
                    text: details.item !== null ? details.item.refusal : ""
                    color: Design.Theme.warning
                    font.family: Design.Typography.family
                    font.pixelSize: panel.fs(Design.Typography.caption)
                    font.weight: Design.Typography.bold
                }
            }
        }

        // More below: the last lines fade out and a thin bar shows where the
        // view sits, so a long weapon's text is not mistaken for cut off.
        Rectangle {
            visible: detailScroll.visible && detailScroll.contentY + detailScroll.height < detailScroll.contentHeight - 2
            anchors.left: detailScroll.left
            anchors.right: detailScroll.right
            anchors.bottom: detailScroll.bottom
            height: s(28)
            gradient: Gradient {
                GradientStop {
                    position: 0.0
                    color: "transparent"
                }
                GradientStop {
                    position: 1.0
                    color: Qt.rgba(panel.plate.r, panel.plate.g, panel.plate.b, 0.92)
                }
            }
        }

        Rectangle {
            objectName: "rpgEquipmentDetailScrollbar"
            visible: detailScroll.visible && detailScroll.contentHeight > detailScroll.height + 2
            x: detailScroll.x + detailScroll.width + s(5)
            y: detailScroll.y + detailScroll.visibleArea.yPosition * detailScroll.height
            width: s(3)
            height: Math.max(s(18), detailScroll.visibleArea.heightRatio * detailScroll.height)
            color: Design.Theme.borderStrong
        }

        Row {
            id: actions
            visible: details.item !== null
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: s(14)
            height: s(40)
            spacing: s(10)

            Item {
                id: equipButton
                objectName: "rpgEquipmentEquip"
                readonly property bool blocked: details.item === null || details.item.equipped === true || details.item.can_wield !== true
                width: details.item !== null && details.item.equipped !== true ? (actions.width - s(10)) * 0.62 : actions.width
                height: parent.height

                Design.IronPlate {
                    readonly property color order: Qt.darker(Design.Theme.selection, Design.Theme.highContrast ? 2.4 : 1.25)

                    anchors.fill: parent
                    fill: equipButton.blocked ? Design.Theme.surfaceDisabled : equipArea.containsMouse && !equipArea.pressed ? Qt.lighter(order, 1.22) : order
                    bevel: equipButton.blocked ? 0.4 : 1
                    recessed: equipArea.pressed && !equipButton.blocked
                    chamfer: s(4)
                }

                Text {
                    anchors.centerIn: parent
                    text: details.item !== null && details.item.equipped === true ? qsTr("IN HAND") : qsTr("EQUIP")
                    color: equipButton.blocked ? alpha(panel.bone, 0.45) : panel.bronzeBright
                    font.family: Design.Typography.displayFamily
                    font.pixelSize: panel.fs(Design.Typography.label)
                    font.weight: Design.Typography.bold
                }

                MouseArea {
                    id: equipArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: equipButton.blocked ? Qt.ForbiddenCursor : Qt.PointingHandCursor
                    onClicked: panel.try_equip(details.item)
                }
            }

            Item {
                id: dropButton
                objectName: "rpgEquipmentDrop"
                visible: details.item !== null && details.item.equipped !== true
                width: (actions.width - s(10)) * 0.38
                height: parent.height

                Design.IronPlate {
                    anchors.fill: parent
                    fill: dropArea.containsMouse ? Qt.darker(Design.Theme.danger, 3.2) : Qt.lighter(Design.Theme.panelIron, 1.16)
                    recessed: dropArea.pressed
                    chamfer: s(4)
                }

                Text {
                    anchors.centerIn: parent
                    text: qsTr("DROP")
                    color: dropArea.containsMouse ? Qt.lighter(Design.Theme.danger, 1.8) : panel.bone
                    font.family: Design.Typography.displayFamily
                    font.pixelSize: panel.fs(Design.Typography.label)
                    font.weight: Design.Typography.bold
                }

                MouseArea {
                    id: dropArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: panel.try_drop(details.item)
                }
            }
        }
    }

    // ── Pack ─────────────────────────────────────────────────────────────
    Item {
        id: packArea
        visible: panel.tab === 0
        anchors.left: handsColumn.right
        anchors.leftMargin: s(16)
        anchors.right: details.left
        anchors.rightMargin: s(16)
        anchors.top: headerRule.bottom
        anchors.topMargin: s(14)
        anchors.bottom: footer.top
        anchors.bottomMargin: s(10)

        Text {
            id: packTitle
            text: qsTr("PACK")
            color: alpha(panel.bone, 0.7)
            font.family: Design.Typography.family
            font.pixelSize: panel.fs(Design.Typography.label)
            font.weight: Design.Typography.bold
        }

        GridView {
            id: packGrid
            objectName: "rpgEquipmentPack"
            anchors.top: packTitle.bottom
            anchors.topMargin: s(8)
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            readonly property int columns: Math.max(1, Math.floor(width / s(128)))
            cellWidth: Math.floor(width / columns)
            // Shrunk a little when that shows every slot without scrolling.
            readonly property int fittedHeight: Math.floor(height / Math.max(1, Math.ceil(count / columns)))
            cellHeight: fittedHeight >= s(136) ? Math.min(s(156), fittedHeight) : s(156)
            model: Math.max(panel.capacity, panel.bag.length)

            delegate: Item {
                width: packGrid.cellWidth
                height: packGrid.cellHeight
                readonly property var item: index < panel.bag.length ? panel.bag[index] : null

                Item {
                    id: card
                    objectName: item !== null ? "rpgEquipmentCard_" + index : "rpgEquipmentEmpty_" + index
                    readonly property bool selected: parent.item !== null && parent.item.key === panel.selectedKey
                    readonly property color tierColor: parent.item !== null ? panel.tier_color(parent.item.tier) : alpha(panel.bone, 0.2)

                    anchors.fill: parent
                    anchors.margins: s(4)

                    WeaponSlot {
                        filled: card.parent.item !== null
                        selected: card.selected
                        hovered: cardArea.containsMouse
                        grade: card.tierColor
                    }

                    MagicGlow {
                        anchors.centerIn: cardIcon
                        width: cardIcon.width * 0.78
                        magic: card.parent.item !== null ? String(card.parent.item.magic_color) : ""
                    }

                    WeaponIcon {
                        id: cardIcon
                        visible: card.parent.item !== null
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.top: parent.top
                        anchors.topMargin: s(8)
                        width: Math.min(parent.width - s(16), s(86))
                        height: width
                        icon: card.parent.item !== null ? card.parent.item.icon : ({})
                        dimmed: card.parent.item !== null && card.parent.item.can_wield !== true
                    }

                    Text {
                        visible: card.parent.item !== null
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        anchors.margins: s(6)
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                        text: card.parent.item !== null ? card.parent.item.name : ""
                        color: card.parent.item !== null && card.parent.item.can_wield === true ? panel.bone : alpha(panel.bone, 0.55)
                        font.family: Design.Typography.family
                        font.pixelSize: panel.fs(Design.Typography.eyebrow)
                        font.weight: Design.Typography.bold
                    }

                    // New since the pack was last opened.
                    Design.IronBadge {
                        objectName: "rpgEquipmentNewBadge"
                        visible: card.parent.item !== null && card.parent.item.is_new === true
                        anchors.top: parent.top
                        anchors.right: parent.right
                        anchors.margins: s(6)
                        text: qsTr("NEW")
                        tone: panel.bronzeBright
                        pixelSize: Math.max(Design.Typography.minimumSize, panel.fs(Design.Typography.eyebrow) - 1)
                    }

                    // The magic's colour as a gem in the corner.
                    Rectangle {
                        visible: card.parent.item !== null && String(card.parent.item.magic_color).length > 0
                        anchors.top: parent.top
                        anchors.left: parent.left
                        anchors.margins: s(8)
                        width: s(12)
                        height: s(12)
                        rotation: 45
                        color: visible ? Qt.color(card.parent.item.magic_color) : "transparent"
                        border.width: 1
                        border.color: panel.plate
                    }

                    Text {
                        visible: card.parent.item !== null && card.parent.item.can_wield !== true
                        anchors.top: parent.top
                        anchors.left: parent.left
                        anchors.margins: s(6)
                        anchors.topMargin: s(24)
                        text: "⊘"
                        color: Design.Theme.warning
                        font.pixelSize: panel.fs(Design.Typography.label)
                    }

                    MouseArea {
                        id: cardArea
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: card.parent.item !== null
                        cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        onClicked: function (mouse) {
                            if (mouse.button === Qt.RightButton)
                                panel.try_drop(card.parent.item);
                            else
                                panel.select(card.parent.item.key);
                        }
                        onDoubleClicked: function (mouse) {
                            if (mouse.button !== Qt.LeftButton)
                                return;
                            panel.select(card.parent.item.key);
                            panel.try_equip(card.parent.item);
                        }
                    }

                    Item {
                        objectName: "rpgEquipmentCardDrop"
                        visible: card.parent.item !== null && (card.selected || cardArea.containsMouse || cardDropArea.containsMouse)
                        anchors.top: parent.top
                        anchors.right: parent.right
                        anchors.margins: s(6)
                        anchors.topMargin: s(28)
                        width: s(22)
                        height: s(22)

                        Design.IronPlate {
                            anchors.fill: parent
                            fill: cardDropArea.containsMouse ? Qt.darker(Design.Theme.danger, 1.8) : Qt.lighter(Design.Theme.panelIron, 1.16)
                            chamfer: s(3)
                        }

                        Text {
                            anchors.centerIn: parent
                            text: "✕"
                            color: panel.bone
                            font.pixelSize: panel.fs(Design.Typography.caption)
                            font.weight: Design.Typography.bold
                        }

                        MouseArea {
                            id: cardDropArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: panel.try_drop(card.parent.item)
                        }
                    }
                }
            }
        }

        Text {
            objectName: "rpgEquipmentEmptyPack"
            visible: panel.bag.length === 0
            anchors.centerIn: packGrid
            width: packGrid.width * 0.8
            height: Math.min(implicitHeight, packGrid.height - s(28))
            elide: Text.ElideRight
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: qsTr("The pack is empty. Fallen commanders leave their weapons where they fall, and broken shrines give up what they guarded.")
            color: alpha(panel.bone, 0.75)
            font.family: Design.Typography.family
            font.pixelSize: panel.fs(Design.Typography.body)

            Design.IronPlate {
                z: -1
                anchors.fill: parent
                anchors.margins: -s(14)
                chamfer: s(6)
            }
        }
    }

    RpgSkillsAndMarket {
        id: choices
        anchors.top: headerRule.bottom
        anchors.bottom: footer.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: panel.s(14)
        visible: panel.tab !== 0
        bagPanel: panel
    }

    // ── Footer ───────────────────────────────────────────────────────────
    Item {
        id: footer
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: s(18)
        anchors.topMargin: 0
        height: Math.max(s(24), footerHelp.implicitHeight)

        Text {
            objectName: "rpgEquipmentFeedback"
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width * 0.38
            elide: Text.ElideRight
            text: panel.feedback || (panel.tabCount > 1 ? qsTr("PgUp / PgDn switch pages") : "")
            color: panel.feedback ? panel.feedbackColor : alpha(panel.bone, 0.65)
            font.family: Design.Typography.family
            font.pixelSize: panel.fs(Design.Typography.caption)
            font.weight: Design.Typography.bold
        }

        Text {
            id: footerHelp
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width * 0.6
            horizontalAlignment: Text.AlignRight
            wrapMode: Text.WordWrap
            maximumLineCount: 2
            elide: Text.ElideRight
            text: panel.tab === 0 ? qsTr("Enter equips · Del, right-click or ✕ drops · [%1] picks up from the ground").arg(panel.key_for("commander.take_weapon")) : panel.tab === 1 ? qsTr("Arrows select · Enter spends one skill point") : qsTr("Arrows select · Enter buys a weapon for your pack")
            color: alpha(panel.bone, 0.5)
            font.family: Design.Typography.family
            font.pixelSize: panel.fs(Design.Typography.caption)
        }
    }
}
