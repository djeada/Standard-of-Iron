import QtQuick 2.15
import QtQuick.Layouts 1.15
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0

Design.IronPanel {
    id: root

    property var mission: (typeof game !== 'undefined' && game && game.mission) ? game.mission : null
    readonly property bool has_quests: mission !== null && mission.outposts_limit > 0
    readonly property var watch: (mission && mission.watch) || ({})
    readonly property var tale: watch.tale || ({})
    readonly property string rallyKey: {
        var revision = InputBindings.revision;
        return InputBindings.display_shortcut_for("commander.rally") || InputBindings.display_shortcut_for("commander.rally", 1) || "";
    }
    property string companionLine: ""
    property bool directControl: false
    property string tracked: ""
    readonly property var candidates: (watch.sites || []).filter(function (site) {
            return !site.complete;
        })
    readonly property var selectedSite: candidates.find(function (site) {
            return site.id === root.tracked;
        })
    readonly property var target: selectedSite || watch.focus || ({})
    readonly property string cycleKey: {
        var revision = InputBindings.revision;
        return InputBindings.display_shortcut_for("commander.next_watch_target") || InputBindings.display_shortcut_for("commander.next_watch_target", 1) || "";
    }
    onCandidatesChanged: {
        if (tracked && !candidates.some(function (site) {
                return site.id === root.tracked;
            }))
            tracked = "";
    }
    readonly property int lost: has_quests ? mission.outposts_lost : 0
    readonly property int limit: has_quests ? mission.outposts_limit : 0
    readonly property color pressure: lost >= limit - 1 ? Design.Theme.rubric : (lost > 0 ? Design.Theme.rubric : Design.Theme.inkMuted)
    readonly property var shrines: (watch.sites || []).filter(function (site) {
            return !site.post;
        })

    function cycle_target() {
        // A full circuit returns to automatic tracking. Skip that destination
        // in the manual list so the shortcut always changes the bearing.
        var focusId = (watch.focus || {}).id;
        var choices = candidates.filter(function (site) {
                return site.id !== focusId;
            });
        var index = choices.findIndex(function (site) {
                return site.id === root.tracked;
            });
        tracked = index + 1 < choices.length ? choices[index + 1].id : "";
    }

    function benefit(site) {
        if (!site.support)
            return site.complete ? "" : qsTr("Optional");
        if (site.threat === "skeleton_archer")
            return qsTr("−%1 archers").arg(site.support);
        if (site.threat === "grave_priest")
            return qsTr("−%1 priests").arg(site.support);
        return qsTr("−%1 squads").arg(site.support);
    }

    function order() {
        var site = root.target;
        if (!site.name)
            return "";
        if (site.contested)
            return site.progress ? qsTr("Contested · bring reinforcements · %1%").arg(site.progress) : qsTr("Contested · bring reinforcements");
        if (site.progress && site.receding)
            return qsTr("Return inside the ring · %1%").arg(site.progress);
        if (site.progress)
            return qsTr("Hold your ground · %1%").arg(site.progress);
        if (site.post) {
            if (site.lost || !site.squads)
                return qsTr("Retake the post");
            return qsTr("Hold within %1 m to recruit %2 squads").arg(site.radius).arg(site.squads);
        }
        if (site.cleared)
            return qsTr("Stand by the shrine to purify it");
        if (site.next_rising > 0 && tale.stones && tale.stones.length)
            return qsTr("Stand by each burial stone for 1 s · %1 s left").arg(site.next_rising);
        if (site.next_rising > 0)
            return qsTr("Next rising in %1 s").arg(site.next_rising);
        if (site.awakened)
            return qsTr("Rising %1/%2 · Squads left %3").arg(site.wave).arg(site.waves).arg(site.guardians);
        if (site.id === "shrine_sentinels" && tale.muster && tale.muster.x !== undefined) {
            if (tale.sounded)
                return qsTr("%1/%2 squads gathered · advance when ready").arg(tale.present).arg(tale.total);
            if (tale.atHorn && directControl && rallyKey)
                return qsTr("Press %1 to rally the survivors").arg(rallyKey);
            return qsTr("Rally at the Iron Way or advance to the shrine");
        }
        return site.hold ? qsTr("Defeat the guardians and hold the shrine") : qsTr("Defeat the guardians");
    }

    objectName: "watchTracker"
    accessibleName: qsTr("Night watch")
    implicitWidth: Design.A11y.scaled(274)
    implicitHeight: content.implicitHeight + contentPadding * 2
    still: true

    ColumnLayout {
        id: content

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        spacing: Design.Metrics.space4

        RowLayout {
            visible: !!root.target.name
            Layout.fillWidth: true
            spacing: Design.Metrics.space8

            Design.IronStandard {
                Layout.preferredHeight: Design.Metrics.space24
                Layout.preferredWidth: Math.round(Design.Metrics.space24 * 0.8)
            }

            Text {
                Layout.fillWidth: true
                text: root.target.name || ""
                elide: Text.ElideRight
                color: Design.Theme.ink
                font.family: Design.Typography.displayFamily
                font.pixelSize: Design.Typography.body
                font.weight: Design.Typography.bold
            }

            Text {
                visible: root.target.distance >= 0
                text: qsTr("%1 m").arg(root.target.distance || 0)
                color: Design.Theme.inkMuted
                font.family: Design.Typography.family
                font.pixelSize: Design.Typography.caption
            }
        }

        Text {
            visible: text.length > 0
            Layout.fillWidth: true
            text: root.order()
            wrapMode: Text.WordWrap
            color: root.target.contested || root.target.receding ? Design.Theme.rubric : Design.Theme.ink
            font.family: Design.Typography.family
            font.pixelSize: Design.Typography.caption
        }

        Text {
            visible: text.length > 0
            Layout.fillWidth: true
            text: root.companionLine
            wrapMode: Text.WordWrap
            color: Design.Theme.inkMuted
            font.family: Design.Typography.family
            font.pixelSize: Design.Typography.caption
            font.italic: true
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: root.target.progress ? Design.Metrics.space4 : 1
            color: Qt.alpha(Design.Theme.ink, 0.25)

            Rectangle {
                height: parent.height
                width: parent.width * (root.target.progress || 0) / 100
                color: root.target.contested || root.target.receding ? Design.Theme.rubric : Design.Theme.ink
            }
        }

        Repeater {
            model: root.shrines.length

            delegate: RowLayout {
                id: shrine

                required property int index
                readonly property var modelData: root.shrines[index] || ({})
                readonly property bool selected: root.target.id === modelData.id
                readonly property bool done: modelData.complete
                readonly property color tint: done ? Design.Theme.ink : (selected || hover.hovered ? Design.Theme.rubric : (modelData.optional ? Design.Theme.inkMuted : Design.Theme.ink))

                Layout.fillWidth: true
                spacing: Design.Metrics.space8

                HoverHandler {
                    id: hover

                    enabled: !root.directControl
                    cursorShape: Qt.PointingHandCursor
                }

                TapHandler {
                    enabled: !root.directControl
                    onTapped: {
                        root.tracked = shrine.done || root.tracked === shrine.modelData.id ? "" : shrine.modelData.id;
                        if (typeof game !== 'undefined' && game.camera)
                            game.camera.look_at_world(shrine.modelData.world_x, shrine.modelData.world_z);
                    }
                }

                Text {
                    Layout.preferredWidth: Design.A11y.scaled(12)
                    text: shrine.done ? "✓" : (shrine.modelData.optional ? "◇" : "◆")
                    color: shrine.tint
                    font.family: Design.Typography.family
                    font.pixelSize: Design.Typography.caption
                }

                Text {
                    Layout.fillWidth: true
                    text: shrine.modelData.name
                    elide: Text.ElideRight
                    color: shrine.tint
                    font.family: Design.Typography.family
                    font.pixelSize: Design.Typography.caption
                    font.weight: shrine.selected ? Design.Typography.bold : Design.Typography.medium
                }

                Text {
                    visible: !!shrine.modelData.optional
                    text: root.benefit(shrine.modelData)
                    color: shrine.tint
                    font.family: Design.Typography.family
                    font.pixelSize: Design.Typography.caption
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Qt.alpha(Design.Theme.ink, 0.25)
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Design.Metrics.space8

            Text {
                Layout.fillWidth: true
                text: qsTr("Posts lost · %1/%2").arg(root.lost).arg(root.limit)
                wrapMode: Text.WordWrap
                color: root.pressure
                font.family: Design.Typography.family
                font.pixelSize: Design.Typography.caption
                font.weight: Design.Typography.medium
            }

            RowLayout {
                visible: root.directControl && root.cycleKey.length > 0 && root.candidates.length > 1
                spacing: Design.Metrics.space4

                Rectangle {
                    Layout.preferredWidth: cycleLabel.implicitWidth + Design.Metrics.space8
                    Layout.preferredHeight: cycleLabel.implicitHeight + Design.Metrics.space2
                    color: Design.Theme.rubric

                    Text {
                        id: cycleLabel

                        anchors.centerIn: parent
                        text: root.cycleKey
                        color: Design.Theme.parchment
                        font.family: Design.Typography.family
                        font.pixelSize: Design.Typography.caption
                        font.weight: Design.Typography.bold
                    }
                }

                Text {
                    text: qsTr("Next target")
                    color: Design.Theme.ink
                    font.family: Design.Typography.family
                    font.pixelSize: Design.Typography.caption
                }
            }

            Repeater {
                model: root.directControl ? 0 : root.limit

                Rectangle {
                    required property int index

                    Layout.preferredWidth: Design.Metrics.space8
                    Layout.preferredHeight: Design.Metrics.space8
                    color: index < root.lost ? Design.Theme.rubric : Qt.alpha(Design.Theme.ink, 0.25)
                    border.color: index < root.lost ? Design.Theme.rubric : Design.Theme.inkMuted
                    border.width: Design.Metrics.borderThin
                }
            }
        }
    }
}
