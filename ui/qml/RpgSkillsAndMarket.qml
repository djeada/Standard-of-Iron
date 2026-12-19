import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// The two pages share a selection, but an order always names the live offer
// or skill. Only a later snapshot can mark it bought or learned.
Item {
    id: page

    required property var bagPanel
    readonly property var progress: bagPanel.progress
    readonly property var market: bagPanel.market
    readonly property bool trading: bagPanel.tab === 2
    readonly property var entries: !visible ? [] : trading ? (market.in_reach && market.offers ? market.offers : []) : (progress.skills || [])

    function navigate(dx, dy) {
        if (grid.count === 0)
            return false;
        if (dx < 0)
            grid.moveCurrentIndexLeft();
        else if (dx > 0)
            grid.moveCurrentIndexRight();
        else if (dy < 0)
            grid.moveCurrentIndexUp();
        else if (dy > 0)
            grid.moveCurrentIndexDown();
        return true;
    }

    function activate() {
        var entry = entries[grid.currentIndex];
        if (!entry || !entry.available || !bagPanel.open)
            return;
        Design.UiSound.activate();
        if (trading)
            bagPanel.buyRequested(entry.id);
        else
            bagPanel.learnRequested(entry.id);
    }

    function action_text(entry) {
        if (!trading) {
            if (entry.learned)
                return qsTr("Learned");
            if (entry.available)
                return qsTr("Learn · 1 point");
            if (entry.requires)
                return qsTr("Requires %1").arg(entry.requires);
            return qsTr("Need 1 point");
        }
        if (entry.owned)
            return qsTr("Claimed");
        if (bagPanel.full)
            return qsTr("Pack full · %1 gold").arg(entry.price);
        return entry.available ? qsTr("Buy · %1 gold").arg(entry.price) : qsTr("Need %1 gold").arg(entry.price || 0);
    }

    onTradingChanged: grid.currentIndex = 0

    Text {
        id: heading
        anchors.left: parent.left
        anchors.right: balance.left
        anchors.leftMargin: bagPanel.s(10)
        anchors.rightMargin: bagPanel.s(12)
        text: page.trading ? page.market.name || qsTr("Merchant") : page.progress.next_xp > 0 ? qsTr("Level %1  ·  %2 / %3 XP").arg(page.progress.level).arg(page.progress.xp).arg(page.progress.next_xp) : qsTr("Level %1  ·  Mastery").arg(page.progress.level || 1)
        color: bagPanel.bronzeBright
        font.family: Design.Typography.titleFamily
        font.pixelSize: bagPanel.fs(Design.Typography.subheading)
        font.weight: Design.Typography.bold
        elide: Text.ElideRight
    }

    Design.IronBadge {
        id: balance
        objectName: "rpgBalance"
        anchors.right: parent.right
        anchors.rightMargin: bagPanel.s(10)
        anchors.verticalCenter: heading.verticalCenter
        visible: !page.trading || page.market.gold !== undefined
        text: page.trading ? qsTr("Treasury  ·  %1 gold").arg(page.market.gold || 0) : qsTr("Skill points  ·  %1").arg(page.progress.points || 0)
        pixelSize: bagPanel.fs(Design.Typography.label)
    }

    Text {
        id: guidance
        anchors.top: heading.bottom
        anchors.topMargin: bagPanel.s(6)
        anchors.left: heading.left
        anchors.right: parent.right
        text: page.trading ? page.market.greeting || "" : qsTr("Earn XP in combat. Each level gives one point. Learn the first skill in a branch to unlock the second.")
        font.family: page.trading ? Design.Typography.displayFamily : Design.Typography.family
        font.italic: page.trading
        font.pixelSize: bagPanel.fs(Design.Typography.body)
        color: Design.Theme.textSecondary
        wrapMode: Text.WordWrap
    }

    Text {
        objectName: "rpgMerchantDistance"
        anchors.centerIn: parent
        width: parent.width * 0.75
        horizontalAlignment: Text.AlignHCenter
        visible: page.trading && !page.market.in_reach
        text: page.market.name ? qsTr("Walk closer to trade  ·  %1 m away").arg(Math.ceil(page.market.dist)) : qsTr("You need a marketplace on your side to trade.")
        font.family: Design.Typography.displayFamily
        font.pixelSize: bagPanel.fs(Design.Typography.subheading)
        color: bagPanel.bone
        wrapMode: Text.WordWrap
    }

    GridView {
        id: grid
        anchors.top: guidance.bottom
        anchors.topMargin: bagPanel.s(8)
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        // Every poll yields fresh objects. Model the count so a click stays
        // on its card when the clock ticks or the treasury changes.
        model: page.entries.length
        cellWidth: Math.floor(width / 3)
        cellHeight: Math.max(bagPanel.s(184), Math.floor(height / Math.max(1, Math.ceil(count / 3))))

        delegate: Item {
            id: card

            required property int index
            readonly property var entry: page.entries[index] || ({})
            readonly property bool complete: entry.learned === true || entry.owned === true
            width: grid.cellWidth
            height: grid.cellHeight
            objectName: "rpgChoice_" + index

            Rectangle {
                visible: !page.trading && card.index >= 3
                anchors.horizontalCenter: parent.horizontalCenter
                y: -height / 2
                width: Math.max(2, bagPanel.s(3))
                height: 2 * bagPanel.s(12)
                color: page.entries[card.index - 3] && page.entries[card.index - 3].learned ? bagPanel.bronzeBright : Design.Theme.borderStrong
            }

            Design.IronPlate {
                id: face
                anchors.fill: parent
                anchors.margins: bagPanel.s(10)
                fill: card.complete ? Qt.tint(Design.Theme.panelIron, bagPanel.alpha(Design.Theme.success, 0.1)) : selectArea.containsMouse ? Qt.lighter(Design.Theme.panelIron, 1.18) : Design.Theme.backgroundRaised
                edge: bagPanel.bronze
                edgeWidth: card.GridView.isCurrentItem ? Math.max(2, bagPanel.s(2)) : 0
                chamfer: bagPanel.s(8)
                recessed: card.complete
            }

            MouseArea {
                id: selectArea
                anchors.fill: face
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: grid.currentIndex = card.index
            }

            WeaponIcon {
                id: weapon
                readonly property string iconSignature: JSON.stringify(card.entry.icon || {})
                onIconSignatureChanged: icon = card.entry.icon || ({})
                visible: page.trading
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.top: face.top
                anchors.topMargin: bagPanel.s(12)
                width: page.trading ? Math.min(face.width * 0.65, face.height * 0.42) : 0
                height: width
                dimmed: card.complete
            }

            Text {
                id: nameLabel
                anchors.left: face.left
                anchors.right: face.right
                anchors.margins: bagPanel.s(12)
                anchors.top: weapon.bottom
                anchors.topMargin: page.trading ? bagPanel.s(8) : 0
                text: card.entry.name || ""
                horizontalAlignment: Text.AlignHCenter
                color: card.complete ? Design.Theme.success : bagPanel.bronzeBright
                font.family: Design.Typography.displayFamily
                font.pixelSize: bagPanel.fs(Design.Typography.subheading)
                font.weight: Design.Typography.bold
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }

            Text {
                anchors.left: nameLabel.left
                anchors.right: nameLabel.right
                anchors.top: nameLabel.bottom
                anchors.topMargin: bagPanel.s(4)
                anchors.bottom: order.top
                anchors.bottomMargin: bagPanel.s(6)
                text: card.entry.description || ""
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                wrapMode: Text.WordWrap
                elide: Text.ElideRight
                color: bagPanel.bone
                font.family: Design.Typography.family
                font.pixelSize: bagPanel.fs(Design.Typography.body)
            }

            Design.IronButton {
                id: order
                objectName: "rpgOrder_" + card.index
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: face.bottom
                anchors.bottomMargin: bagPanel.s(12)
                width: Math.min(face.width - bagPanel.s(24), Math.max(implicitWidth, bagPanel.s(180)))
                height: bagPanel.s(40)
                focusPolicy: Qt.NoFocus
                uiSound: "none"
                text: page.action_text(card.entry)
                blocked: card.entry.available !== true
                tone: blocked ? "secondary" : "primary"
                onClicked: {
                    grid.currentIndex = card.index;
                    page.activate();
                }
            }
        }
    }
}
