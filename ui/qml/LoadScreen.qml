import QtQuick 2.15
import QtQuick.Controls 2.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0

Rectangle {
    id: load_screen

    property real progress: 0
    property real display_progress: 0
    property real target_progress: 0
    property bool is_loading: false
    property string stage_text: qsTr("Loading...")
    property bool use_real_progress: true
    property int bg_index: Math.floor(Math.random() * StyleGuide.backdrops.length)

    property var dispatch: null
    readonly property bool hasDispatch: !!(dispatch && dispatch.title && dispatch.teaching_goal)

    Connections {
        target: typeof game !== "undefined" && game ? game.setup : null
        ignoreUnknownSignals: true
        function onCurrent_mission_changed() {
            if (load_screen.is_loading && game.setup.current_mission_objectives) {
                load_screen.dispatch = game.setup.current_mission_objectives();
                tip_plate.draw_tip();
            }
        }
    }

    function complete_loading() {
        load_screen.target_progress = 1;
        load_screen.display_progress = 1;
    }

    anchors.fill: parent
    clip: true
    color: Design.Theme.backgroundDeep
    visible: is_loading

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        hoverEnabled: true
        onWheel: function (wheel) {
            wheel.accepted = true;
        }
    }
    onIs_loadingChanged: {
        if (is_loading) {
            bg_index = (bg_index + 1) % StyleGuide.backdrops.length;
            target_progress = 0;
            display_progress = 0;
            tip_plate.draw_tip();
        } else {
            dispatch = null;
            target_progress = 1;
            display_progress = 1;
        }
    }
    onProgressChanged: {
        if (!use_real_progress)
            return;
        target_progress = Math.max(target_progress, progress);
    }

    Timer {
        id: progressTicker

        interval: 16
        running: is_loading
        repeat: true
        onTriggered: {
            var target = target_progress;
            if (use_real_progress && target < 0.98)
                target = Math.min(0.98, Math.max(target, display_progress + 0.002));
            var delta = target - display_progress;
            var step = delta * 0.15;
            if (step < 0.001 && delta > 0)
                step = 0.001;
            display_progress = Math.min(1, Math.max(0, display_progress + step));
        }
    }

    Image {
        anchors.fill: parent
        visible: !Design.Theme.highContrast
        source: StyleGuide.backdrops[load_screen.bg_index]
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
    }

    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop {
                position: 0
                color: Qt.alpha(Design.Theme.backgroundDeep, 0.06)
            }
            GradientStop {
                position: 0.42
                color: Qt.alpha(Design.Theme.backgroundDeep, 0.22)
            }
            GradientStop {
                position: 0.70
                color: Qt.alpha(Design.Theme.backgroundDeep, 0.89)
            }
            GradientStop {
                position: 1
                color: Design.Theme.backgroundDeep
            }
        }
    }

    Column {
        id: loading_content

        objectName: "loading_content"
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: tip_plate.top
        anchors.bottomMargin: Design.Metrics.space16
        spacing: Design.Metrics.space12
        width: tip_plate.width

        Design.IronHeading {
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(implicitWidth, parent.width)
            text: load_screen.hasDispatch ? load_screen.dispatch.title : qsTr("Loading...")
            pixelSize: load_screen.height < 500 ? Design.Typography.heading : Design.Typography.title
        }

        Design.IronProgressBar {
            width: parent.width
            height: Design.Metrics.space8
            value: Math.max(0, Math.min(1, load_screen.display_progress))
            fillColor: Design.Theme.accent
        }

        Item {
            width: parent.width
            height: Math.max(stage_label.implicitHeight, percentage.implicitHeight)

            Text {
                id: stage_label

                anchors.left: parent.left
                anchors.right: percentage.left
                anchors.rightMargin: Design.Metrics.space16
                text: load_screen.stage_text
                color: Design.Theme.textPrimary
                font.family: Design.Typography.family
                font.pixelSize: Design.Typography.label
                elide: Text.ElideRight
            }

            Text {
                id: percentage

                anchors.right: parent.right
                text: qsTr("%1%").arg(Math.floor(load_screen.display_progress * 100))
                color: Design.Theme.textPrimary
                font.family: Design.Typography.family
                font.pixelSize: Design.Typography.label
                font.weight: Design.Typography.bold
            }
        }
    }

    Item {
        id: tip_plate
        objectName: "tip_plate"

        function draw_tip() {
            if (load_screen.hasDispatch && load_screen.dispatch.teaching_goal) {
                tip_text.text = load_screen.dispatch.teaching_goal;
                return;
            }
            if (typeof LoadingTips === "undefined")
                return;
            var drawn = LoadingTips.next();
            if (drawn.length > 0)
                tip_text.text = drawn;
        }

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Math.max(30, parent.height * 0.075)
        width: Math.min(parent.width * 0.72, 820)
        height: tip_column.implicitHeight
        visible: tip_text.text.length > 0
        opacity: 1

        Component.onCompleted: tip_plate.draw_tip()

        SequentialAnimation {
            id: tip_turn

            NumberAnimation {
                target: tip_plate
                property: "opacity"
                to: 0
                duration: Design.A11y.reducedMotion ? 0 : 420
                easing.type: Easing.InQuad
            }

            ScriptAction {
                script: tip_plate.draw_tip()
            }

            NumberAnimation {
                target: tip_plate
                property: "opacity"
                to: 1
                duration: Design.A11y.reducedMotion ? 0 : 420
                easing.type: Easing.OutQuad
            }
        }

        Timer {
            interval: 7000
            running: load_screen.is_loading && tip_plate.visible && !load_screen.hasDispatch
            repeat: true
            onTriggered: {
                if (!tip_turn.running)
                    tip_turn.start();
            }
        }

        Column {
            id: tip_column

            width: parent.width
            spacing: 10

            Text {
                id: tip_text

                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: ""
                color: Design.Theme.textSecondary
                font.family: Design.Typography.displayFamily
                font.pixelSize: Design.Typography.body
                font.italic: true
                font.letterSpacing: 0.4
                style: Text.Raised
                styleColor: Design.Theme.backgroundDeep
            }
        }
    }
}
