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
    property var status: ({})
    property bool open: false
    // What the pages show. A closed bag's status no longer says what is in it, so
    // the last of it stays until the panel has faded.
    property var equipment: ({})
    property int tab: 0
    readonly property var progress: equipment && equipment.progress ? equipment.progress : ({})
    readonly property var market: equipment && equipment.market ? equipment.market : ({})
    readonly property int tabCount: progress.level > 0 ? 3 : 1
    property string selectedKey: ""
    // The simulation may decline an order, so nothing is said on the click.
    // Every new status is asked instead: it has the words once it shows the
    // order done, and nothing until then.
    property var answer: null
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
    readonly property string handsSignature: JSON.stringify(equipment.slots || [])
    readonly property string bagSignature: JSON.stringify(equipment.bag || [])
    readonly property var hands: JSON.parse(handsSignature)
    readonly property var bag: JSON.parse(bagSignature)
    readonly property int capacity: equipment && equipment.capacity !== undefined ? Number(equipment.capacity) : 0
    readonly property int count: equipment && equipment.count !== undefined ? Number(equipment.count) : 0
    readonly property bool full: equipment && equipment.full === true
    // Everything he carries, what he holds first.
    readonly property var held: hands.filter(hand => hand.filled).map(hand => hand.item)
    readonly property var carried: held.concat(bag)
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
        return carried.find(item => item.key === key) || null;
    }

    // The newest find, else the weapon looked at last, else the one in hand.
    function pick_first() {
        var finds = bag.filter(item => item.is_new).sort((a, b) => b.serial - a.serial);
        var first = finds[0] || selectedItem || carried[0];
        if (first)
            selectedKey = first.key;
    }

    function select(key) {
        if (panel.selectedKey !== key)
            Design.UiSound.hover();
        panel.selectedKey = key;
        panel.feedback = "";
    }

    function reveal_selection() {
        if (open && tab === 0 && packIndex >= 0)
            packArea.reveal(packIndex);
    }

    onPackIndexChanged: Qt.callLater(reveal_selection)
    onSelectedKeyChanged: details.reset_scroll()

    // `words` is handed every new status and returns what to say about it.
    function expect(words) {
        Design.UiSound.activate();
        feedback = "";
        answer = words;
        feedbackTimer.restart();
    }

    function refuse(reason) {
        Design.UiSound.warning();
        show_feedback(reason, Design.Theme.warning);
    }

    function try_equip(item) {
        if (!item)
            return;
        if (item.equipped === true) {
            show_feedback(qsTr("Already in hand."), Design.Theme.textSecondary);
            return;
        }
        expect(() => {
                var now = find_item(item.key);
                return now && now.equipped ? qsTr("Now in hand: %1").arg(now.name) : "";
            });
        equipRequested(item.key);
    }

    function try_drop(item) {
        if (!item || item.equipped === true)
            return;
        var place = bag.findIndex(held => held.key === item.key);
        expect(() => {
                if (find_item(item.key))
                    return "";
                if (selectedKey === item.key && bag.length)
                    selectedKey = bag[Math.min(place, bag.length - 1)].key;
                return qsTr("Left on the ground: %1").arg(item.name);
            });
        dropRequested(item.key);
    }

    function show_tab(index) {
        if (tab === index)
            return;
        tab = index;
        Design.UiSound.tabSwitch();
    }

    function switch_tab(step) {
        show_tab((tab + tabCount + step) % tabCount);
    }

    onTabChanged: {
        feedback = "";
        Qt.callLater(reveal_selection);
    }

    // Keyboard: the arrows (or the movement keys) walk the selection over
    // the hand slots and the pack grid, as the eye reads them.
    function navigate(dx, dy) {
        if (tab !== 0)
            return choices.navigate(dx, dy);
        if (!selectedItem) {
            pick_first();
            return selectedItem !== null;
        }
        const next = packIndex < 0 ? from_hand(dx, dy) : from_pack(dx, dy);
        if (!next)
            return false;
        select(next.key);
        return true;
    }

    function from_hand(dx, dy) {
        const row = held.indexOf(selectedItem);
        if (dy && held[row + dy])
            return held[row + dy];
        if (dx > 0)
            return bag[Math.min(bag.length - 1, row * packArea.columns)];
        return null;
    }

    function from_pack(dx, dy) {
        const columns = packArea.columns;
        const column = packIndex % columns;
        if (dx < 0 && !column)
            return held[Math.min(held.length - 1, Math.floor(packIndex / columns))];
        if (dx < 0 || (dx > 0 && column < columns - 1))
            return bag[packIndex + dx];
        if (!dy)
            return null;
        const next = packIndex + dy * columns;
        // A short final row ends on its last occupied slot.
        return next - column < bag.length ? bag[Math.min(next, bag.length - 1)] : null;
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

    // The page the HUD's own hint promises: the merchant he stands before, a
    // weapon he has just taken, a point to spend.
    function promised_tab() {
        if (market.in_reach === true)
            return 2;
        return equipment.unseen > 0 || !(progress.points > 0) ? 0 : 1;
    }

    function follow_status() {
        var opened = status && status.equipment_bag_open === true;
        if (opened || !visible)
            equipment = status && status.equipment ? status.equipment : ({});
        // Confirm only after the new model bindings have settled. The change
        // signal for equipment itself can fire while hands still hold old data.
        if (opened && open)
            confirm_order();
        open = opened;
    }

    onStatusChanged: follow_status()
    onVisibleChanged: follow_status()

    onOpenChanged: {
        answer = null;
        feedback = "";
        if (!open)
            return;
        Design.UiSound.panelOpen();
        tab = Math.min(tabCount - 1, promised_tab());
        // What he carries comes with the same status; wait for it to arrive.
        Qt.callLater(pick_first);
        Qt.callLater(reveal_selection);
    }

    function confirm_order() {
        if (!open || !carried.length)
            return;
        const words = answer ? answer(equipment) : "";
        if (words) {
            answer = null;
            show_feedback(words, Design.Theme.success);
        }
        if (!selectedItem)
            pick_first();
    }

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
            panel.answer = null;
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
                    onClicked: panel.show_tab(index)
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
    RpgEquipmentHands {
        id: handsColumn

        bagPanel: panel
        visible: panel.tab === 0
        anchors.left: parent.left
        anchors.leftMargin: s(18)
        anchors.top: headerRule.bottom
        anchors.topMargin: s(14)
        width: Math.min(s(250), panel.width * 0.23)
        available: footer.y - y - s(10)
    }

    RpgEquipmentDetails {
        id: details

        bagPanel: panel
        visible: panel.tab === 0
        anchors.right: parent.right
        anchors.rightMargin: s(18)
        anchors.top: headerRule.bottom
        anchors.topMargin: s(14)
        anchors.bottom: footer.top
        anchors.bottomMargin: s(10)
        width: Math.min(s(370), panel.width * 0.39)
    }

    RpgEquipmentPack {
        id: packArea

        bagPanel: panel
        visible: panel.tab === 0
        anchors.left: handsColumn.right
        anchors.leftMargin: s(16)
        anchors.right: details.left
        anchors.rightMargin: s(16)
        anchors.top: headerRule.bottom
        anchors.topMargin: s(14)
        anchors.bottom: footer.top
        anchors.bottomMargin: s(10)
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
            text: panel.tab === 0 ? qsTr("Enter equips · Del, right-click or ✕ drops · [%1] picks up from the ground").arg(panel.key_for("commander.take_weapon")) : panel.tab === 1 ? qsTr("Arrows select · Enter spends one skill point") : qsTr("Arrows select · Enter buys, then puts a weapon in hand")
            color: alpha(panel.bone, 0.5)
            font.family: Design.Typography.family
            font.pixelSize: panel.fs(Design.Typography.caption)
        }
    }
}
