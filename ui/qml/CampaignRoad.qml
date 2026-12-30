import QtQuick 2.15
import QtQuick.Controls 2.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design

// The numbered stops on the road and the dispatch for the one being read.
Item {
    id: root

    required property real unit
    required property string campaign_title
    required property string progress
    required property var places
    required property var statuses
    required property int current_index
    required property int selected_index
    required property string title
    required property string description
    required property string date
    required property string note

    readonly property real margin: 34 * unit
    readonly property color ink: "#2e1c1b"
    readonly property color road: "#641b52"

    signal chosen(int index)

    component Writing: Text {
        color: root.ink
        font.family: Design.Typography.family
        font.pixelSize: Design.Typography.painted(23, root.unit)
        font.bold: true
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
    }

    component InkScrollBar: ScrollBar {
        policy: size < 1 ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
        contentItem: Rectangle {
            implicitWidth: Math.max(4, Math.round(5 * root.unit))
            color: root.road
            opacity: 0.8
        }
    }

    Column {
        id: heading

        x: root.margin
        y: 24 * root.unit
        width: parent.width - 2 * root.margin

        Writing {
            width: parent.width
            text: root.campaign_title
            font.family: Design.Typography.displayFamily
            font.pixelSize: Design.Typography.painted(36, root.unit)
        }

        Writing {
            objectName: "campaignProgress"
            width: parent.width
            text: root.progress
            color: root.road
        }
    }

    ListView {
        id: stops

        objectName: "campaignStops"
        anchors.top: heading.bottom
        anchors.topMargin: 12 * root.unit
        width: parent.width
        height: Math.max(0, Math.min(root.places.length * 52 * root.unit, (root.height - y) * 0.57))
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        currentIndex: root.selected_index
        model: root.places
        keyNavigationEnabled: false
        highlightMoveDuration: 0
        onCurrentIndexChanged: {
            if (currentIndex >= 0)
                positionViewAtIndex(currentIndex, ListView.Contain);
        }
        ScrollBar.vertical: InkScrollBar {
        }

        delegate: Item {
            id: stop

            required property int index
            required property string modelData
            readonly property bool selected: index === root.selected_index
            readonly property bool current: index === root.current_index

            function choose() {
                Design.UiSound.activate();
                root.chosen(index);
            }

            objectName: "campaignStop_" + index
            width: stops.width
            height: Math.max(32 * root.unit, stops.height / Math.max(1, stops.count), name.implicitHeight + 5 * root.unit, state_word.implicitHeight + 5 * root.unit)
            activeFocusOnTab: true
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Battle %1, %2, %3").arg(index + 1).arg(modelData).arg(state_word.text)
            Accessible.selected: selected
            Accessible.onPressAction: choose()
            Keys.onReturnPressed: choose()
            Keys.onEnterPressed: choose()
            Keys.onSpacePressed: choose()
            onActiveFocusChanged: {
                if (activeFocus)
                    stops.positionViewAtIndex(index, ListView.Contain);
            }

            BrushLine {
                visible: stop.selected || stop.activeFocus || pointer.containsMouse
                opacity: stop.selected ? 1 : 0.16
                x: -18 * root.unit
                width: parent.width + 12 * root.unit
                height: parent.height
                unit: root.unit
            }

            Writing {
                x: root.margin
                anchors.verticalCenter: parent.verticalCenter
                text: stop.index + 1
                color: stop.selected ? "#ffdb8c" : root.road
            }

            Writing {
                id: name

                x: root.margin + 36 * root.unit
                width: state_word.x - x - 12 * root.unit
                anchors.verticalCenter: parent.verticalCenter
                text: stop.modelData
                font.pixelSize: Design.Typography.painted(25, root.unit)
                color: stop.selected ? "#f6ecd6" : stop.current ? root.road : root.ink
                font.underline: stop.activeFocus || pointer.containsMouse
            }

            Writing {
                id: state_word

                anchors.right: parent.right
                anchors.rightMargin: root.margin
                anchors.verticalCenter: parent.verticalCenter
                width: Math.min(implicitWidth, parent.width * 0.3)
                horizontalAlignment: Text.AlignRight
                text: root.statuses[stop.index] || ""
                color: stop.selected ? "#ffdb8c" : stop.current ? root.road : "#623021"
                font.pixelSize: Design.Typography.painted(21, root.unit)
            }

            MouseArea {
                id: pointer

                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: stop.choose()
            }
        }
    }

    Image {
        id: rule

        x: root.margin
        anchors.top: stops.bottom
        anchors.topMargin: 18 * root.unit
        width: heading.width
        height: 6 * root.unit
        source: "qrc:/assets/ui/brush_mark.png"
    }

    Flickable {
        id: dispatch

        objectName: "campaignDispatch"
        anchors.top: rule.bottom
        anchors.topMargin: 14 * root.unit
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 16 * root.unit
        width: parent.width - 12 * root.unit
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        contentHeight: writing.implicitHeight
        ScrollBar.vertical: InkScrollBar {
        }

        Column {
            id: writing

            x: root.margin
            width: heading.width
            spacing: 6 * root.unit

            Writing {
                width: parent.width
                text: root.date ? qsTr("Battle %1  ·  %2").arg(root.selected_index + 1).arg(root.date) : qsTr("Battle %1").arg(root.selected_index + 1)
                color: root.road
                font.pixelSize: Design.Typography.painted(21, root.unit)
            }

            Writing {
                objectName: "campaignMissionTitle"
                width: parent.width
                text: root.title
                font.family: Design.Typography.displayFamily
                font.pixelSize: Design.Typography.painted(30, root.unit)
            }

            Writing {
                objectName: "campaignMissionNote"
                visible: text.length > 0
                width: parent.width
                text: root.note
                color: "#7d2c1e"
                font.pixelSize: Design.Typography.painted(21, root.unit)
            }

            Writing {
                objectName: "campaignMissionDescription"
                width: parent.width
                text: root.description
                font.bold: false
            }
        }
    }

    Writing {
        x: root.margin
        width: heading.width
        anchors.bottom: dispatch.bottom
        visible: dispatch.contentHeight + height + 12 * root.unit <= dispatch.height
        color: "#623021"
        font.pixelSize: Design.Typography.painted(19, root.unit)
        text: qsTr("PgUp / PgDn to browse battles") + "\n" + qsTr("Drag to move the map, scroll to zoom")
    }

    onSelected_indexChanged: {
        dispatch.cancelFlick();
        dispatch.contentY = 0;
    }
}
