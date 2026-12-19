import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 2.15
import ".." as Design

Design.IronPanel {
    id: root

    property var model: null

    property var groups: []
    property int unitCount: 0
    property bool researching: false
    property int focusedGroupIndex: -1

    onGroupsChanged: {
        if (!groups || groups.length <= 1)
            focusedGroupIndex = -1;
        else if (focusedGroupIndex >= groups.length)
            focusedGroupIndex = 0;
    }

    function cycleSubgroup(reverse) {
        if (!groups || groups.length <= 1) {
            focusedGroupIndex = -1;
            return "";
        }
        var step = reverse ? -1 : 1;
        if (focusedGroupIndex < 0)
            focusedGroupIndex = 0;
        else
            focusedGroupIndex = (focusedGroupIndex + step + groups.length) % groups.length;
        return groups[focusedGroupIndex] && groups[focusedGroupIndex].name ? String(groups[focusedGroupIndex].name) : "";
    }

    property int detailCap: 12

    property var inspected: null
    property var formation: ({})

    readonly property string layoutLabel: {
        switch (formation.unit_layout) {
        case "testudo":
            return qsTr("Testudo");
        case "shield_wall":
            return qsTr("Shield Wall");
        case "wedge":
            return qsTr("Wedge");
        case "loose_order":
            return qsTr("Loose order");
        case "column":
            return qsTr("Column");
        case "arc":
            return qsTr("Arc");
        case "shell":
            return qsTr("Shell");
        case "circle":
            return qsTr("Circle");
        case "cluster":
            return qsTr("Cluster");
        case "ranks":
            return qsTr("Ranks");
        case "mixed":
            return qsTr("Mixed");
        }
        return "";
    }

    readonly property string stanceLabel: {
        switch (formation.stance) {
        case "guard":
            return qsTr("Guard");
        case "hold":
            return qsTr("Hold");
        case "mixed":
            return qsTr("Mixed");
        }
        return qsTr("Free");
    }

    readonly property string orderLabel: {
        if (formation.active) {
            if (formation.mixed_groups)
                return qsTr("Mixed army orders");
            return qsTr("Army order  %1  ·  %2% cohesion").arg(formation.intent_display_name).arg(Math.round(formation.cohesion * 100));
        }
        if (!groups.length)
            return "";
        var activity = groupActivity(groups[0]);
        for (var i = 0; i < groups.length; ++i) {
            if (groups[i].mixedActivity || groupActivity(groups[i]) !== activity)
                return qsTr("Mixed orders");
        }
        if (activity === "guard" && formation.guarded_march)
            return qsTr("Order  Moving on guard");
        return qsTr("Order  %1").arg(Design.ActivityIcons.summary(activity, groupActivityState(groups[0])));
    }

    readonly property string layoutHint: {
        var f = formation;
        if (f.layout_phase === "breaking")
            return qsTr("Opening ranks %1%").arg(f.layout_progress);
        if (f.layout_phase === "disrupted")
            return qsTr("Disrupted · Regrouping %1%").arg(f.layout_progress);
        if (f.layout_phase === "mixed")
            return qsTr("Troops are changing layouts");
        if (f.layout_phase === "forming")
            return f.unit_layout === "testudo" || f.unit_layout === "shield_wall" ? qsTr("Raising shields %1% · Cover pending").arg(f.layout_progress) : qsTr("Forming up %1%").arg(f.layout_progress);
        if (f.in_passage)
            return qsTr("Narrowing ranks to pass an obstacle");
        switch (f.unit_layout) {
        case "testudo":
            return qsTr("Shields locked · All-round missile cover, slower march and weaker attacks");
        case "shield_wall":
            return qsTr("Shields locked · Strong front, exposed flanks and rear");
        case "wedge":
            return qsTr("Narrow leading point, wider ranks behind");
        case "loose_order":
            return qsTr("Wider gaps between soldiers take more ground");
        }
        if (f.stance === "free" && f.guard_layout === "testudo")
            return qsTr("Guard forms a Testudo against volleys");
        if (f.stance === "free" && f.guard_layout === "shield_wall")
            return qsTr("Guard forms a Shield Wall · Face incoming fire");
        return "";
    }

    readonly property bool inspecting: unitCount <= 0 && !!inspected && inspected.valid === true

    readonly property bool empty: unitCount <= 0
    readonly property bool singleUnit: unitCount === 1
    readonly property var combatUnit: singleUnit && groups.length > 0 && groups[0].veteranXp > 0 ? groups[0] : null
    readonly property bool veteran: !!combatUnit && combatUnit.veteranCount > 0
    readonly property bool showVeteran: veteran && upgrade.showResult
    readonly property bool squad: unitCount > 1 && unitCount <= detailCap
    readonly property bool army: unitCount > detailCap
    readonly property bool groupedSquad: squad && groups.length >= 4

    signal unitActivated(var unitId)
    signal groupActivated(string unitType)
    signal profileRequested(string unitType, string nation)
    signal allyCallRequested(var entityId)
    signal focusRequested(var unitId)

    property var pendingFocusUnit: null
    property real pendingFocusAt: 0

    function focusPending(unitId) {
        return root.pendingFocusAt > 0 && Date.now() - root.pendingFocusAt <= Qt.styleHints.mouseDoubleClickInterval && (unitId === undefined || root.pendingFocusUnit === null || root.pendingFocusUnit === unitId);
    }

    function armFocus(unitId) {
        root.pendingFocusUnit = unitId;
        root.pendingFocusAt = Date.now();
    }

    function fireFocus() {
        var unitId = root.pendingFocusUnit;
        root.pendingFocusUnit = null;
        root.pendingFocusAt = 0;
        root.focusRequested(unitId);
    }

    function activateUnit(unitId) {
        if (root.focusPending(unitId)) {
            root.fireFocus();
            return;
        }
        root.unitActivated(unitId);
        root.armFocus(unitId);
    }

    function activateGroup(unitType) {
        if (root.focusPending()) {
            root.fireFocus();
            return;
        }
        root.groupActivated(unitType);
        root.armFocus(null);
    }

    function buildingTier(info) {
        if (!info || !info.isBuilding || info.buildingUpgraded === undefined)
            return "";
        var home = info.typeKey === "home";
        if (info.buildingUpgraded && upgrade.showResult)
            return home ? qsTr("Upgraded · Up to %1 civilians").arg(info.upgradedHomeCivilians) : qsTr("Upgraded · +%1% health").arg(info.masonryHealthPercent);
        if (!info.isOwn)
            return qsTr("Basic");
        return home ? qsTr("Basic · Research Housing with a philosopher") : qsTr("Basic · Research Masonry with a philosopher");
    }

    function guardSummary(info) {
        if (!info || !info.valid)
            return "";
        if (info.isBuilding) {
            var defenders = Number(info.defenders || 0);
            return defenders > 0 ? qsTr("Defended by %n soldiers nearby", "", defenders) : qsTr("No troops defending it");
        }
        var melee = Number(info.meleeGuardPercent || 0);
        var missile = Number(info.missileGuardPercent || 0);
        if (melee <= 0 && missile <= 0)
            return qsTr("Front guard: none - open to a frontal charge");
        var protection = qsTr("Front guard reduces melee by %1% and arrows by %2%").arg(melee).arg(missile);
        if (info.guardSpeedPercent < 100 || info.guardAttackPercent < 100)
            return protection + "\n" + qsTr("Speed %1%  ·  Melee damage %2%").arg(info.guardSpeedPercent).arg(info.guardAttackPercent);
        return protection;
    }

    function countersSummary(profile) {
        if (!profile)
            return "";
        var parts = [];
        if (profile.strengths)
            parts.push(qsTr("Strong: %1").arg(profile.strengths));
        if (profile.weaknesses)
            parts.push(qsTr("Weak: %1").arg(profile.weaknesses));
        return parts.join("\n");
    }

    function captureHint(info) {
        if (!info || !(info.captureSeconds > 0))
            return "";
        var seconds = Math.round(info.captureSeconds);
        if (info.isEnemy)
            return qsTr("Can be captured: keep your troops beside it, three times its defenders, for %1 s.").arg(seconds);
        return qsTr("Can be captured: keep your troops beside it for %1 s.").arg(seconds);
    }

    function activateCard() {
        if (root.focusPending()) {
            root.fireFocus();
            return;
        }
        root.armFocus(null);
    }

    property var profileLookup: null

    readonly property string focusTypeKey: root.inspecting ? (root.inspected.typeKey || "") : root.groups.length > 0 ? (root.groups[0].typeKey || "") : ""
    readonly property string focusNation: root.inspecting ? (root.inspected.nation || "") : root.groups.length > 0 ? (root.groups[0].nation || "") : ""

    readonly property var focusProfile: {
        if (!root.profileLookup || root.focusTypeKey === "")
            return null;
        var found = root.profileLookup(root.focusTypeKey, root.focusNation);
        return found && found.valid === true ? found : null;
    }

    readonly property bool canShowProfile: !!root.focusProfile

    readonly property string focusTypeName: root.inspecting ? (root.inspected.name || "") : root.groups.length > 0 ? (root.groups[0].name || "") : ""

    readonly property bool profileCoversWholeSelection: root.inspecting || root.groups.length <= 1

    readonly property int soldierCount: {
        var total = 0;
        for (var i = 0; i < root.groups.length; ++i)
            total += root.soldiersOf(root.groups[i]);
        return total;
    }

    readonly property int soldierMax: {
        var total = 0;
        for (var i = 0; i < root.groups.length; ++i)
            total += root.maxSoldiersOf(root.groups[i]);
        return total;
    }

    readonly property bool allBuilders: {
        if (root.groups.length === 0)
            return false;
        for (var i = 0; i < root.groups.length; ++i) {
            if (root.groups[i].typeKey !== "builder")
                return false;
        }
        return true;
    }

    readonly property bool allCivilians: {
        if (root.groups.length === 0)
            return false;
        for (var i = 0; i < root.groups.length; ++i) {
            if (root.groups[i].typeKey !== "civilian")
                return false;
        }
        return true;
    }

    function forceReadyLabel(count) {
        if (root.allBuilders)
            return qsTr("%1 builders ready").arg(count);
        if (root.allCivilians)
            return qsTr("%1 civilians").arg(count);
        if (root.groups.length === 1 && root.groups[0].typeKey === "philosopher")
            return qsTr("%1 philosophers").arg(root.unitCount);
        return qsTr("%1 soldiers ready").arg(count);
    }

    accessibleName: qsTr("Selected units")
    Accessible.description: formationText.visible ? formationText.text + " " + formationHint.text : header.text

    function soldiersOf(entry) {
        if (!entry)
            return 0;
        var value = entry.soldiers;
        return value === undefined || value === null ? 0 : value;
    }

    function maxSoldiersOf(entry) {
        if (!entry)
            return 0;
        var value = entry.maxSoldiers !== undefined ? entry.maxSoldiers : entry.max_soldiers;
        return value === undefined || value === null ? 0 : value;
    }

    function hasSoldierCount(entry) {
        return root.maxSoldiersOf(entry) > 1;
    }

    function strengthText(entry) {
        return qsTr("%1 / %2").arg(root.soldiersOf(entry)).arg(root.maxSoldiersOf(entry));
    }

    function strengthTextCompact(entry) {
        return qsTr("%1/%2").arg(root.soldiersOf(entry)).arg(root.maxSoldiersOf(entry));
    }

    function healthColor(ratio) {
        if (ratio > 0.6)
            return Design.Theme.success;
        if (ratio > 0.3)
            return Design.Theme.warning;
        return Design.Theme.danger;
    }

    function iconFor(typeKey, nation, name) {
        return Design.Icons.unit(typeKey !== "" ? typeKey : Design.Icons.typeKeyFromName(name), nation);
    }

    function groupCanRun(group) {
        return group.canRun === undefined || group.canRun;
    }

    function groupActivity(group) {
        if (root.singleUnit && root.researching && group && group.typeKey === "philosopher" && (!group.activity || group.activity === "idle"))
            return "research";
        return group && group.activity ? group.activity : Design.ActivityIcons.defaultActivity;
    }

    function groupActivityState(group) {
        return group && group.activityState ? group.activityState : Design.ActivityIcons.defaultState;
    }

    function inspectHeader() {
        if (!root.inspecting)
            return "";
        if (root.inspected.isOwn)
            return root.inspected.isBuilding ? qsTr("YOUR BUILDING") : qsTr("YOUR UNIT");
        if (root.inspected.isEnemy)
            return root.inspected.isBuilding ? qsTr("ENEMY BUILDING") : qsTr("ENEMY UNIT");
        if (root.inspected.isAlly)
            return root.inspected.isBuilding ? qsTr("ALLIED BUILDING") : qsTr("ALLIED UNIT");
        return root.inspected.isBuilding ? qsTr("BUILDING") : qsTr("UNIT");
    }

    function focusTone(info) {
        if (!info)
            return Design.Theme.accent;
        if (info.isEnemy)
            return Design.Theme.danger;
        if (info.isOwn)
            return Design.Theme.accent;
        return Design.Theme.textSecondary;
    }

    function focusHealthColor(info) {
        if (!info)
            return Design.Theme.success;
        if (info.isEnemy)
            return Design.Theme.danger;
        return root.healthColor(info.healthRatio);
    }

    function attackSummary(info) {
        if (!info)
            return "";
        if (info.isEnemy) {
            if (info.attackedByLocal > 0)
                return qsTr("Under attack by %n of your units", "", info.attackedByLocal);
            return qsTr("Not engaged by your army");
        }
        if (info.attackersIncoming > 0)
            return qsTr("Under attack by %n enemies", "", info.attackersIncoming);
        return qsTr("Not under attack");
    }

    implicitWidth: Design.Metrics.space24 * 10
    implicitHeight: body.implicitHeight + root.contentPadding * 2

    contentPadding: Design.Metrics.panelPaddingCompact

    Flickable {
        id: bodyView

        objectName: "selectionScrollView"

        anchors.fill: parent
        contentWidth: width
        contentHeight: body.implicitHeight
        clip: true
        flickableDirection: Flickable.VerticalFlick
        boundsBehavior: Flickable.StopAtBounds

        ScrollBar.vertical: Design.IronScrollBar {
            objectName: "selectionScrollBar"
        }

        Column {
            id: body

            width: bodyView.width - Design.Metrics.scrollBarThickness - Design.Metrics.space4
            spacing: Design.Metrics.space8

            Item {
                width: parent.width
                visible: !root.empty || root.inspecting
                height: Math.max(headerBlock.implicitHeight, selectionCountBadge.implicitHeight)

                Column {
                    id: headerBlock

                    anchors.left: parent.left
                    anchors.right: selectionCountBadge.left
                    anchors.rightMargin: Design.Metrics.space4
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 0

                    // A selection speaks for itself in the line below and an
                    // empty hand in the hint; the caption is kept only for an
                    // inspected unit, where it says whose it is.
                    Text {
                        id: header

                        visible: root.inspecting
                        text: root.inspectHeader()
                        color: Design.Theme.textSecondary
                        font.family: Design.Typography.family
                        font.pixelSize: Design.Typography.caption
                        font.weight: Design.Typography.bold
                    }

                    Text {
                        visible: !root.empty || root.inspecting
                        objectName: "selectionSubtitle"
                        width: parent.width
                        elide: Text.ElideRight
                        text: root.inspecting ? root.inspected.name : root.singleUnit && root.groups.length > 0 ? root.groups[0].name : root.forceReadyLabel(root.soldierMax > 0 ? root.soldierCount : root.unitCount)
                        color: Design.Theme.textPrimary
                        font.family: Design.Typography.displayFamily
                        font.pixelSize: Design.Typography.subheading
                        font.weight: Design.Typography.bold
                    }
                }

                Design.IronIconButton {
                    id: profileButton

                    objectName: "selectionProfileButton"
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    visible: root.canShowProfile
                    iconText: Design.Icons.capture
                    tooltip: qsTr("Show what this unit is for")
                    accessibleName: qsTr("Unit details")
                    onClicked: root.profileRequested(root.focusTypeKey, root.focusNation)
                }

                Design.IronBadge {
                    id: selectionCountBadge

                    objectName: "selectionCountBadge"

                    anchors.right: profileButton.visible ? profileButton.left : parent.right
                    anchors.rightMargin: profileButton.visible ? Design.Metrics.space8 : 0
                    anchors.verticalCenter: parent.verticalCenter
                    visible: !root.empty || root.inspecting
                    tone: root.inspecting ? root.focusTone(root.inspected) : Design.Theme.accent
                    opacity: root.combatUnit ? upgrade.labelOpacity : 1
                    text: {
                        if (root.inspecting)
                            return root.inspected.isEnemy ? qsTr("Enemy") : root.inspected.isOwn ? qsTr("Yours") : root.inspected.isAlly ? qsTr("Ally") : qsTr("Neutral");
                        if (root.combatUnit)
                            return root.showVeteran ? Design.Icons.objective + " " + qsTr("Veteran") : qsTr("Basic");
                        if (root.singleUnit)
                            return qsTr("1 unit");
                        return root.groups.length === 1 ? qsTr("%1 units").arg(root.unitCount) : qsTr("%1 units, %2 types").arg(root.unitCount).arg(root.groups.length);
                    }
                }
            }

            Column {
                width: parent.width
                visible: !root.empty && root.layoutLabel !== ""
                spacing: Design.Metrics.space2

                Text {
                    id: formationText

                    objectName: "selectionFormation"
                    width: parent.width
                    color: Design.Theme.textPrimary
                    font.family: Design.Typography.family
                    font.pixelSize: Design.Typography.caption
                    font.weight: Design.Typography.medium
                    wrapMode: Text.WordWrap
                    text: qsTr("Layout  %1  ·  Stance  %2").arg(root.layoutLabel).arg(root.stanceLabel) + (root.orderLabel ? (root.formation.active ? "\n" : "  ·  ") + root.orderLabel : "")
                }

                Text {
                    id: formationHint

                    objectName: "selectionLayoutHint"
                    width: parent.width
                    visible: text !== ""
                    color: Design.Theme.accent
                    font.family: Design.Typography.family
                    font.pixelSize: Design.Typography.caption
                    wrapMode: Text.WordWrap
                    text: root.layoutHint
                }
            }

            Loader {
                width: parent.width
                active: root.empty && !root.inspecting
                visible: active
                sourceComponent: emptyView
            }

            Loader {
                width: parent.width
                active: root.inspecting
                visible: active
                sourceComponent: inspectView
            }

            Loader {
                width: parent.width
                active: root.singleUnit && root.groups.length > 0
                visible: active
                sourceComponent: singleUnitView
            }

            Loader {
                width: parent.width
                active: root.squad && !root.groupedSquad
                visible: active
                sourceComponent: chipView
            }

            Loader {
                width: parent.width
                active: root.army || root.groupedSquad
                visible: active
                sourceComponent: rosterView
            }

            Row {
                id: statStrip

                objectName: "selectionStatStrip"
                width: parent.width
                spacing: Design.Metrics.space12
                visible: root.canShowProfile && (!root.empty || root.inspecting)

                Text {
                    objectName: "selectionStatTypeName"
                    anchors.verticalCenter: parent.verticalCenter
                    visible: !root.singleUnit && !root.inspecting && root.focusTypeName !== ""
                    text: root.focusTypeName
                    color: Design.Theme.accent
                    elide: Text.ElideRight
                    width: Math.min(implicitWidth, statStrip.width / 2)
                    font.family: Design.Typography.family
                    font.pixelSize: Design.Typography.caption
                    font.weight: Design.Typography.medium
                }

                Repeater {
                    model: root.canShowProfile ? [{
                            "label": root.showVeteran ? qsTr("BASE ATK") : qsTr("ATK"),
                            "value": String(root.focusProfile.attack_damage)
                        }, {
                            "label": qsTr("RNG"),
                            "value": Number(root.focusProfile.attack_range).toFixed(1)
                        }, {
                            "label": qsTr("SPD"),
                            "value": Number(root.focusProfile.speed).toFixed(1)
                        }] : []

                    delegate: Row {
                        required property var modelData

                        spacing: Design.Metrics.space4

                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: parent.modelData.label
                            color: Design.Theme.textDisabled
                            font.family: Design.Typography.family
                            font.pixelSize: Design.Typography.caption
                            font.weight: Design.Typography.medium
                        }

                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: parent.modelData.value
                            color: Design.Theme.textPrimary
                            font.family: Design.Typography.family
                            font.pixelSize: Design.Typography.caption
                            font.weight: Design.Typography.bold
                        }
                    }
                }
            }
        }
    }

    Design.IronUpgrade {
        id: upgrade

        readonly property var record: root.inspecting ? root.inspected : root.combatUnit

        objectName: "selectionUpgrade"
        anchors.margins: -root.contentPadding
        onRecordChanged: {
            if (record && record.isBuilding)
                observe(record.id ? String(record.id) : "", !!record.buildingUpgraded, !!record.isOwn);
            else
                observe(record && record.unitId ? String(record.unitId) : "", !!record && record.veteranCount > 0, true);
        }
    }

    // A soldier's likeness, set into the plate it belongs to.
    component Portrait: Design.IronPlate {
        property alias source: likeness.source
        property bool decorated: false

        edge: decorated ? Design.Theme.accent : "transparent"
        edgeWidth: decorated ? Design.Metrics.borderFocus : 0
        fill: Design.Theme.panelLeather
        recessed: true
        chamfer: Design.Metrics.chamferSmall

        Image {
            id: likeness

            anchors.fill: parent
            anchors.margins: Design.Metrics.space4
            fillMode: Image.PreserveAspectFit
            smooth: true
            mipmap: false
        }
    }

    Component {
        id: inspectView

        Design.IronWell {
            id: inspectCard

            readonly property int minimumHeight: Design.Metrics.space24 * 4

            objectName: "selectionInspectCard"
            width: parent.width
            height: Math.max(inspectCard.minimumHeight, inspectColumn.implicitHeight + Design.Metrics.space16)
            // Only a foe is ringed; the badge above says whose the rest are.
            edge: Design.Theme.danger
            edgeWidth: root.inspected.isEnemy ? Design.Metrics.borderThin : 0

            Portrait {
                id: inspectPortrait

                // Its own size, never the card's: the card grows with the text
                // beside it, and that text wraps to what the portrait leaves.
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.margins: Design.Metrics.space8
                width: inspectCard.minimumHeight - Design.Metrics.space16
                height: width
                source: root.iconFor(root.inspected.typeKey, root.inspected.nation, root.inspected.name)
                decorated: !!root.inspected.buildingUpgraded && upgrade.showResult
            }

            Column {
                id: inspectColumn

                anchors.left: inspectPortrait.right
                anchors.leftMargin: Design.Metrics.space12
                anchors.right: parent.right
                anchors.rightMargin: Design.Metrics.space12
                anchors.verticalCenter: parent.verticalCenter
                spacing: Design.Metrics.space4

                Design.IronActivityIcon {
                    objectName: "inspectActivity"
                    width: parent.width
                    activity: root.inspected.activity || Design.ActivityIcons.defaultActivity
                    state_id: root.inspected.activityState || Design.ActivityIcons.defaultState
                    showLabel: true
                    iconScale: 0.85
                }

                Column {
                    width: parent.width
                    spacing: 2

                    RowLayout {
                        width: parent.width
                        spacing: Design.Metrics.space8

                        Text {
                            objectName: "inspectHealthLabel"
                            text: qsTr("HEALTH")
                            color: Design.Theme.textPrimary
                            font.family: Design.Typography.family
                            font.pixelSize: Design.Typography.caption
                            font.weight: Design.Typography.bold
                        }

                        Item {
                            Layout.fillWidth: true
                        }

                        Text {
                            objectName: "inspectHealthValue"
                            text: qsTr("%1 / %2").arg(root.inspected.health).arg(root.inspected.maxHealth)
                            color: root.focusHealthColor(root.inspected)
                            font.family: Design.Typography.family
                            font.pixelSize: Design.Typography.caption
                            font.weight: Design.Typography.bold
                        }
                    }

                    Design.IronProgressBar {
                        objectName: "inspectHealthBar"
                        width: parent.width
                        height: Design.Metrics.space12
                        value: root.inspected.healthRatio
                        fillColor: root.focusHealthColor(root.inspected)
                    }

                    Text {
                        objectName: "inspectSoldiersValue"
                        width: parent.width
                        visible: root.hasSoldierCount(root.inspected)
                        text: qsTr("%1 soldiers").arg(root.strengthText(root.inspected))
                        color: Design.Theme.textSecondary
                        font.family: Design.Typography.family
                        font.pixelSize: Design.Typography.caption
                        elide: Text.ElideRight
                    }
                }

                Text {
                    objectName: "inspectBuildingTier"
                    width: parent.width
                    visible: text !== ""
                    text: root.buildingTier(root.inspected)
                    opacity: upgrade.labelOpacity
                    color: inspectPortrait.decorated ? Design.Theme.accent : Design.Theme.textSecondary
                    font.family: Design.Typography.family
                    font.pixelSize: Design.Typography.caption
                    font.weight: Design.Typography.medium
                    wrapMode: Text.WordWrap
                }

                Text {
                    objectName: "inspectAttackSummary"
                    width: parent.width
                    text: root.attackSummary(root.inspected)
                    color: root.inspected.isEnemy && root.inspected.attackedByLocal > 0 ? Design.Theme.warning : Design.Theme.textSecondary
                    font.family: Design.Typography.family
                    font.pixelSize: Design.Typography.caption
                    elide: Text.ElideRight
                }

                Text {
                    id: guardText

                    objectName: "inspectGuardSummary"
                    width: parent.width
                    visible: text !== ""
                    text: root.guardSummary(root.inspected)
                    wrapMode: Text.WordWrap
                    maximumLineCount: 3
                    color: root.inspected.guardSpeedPercent < 100 ? Design.Theme.accent : Design.Theme.textSecondary
                    font.family: Design.Typography.family
                    font.pixelSize: Design.Typography.caption
                    elide: Text.ElideRight
                }

                Text {
                    id: countersText

                    objectName: "inspectCounters"
                    width: parent.width
                    visible: text !== "" && !root.inspected.isBuilding
                    text: root.countersSummary(root.focusProfile)
                    color: Design.Theme.textSecondary
                    font.family: Design.Typography.family
                    font.pixelSize: Design.Typography.caption
                    wrapMode: Text.WordWrap
                    maximumLineCount: 4
                    elide: Text.ElideRight
                }

                Text {
                    id: captureHintText

                    objectName: "inspectCaptureHint"
                    width: parent.width
                    visible: text !== ""
                    text: root.captureHint(root.inspected)
                    color: Design.Theme.accent
                    font.family: Design.Typography.family
                    font.pixelSize: Design.Typography.caption
                    wrapMode: Text.WordWrap
                }

                Design.IronButton {
                    id: allyCallButton

                    readonly property bool attack: root.inspected.allyCall === "attack"

                    objectName: "inspectAllyCallButton"
                    visible: !!root.inspected.allyCall && !(root.inspected.allyCall === "defend" && root.inspected.isOwn === true && root.inspected.typeKey === "barracks")
                    text: attack ? qsTr("Ask allies to attack") : qsTr("Ask allies to defend")
                    tone: attack ? "destructive" : "primary"
                    onClicked: root.allyCallRequested(root.inspected.id)
                    ToolTip.visible: hovered
                    ToolTip.delay: Design.Metrics.tooltipDelay
                    ToolTip.text: attack ? qsTr("Your allied commanders march on this building if they are willing and have men to spare.") : qsTr("Your allied commanders send men to hold this building if they are willing and have men to spare.")
                }
            }
        }
    }

    Component {
        id: emptyView

        Item {
            id: emptyRow

            width: parent.width
            height: Math.max(emptyGlyph.implicitHeight, emptyHint.implicitHeight)

            Design.IronStandard {
                id: emptyGlyph

                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                implicitHeight: Design.Metrics.space24
            }

            Text {
                id: emptyHint

                anchors.left: emptyGlyph.right
                anchors.leftMargin: Design.Metrics.space8
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Drag a box over your troops, or click a unit")
                color: Design.Theme.textPrimary
                font.family: Design.Typography.family
                font.pixelSize: Design.Typography.caption
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }
        }
    }

    Component {
        id: singleUnitView

        Design.IronWell {
            id: singleUnitCard

            readonly property int portraitSize: Design.Metrics.space24 * (root.groupCanRun(root.groups[0]) ? 4 : 3) - Design.Metrics.space8

            width: parent.width
            height: Math.max(portraitSize, singleStats.implicitHeight) + Design.Metrics.space16

            Portrait {
                id: singlePortrait

                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                anchors.leftMargin: Design.Metrics.space8
                width: singleUnitCard.portraitSize
                height: width
                source: root.iconFor(root.groups[0].typeKey, root.groups[0].nation, root.groups[0].name)
                decorated: root.showVeteran
            }

            Column {
                id: singleStats

                anchors.left: singlePortrait.right
                anchors.leftMargin: Design.Metrics.space12
                anchors.right: parent.right
                anchors.rightMargin: Design.Metrics.space12
                anchors.verticalCenter: parent.verticalCenter
                spacing: Design.Metrics.space4

                Design.IronActivityIcon {
                    objectName: "selectionActivity"
                    width: parent.width
                    activity: root.groupActivity(root.groups[0])
                    state_id: root.groupActivityState(root.groups[0])
                    showLabel: true
                    iconScale: 0.85
                }

                Column {
                    width: parent.width
                    spacing: Design.Metrics.space2

                    Column {
                        width: parent.width
                        spacing: 1

                        RowLayout {
                            width: parent.width
                            spacing: Design.Metrics.space8

                            Text {
                                objectName: "selectionHealthLabel"
                                text: root.hasSoldierCount(root.groups[0]) ? qsTr("SOLDIERS") : qsTr("HEALTH")
                                color: Design.Theme.textPrimary
                                font.family: Design.Typography.family
                                font.pixelSize: Design.Typography.caption
                                font.weight: Design.Typography.bold
                            }

                            Item {
                                Layout.fillWidth: true
                            }

                            Text {
                                objectName: "selectionHealthValue"
                                text: root.hasSoldierCount(root.groups[0]) ? root.strengthText(root.groups[0]) : qsTr("%1%").arg(Math.round(root.groups[0].health * 100))
                                color: root.healthColor(root.groups[0].health)
                                font.family: Design.Typography.family
                                font.pixelSize: Design.Typography.caption
                                font.weight: Design.Typography.bold
                            }
                        }

                        Design.IronProgressBar {
                            id: healthBar

                            objectName: "selectionHealthBar"
                            width: parent.width
                            height: Design.Metrics.space8
                            value: root.groups.length > 0 && root.groups[0].health !== undefined ? root.groups[0].health : 0
                            fillColor: root.healthColor(value)
                        }
                    }

                    Column {
                        objectName: "selectionStaminaSection"
                        width: parent.width
                        spacing: 1
                        opacity: 0.7
                        visible: root.groupCanRun(root.groups[0])

                        RowLayout {
                            width: parent.width
                            spacing: Design.Metrics.space8

                            Text {
                                objectName: "selectionStaminaLabel"
                                text: qsTr("STAMINA")
                                color: Design.Theme.textSecondary
                                font.family: Design.Typography.family
                                font.pixelSize: Design.Typography.caption
                            }

                            Item {
                                Layout.fillWidth: true
                            }

                            Text {
                                objectName: "selectionStaminaValue"
                                text: qsTr("%1%").arg(Math.round((root.groups[0].stamina !== undefined ? root.groups[0].stamina : 1.0) * 100))
                                color: Design.Theme.success
                                font.family: Design.Typography.family
                                font.pixelSize: Design.Typography.caption
                            }
                        }

                        Design.IronProgressBar {
                            id: staminaBar

                            objectName: "selectionStaminaBar"
                            width: parent.width
                            height: Design.Metrics.space4
                            value: root.groups[0].stamina !== undefined ? root.groups[0].stamina : 1.0
                            fillColor: Design.Theme.success
                        }
                    }

                    RowLayout {
                        id: experience

                        readonly property string bonuses: root.combatUnit ? qsTr("+%1% health · +%2% damage").arg(root.combatUnit.healthBonusPercent).arg(root.combatUnit.damageBonusPercent) : ""

                        visible: !!root.combatUnit
                        opacity: upgrade.labelOpacity
                        width: parent.width
                        spacing: Design.Metrics.space8
                        Accessible.role: Accessible.StaticText
                        Accessible.name: experienceText.text
                        Accessible.description: ToolTip.text

                        Design.IronProgressBar {
                            objectName: "selectionExperienceBar"
                            visible: !root.showVeteran
                            Layout.fillWidth: true
                            Layout.preferredHeight: Design.Metrics.space4
                            value: root.combatUnit ? root.combatUnit.combatXp / root.combatUnit.veteranXp : 0
                            fillColor: Design.Theme.accent
                        }

                        Text {
                            id: experienceText

                            objectName: "selectionExperience"
                            Layout.fillWidth: root.showVeteran
                            text: !root.combatUnit ? "" : root.showVeteran ? experience.bonuses : qsTr("%1 / %2 XP").arg(root.combatUnit.combatXp).arg(root.combatUnit.veteranXp)
                            color: Design.Theme.accent
                            font.family: Design.Typography.family
                            font.pixelSize: Design.Typography.caption
                            font.weight: Design.Typography.bold
                            wrapMode: Text.WordWrap
                        }

                        HoverHandler {
                            id: experienceHover
                        }

                        ToolTip.visible: experienceHover.hovered
                        ToolTip.delay: Design.Metrics.tooltipDelay
                        ToolTip.text: root.veteran ? qsTr("Veteran bonuses are active.") : qsTr("Damage enemy troops to earn XP.\nVeteran bonuses · %1").arg(experience.bonuses)
                    }
                }
            }

            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.LeftButton
                cursorShape: Qt.ArrowCursor
                onClicked: function (mouse) {
                    root.activateCard();
                    mouse.accepted = true;
                }
            }
        }
    }

    component VeteranMark: Text {
        text: Design.Icons.objective
        color: Design.Theme.accent
        font.pixelSize: Design.Metrics.iconSmall
        style: Text.Outline
        styleColor: Design.Theme.backgroundDeep
        Accessible.ignored: true
    }

    Component {
        id: chipView

        Flow {
            spacing: Design.Metrics.space4

            Repeater {
                model: root.model

                delegate: Item {
                    id: chip

                    required property var model

                    width: Design.Metrics.space24 * 2
                    height: Design.Metrics.space24 * 2

                    readonly property var row: (chip.model !== undefined && chip.model !== null && chip.model.name !== undefined) ? chip.model : ({
                            "name": "",
                            "unit_type": "",
                            "nation": "",
                            "unit_id": "",
                            "health_ratio": 0,
                            "activity": "idle",
                            "activity_state": ""
                        })
                    readonly property bool showsStrength: root.hasSoldierCount(chip.row)
                    readonly property string strength: chip.showsStrength ? root.strengthTextCompact(chip.row) : ""

                    Accessible.role: Accessible.Button
                    Accessible.name: chip.row.veteran ? qsTr("%1 · Veteran").arg(chip.row.name) : chip.row.name
                    Accessible.description: (chip.showsStrength ? chip.strength + qsTr(" soldiers — ") : Math.round(chip.row.health_ratio * 100) + "% — ") + Design.ActivityIcons.summary(chip.row.activity, chip.row.activity_state)

                    Design.IronRowFace {
                        anchors.fill: parent
                        hovered: chipMouse.containsMouse
                    }

                    Image {
                        anchors.centerIn: parent
                        anchors.verticalCenterOffset: chip.showsStrength ? -Design.Metrics.space8 : -Design.Metrics.space2
                        width: Design.Metrics.iconMedium
                        height: width
                        fillMode: Image.PreserveAspectFit
                        source: root.iconFor(chip.row.unit_type, chip.row.nation, chip.row.name)
                        smooth: true
                        mipmap: false
                    }

                    Text {
                        objectName: "selectionChipStrength_" + chip.row.unit_id

                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: Design.Metrics.space8
                        visible: chip.showsStrength
                        text: chip.strength
                        color: root.healthColor(chip.row.health_ratio)
                        font.family: Design.Typography.family
                        font.pixelSize: Design.Typography.caption
                        font.weight: Design.Typography.bold
                    }

                    Item {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        anchors.margins: Design.Metrics.space4
                        height: Design.Metrics.space4

                        Rectangle {
                            objectName: "selectionChipHealth_" + chip.row.unit_id

                            width: parent.width * chip.row.health_ratio
                            height: parent.height
                            color: root.healthColor(chip.row.health_ratio)
                        }
                    }

                    Design.IronVectorIcon {
                        anchors.left: parent.left
                        anchors.top: parent.top
                        anchors.margins: Design.Metrics.space2
                        width: Design.Metrics.iconSmall
                        height: width
                        visible: chip.row.activity !== undefined && chip.row.activity !== "idle"
                        iconId: Design.ActivityIcons.iconFor(chip.row.activity)
                        monochrome: true
                        tint: chip.row.activity_state === "unavailable" ? Design.Theme.danger : chip.row.activity_state === "interrupted" ? Design.Theme.warning : Design.Theme.accent
                    }

                    VeteranMark {
                        objectName: "selectionChipVeteran_" + chip.row.unit_id
                        visible: chip.row.veteran === true
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: Design.Metrics.space2
                    }

                    MouseArea {
                        id: chipMouse

                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.activateUnit(chip.row.unit_id)
                    }

                    ToolTip.visible: chipMouse.containsMouse
                    ToolTip.delay: Design.Metrics.tooltipDelay
                    ToolTip.text: chip.Accessible.name + " — " + (chip.showsStrength ? qsTr("%1 soldiers").arg(chip.strength) : Math.round(chip.row.health_ratio * 100) + "%") + "\n" + Design.ActivityIcons.summary(chip.row.activity, chip.row.activity_state)
                }
            }
        }
    }

    Component {
        id: rosterView

        Flow {
            id: groupFlow

            width: parent.width
            spacing: Design.Metrics.space8

            readonly property int minCardWidth: Design.Metrics.space24 * 2 + Design.Metrics.space8
            readonly property int fitColumns: Math.max(1, Math.floor((width + spacing) / (minCardWidth + spacing)))
            readonly property int columnCount: Math.max(1, Math.min(fitColumns, root.groups.length))
            readonly property real cardWidth: Math.floor((width - spacing * (columnCount - 1)) / columnCount)
            readonly property bool compactCards: cardWidth < Design.Metrics.space24 * 5
            readonly property real cardHeight: compactCards ? Design.Metrics.space24 * 2 + Design.Metrics.space8 : Design.Metrics.space24 * 3

            Repeater {
                model: root.groups

                delegate: Rectangle {
                    id: groupCard

                    required property int index
                    required property var modelData
                    readonly property bool subgroupFocused: root.focusedGroupIndex === groupCard.index

                    readonly property var row: (groupCard.modelData !== undefined && groupCard.modelData !== null && groupCard.modelData.typeKey !== undefined) ? groupCard.modelData : ({
                            "typeKey": "",
                            "name": "",
                            "nation": "",
                            "health": 0,
                            "woundedCount": 0,
                            "hiddenCount": 0,
                            "count": 0,
                            "mixedActivity": false
                        })

                    width: groupFlow.cardWidth
                    height: groupFlow.cardHeight
                    color: "transparent"

                    // A troop's tile: an iron key, set down when its group is
                    // the one in focus; a wounded troop's tile is edged in
                    // the colour of its health.
                    Design.IronPlate {
                        anchors.fill: parent
                        fill: groupCard.subgroupFocused ? Design.Theme.panelLeather : groupMouse.containsMouse ? Qt.lighter(Design.Theme.panelIron, 1.3) : Qt.lighter(Design.Theme.panelIron, 1.08)
                        recessed: groupCard.subgroupFocused
                        chamfer: Design.Metrics.chamferSmall
                        edge: groupCard.subgroupFocused ? Qt.alpha(Design.Theme.accent, 0.55) : groupCard.row.woundedCount > 0 ? root.healthColor(groupCard.row.health) : "transparent"
                        edgeWidth: groupCard.subgroupFocused || groupCard.row.woundedCount > 0 ? 1 : 0
                    }

                    readonly property string activityText: Design.ActivityIcons.summary(root.groupActivity(groupCard.row), root.groupActivityState(groupCard.row)) + (groupCard.row.mixedActivity ? qsTr(" (mixed)") : "")

                    readonly property bool hidden: (groupCard.row.hiddenCount || 0) > 0
                    readonly property string hiddenText: !groupCard.hidden ? "" : groupCard.row.hiddenCount >= groupCard.row.count ? qsTr("Hidden in the woods") : qsTr("%1 hidden in the woods").arg(groupCard.row.hiddenCount)

                    readonly property bool showsStrength: root.hasSoldierCount(groupCard.row)
                    readonly property string strength: groupCard.showsStrength ? root.strengthTextCompact(groupCard.row) : ""

                    Accessible.role: Accessible.Button
                    Accessible.name: groupCard.row.name + " ×" + groupCard.row.count + (groupCard.row.veteranCount > 0 ? " · " + qsTr("Veterans %1/%2").arg(groupCard.row.veteranCount).arg(groupCard.row.count) : "")
                    Accessible.description: (groupCard.showsStrength ? groupCard.strength + qsTr(" soldiers — ") : Math.round(groupCard.row.health * 100) + "% — ") + groupCard.activityText + (groupCard.hidden ? " — " + groupCard.hiddenText : "")

                    ToolTip.visible: groupMouse.containsMouse
                    ToolTip.delay: Design.Metrics.tooltipDelay
                    ToolTip.text: groupCard.Accessible.name + (groupCard.showsStrength ? " — " + qsTr("%1 soldiers").arg(groupCard.strength) : "") + "\n" + groupCard.activityText + (groupCard.hidden ? "\n" + groupCard.hiddenText : "")

                    Portrait {
                        id: portraitFrame

                        anchors.left: parent.left
                        anchors.leftMargin: groupFlow.compactCards ? Math.round((groupFlow.cardWidth - portraitFrame.width) / 2) : Design.Metrics.space8
                        anchors.top: parent.top
                        anchors.topMargin: groupFlow.compactCards ? Design.Metrics.space4 : Math.round((groupFlow.cardHeight - portraitFrame.height) / 2)
                        width: Math.min(Design.Metrics.space24 * 2, groupFlow.cardHeight - Design.Metrics.space12)
                        height: width
                        source: root.iconFor(groupCard.row.typeKey, groupCard.row.nation, groupCard.row.name)

                        Rectangle {
                            anchors.right: parent.right
                            anchors.rightMargin: -Design.Metrics.space4
                            anchors.top: parent.top
                            anchors.topMargin: -Design.Metrics.space4
                            width: Math.max(Design.Metrics.space16, groupCount.implicitWidth + Design.Metrics.space8)
                            height: Design.Metrics.space16
                            color: Design.Theme.backgroundDeep

                            Text {
                                id: groupCount

                                anchors.centerIn: parent
                                text: "×" + groupCard.row.count
                                color: Design.Theme.accent
                                font.family: Design.Typography.family
                                font.pixelSize: Design.Typography.caption
                                font.weight: Design.Typography.bold
                            }
                        }

                        VeteranMark {
                            objectName: "selectionGroupVeteran_" + groupCard.row.typeKey
                            visible: groupCard.row.veteranCount > 0
                            anchors.left: parent.left
                            anchors.top: parent.top
                            anchors.margins: -Design.Metrics.space2
                        }

                        Design.IronWell {
                            objectName: "selectionGroupHidden_" + groupCard.row.typeKey

                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            anchors.margins: -Design.Metrics.space2
                            width: Design.Metrics.space12
                            height: width
                            visible: groupCard.hidden
                            edge: Design.Theme.success
                            edgeWidth: Design.Metrics.borderFocus

                            Rectangle {
                                anchors.centerIn: parent
                                width: parent.width / 3
                                height: width
                                radius: width / 2
                                color: Design.Theme.success
                            }
                        }

                        Design.IronVectorIcon {
                            anchors.left: parent.left
                            anchors.bottom: parent.bottom
                            anchors.margins: -Design.Metrics.space2
                            width: Design.Metrics.iconSmall
                            height: width
                            visible: root.groupActivity(groupCard.row) !== "idle"
                            iconId: Design.ActivityIcons.iconFor(root.groupActivity(groupCard.row))
                            monochrome: true
                            tint: root.groupActivityState(groupCard.row) === "unavailable" ? Design.Theme.danger : root.groupActivityState(groupCard.row) === "interrupted" ? Design.Theme.warning : Design.Theme.accent
                        }
                    }

                    Text {
                        id: groupName

                        anchors.left: portraitFrame.right
                        anchors.leftMargin: Design.Metrics.space8
                        anchors.right: parent.right
                        anchors.rightMargin: Design.Metrics.space8
                        anchors.top: parent.top
                        anchors.topMargin: Design.Metrics.space8
                        visible: !groupFlow.compactCards
                        text: groupCard.row.name
                        color: Design.Theme.textPrimary
                        font.family: Design.Typography.family
                        font.pixelSize: Design.Typography.caption
                        font.weight: Design.Typography.medium
                        elide: Text.ElideRight
                    }

                    Design.IronProgressBar {
                        id: groupHealth

                        objectName: "selectionGroupHealthBar_" + groupCard.row.typeKey

                        anchors.left: groupFlow.compactCards ? parent.left : portraitFrame.right
                        anchors.leftMargin: groupFlow.compactCards ? Design.Metrics.space8 : Design.Metrics.space8
                        anchors.right: parent.right
                        anchors.rightMargin: Design.Metrics.space8
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: groupFlow.compactCards ? Design.Metrics.space4 : Design.Metrics.space8
                        value: groupCard.row.health
                        fillColor: root.healthColor(value)
                    }

                    Text {
                        objectName: "selectionGroupStrength_" + groupCard.row.typeKey

                        anchors.left: portraitFrame.right
                        anchors.leftMargin: Design.Metrics.space8
                        anchors.right: parent.right
                        anchors.rightMargin: Design.Metrics.space8
                        anchors.bottom: groupHealth.top
                        anchors.bottomMargin: Design.Metrics.space2
                        visible: !groupFlow.compactCards && groupFlow.cardHeight >= Design.Metrics.space24 * 3 && (groupCard.showsStrength || groupCard.row.woundedCount > 0)
                        text: groupCard.showsStrength ? groupCard.strength : qsTr("%1 wounded").arg(groupCard.row.woundedCount)
                        color: groupCard.showsStrength ? root.healthColor(groupCard.row.health) : Design.Theme.warning
                        font.family: Design.Typography.family
                        font.pixelSize: Design.Typography.caption
                        font.weight: groupCard.showsStrength ? Design.Typography.bold : Design.Typography.regular
                        elide: Text.ElideRight
                    }

                    MouseArea {
                        id: groupMouse

                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: function (mouse) {
                            root.activateGroup(groupCard.row.typeKey);
                            mouse.accepted = true;
                        }
                    }
                }
            }
        }
    }
}
