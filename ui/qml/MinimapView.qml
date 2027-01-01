import QtQuick 2.15
import QtQuick.Window 2.15
import StandardOfIron.Design 1.0 as Design

// The minimap: a patch of painted plaster in the shape of the map, and the marks on it.
// It is square and has no frame. Beside the map it is clear and lets the mouse through.
Item {
    id: view

    property var minimap: null
    property var waveAlerts: []
    property var taskPins: []
    // The id of the task that is watched now, if the tasks have ids.
    property string currentTask: ""
    property var tutorialPins: []
    property string tip: ""
    property string accessibleName: ""

    readonly property bool pressed: mouse.pressed
    readonly property bool hovered: mouse.containsMouse

    readonly property bool ready: picture.status === Image.Ready
    readonly property real unit: view.width / 216
    readonly property int realPixels: Math.round(view.width * Screen.devicePixelRatio)

    // The picture is made at the size at which it is shown.
    function fit_picture() {
        if (view.visible && view.minimap && view.realPixels > 0)
            view.minimap.set_display_size(view.realPixels);
    }

    onVisibleChanged: view.fit_picture()
    onRealPixelsChanged: view.fit_picture()
    onMinimapChanged: view.fit_picture()
    Accessible.role: Accessible.Graphic
    Accessible.name: view.accessibleName

    Image {
        id: picture

        property int image_version: 0

        function bump_version() {
            picture.image_version++;
        }

        anchors.fill: parent
        source: image_version > 0 ? "image://minimap/v" + image_version : ""
        fillMode: Image.PreserveAspectFit
        smooth: true
        cache: false
        asynchronous: false

        Connections {
            function onImage_changed() {
                Qt.callLater(picture.bump_version);
            }

            target: view.minimap
        }
    }

    // The map lies as the camera looks, so north is seldom up. The warnings name the
    // directions, and this is where they are counted from.
    Text {
        readonly property point place: view.minimap && view.minimap.north_mark ? view.minimap.north_mark : Qt.point(0, 0)

        objectName: "minimapNorth"
        visible: view.ready && place.x > 0
        x: place.x * view.width - width / 2
        y: place.y * view.height - height / 2
        text: qsTr("N", "north, one letter on the minimap")
        color: Design.Theme.limewash
        style: Text.Outline
        styleColor: Design.Theme.limewashEdge
        font.family: Design.Typography.family
        font.pixelSize: Design.Typography.painted(17, view.unit)
        font.bold: true
    }

    // The lists of marks are published anew whenever anything in them moves, so a mark
    // reads its entry and is not made again with it.

    // Where the next wave comes from.
    Repeater {
        model: view.waveAlerts ? view.waveAlerts.length : 0

        delegate: MinimapMark {
            required property int index
            readonly property var pin: view.waveAlerts[index] || ({})

            visible: view.ready
            x: (pin.nx || 0) * view.width
            y: (pin.ny || 0) * view.height
            z: 13
            unit: view.unit
            calling: true
        }
    }

    // Each live feeder shrine has a thread to the dragon's prison. Both
    // endpoints are pins, so the threads turn with the map and go dark on capture.
    readonly property var prison: (taskPins || []).find(function (pin) {
            return pin.id === "shrine_sentinels";
        })

    Repeater {
        model: view.prison ? ["old_graveyard", "sunken_necropolis"] : []

        delegate: Rectangle {
            id: thread

            required property string modelData
            readonly property var start: (view.taskPins || []).find(function (pin) {
                    return pin.id === thread.modelData;
                })
            readonly property real dx: view.prison ? view.prison.nx * view.width - x : 0
            readonly property real dy: view.prison ? view.prison.ny * view.height - y - height / 2 : 0

            visible: view.ready && !!start && !!view.prison
            x: start ? start.nx * view.width : 0
            y: start ? start.ny * view.height - height / 2 : 0
            z: 8
            width: Math.sqrt(dx * dx + dy * dy)
            height: Math.max(3, 4 * view.unit)
            transformOrigin: Item.Left
            rotation: Math.atan2(dy, dx) * 180 / Math.PI
            color: "#9952aaa9"

            Rectangle {
                anchors.centerIn: parent
                width: parent.width
                height: Math.max(1, view.unit)
                color: "#bafff8"

                SequentialAnimation on opacity  {
                    running: thread.visible && !Design.A11y.reducedMotion
                    loops: Animation.Infinite

                    NumberAnimation {
                        to: 0.3
                        duration: 900
                    }

                    NumberAnimation {
                        to: 1
                        duration: 900
                    }
                }
            }
        }
    }

    Repeater {
        model: view.taskPins ? view.taskPins.length : 0

        delegate: MinimapMark {
            required property int index
            readonly property var pin: view.taskPins[index] || ({})
            readonly property bool current: pin.id ? pin.id === view.currentTask : pin.active !== false

            visible: view.ready
            x: (pin.nx || 0) * view.width
            y: (pin.ny || 0) * view.height
            z: current ? 12 : 11
            unit: view.unit
            task: true
            small: !current
            lost: !!pin.lost
        }
    }

    Repeater {
        model: view.tutorialPins ? view.tutorialPins.length : 0

        delegate: MinimapMark {
            required property int index
            readonly property var pin: view.tutorialPins[index] || ({})

            visible: view.ready && pin.nx !== undefined
            x: (pin.nx || 0) * view.width
            y: (pin.ny || 0) * view.height
            z: 13
            unit: view.unit
            task: true
            calling: true
        }
    }

    ListModel {
        id: orderPingModel
    }

    Connections {
        function onOrder_ping(nx, ny, color, rejected, lifetime_seconds) {
            while (orderPingModel.count >= 12)
                orderPingModel.remove(0);
            orderPingModel.append({
                    "nx": nx,
                    "ny": ny,
                    "pingColor": color,
                    "rejected": rejected,
                    "lifetimeMs": Math.max(200, lifetime_seconds * 1000)
                });
        }

        target: view.minimap
    }

    // An order closes in on its place. A refused one opens and is gone.
    Repeater {
        model: orderPingModel

        delegate: Rectangle {
            id: orderPing

            required property int index
            required property real nx
            required property real ny
            required property string pingColor
            required property bool rejected
            required property real lifetimeMs

            property real ease: 0

            function retire() {
                if (orderPing.index >= 0 && orderPing.index < orderPingModel.count)
                    orderPingModel.remove(orderPing.index);
            }

            visible: view.ready
            x: orderPing.nx * view.width - width / 2
            y: orderPing.ny * view.height - height / 2
            z: 14
            width: 16 * view.unit * (orderPing.rejected ? 1 + 0.3 * orderPing.ease : 1 - 0.4 * orderPing.ease)
            height: width
            radius: width / 2
            color: "transparent"
            border.width: Math.max(1, Math.round(2 * view.unit))
            border.color: orderPing.pingColor
            opacity: 1 - orderPing.ease

            SequentialAnimation {
                running: true

                NumberAnimation {
                    target: orderPing
                    property: "ease"
                    from: 0
                    to: 1
                    duration: Design.A11y.reducedMotion ? 1 : orderPing.lifetimeMs
                    easing.type: Easing.OutQuad
                }

                ScriptAction {
                    script: orderPing.retire()
                }
            }
        }
    }

    MinimapOverlay {
        minimap: view.minimap
        paintedW: view.ready ? view.width : 0
        paintedH: view.ready ? view.height : 0
    }

    MouseArea {
        id: mouse

        property bool tipDismissed: false

        function dispatch(button, x, y) {
            if (!view.minimap)
                return;
            if (button === Qt.LeftButton)
                view.minimap.on_left_click(x, y, view.width, view.height);
            else
                view.minimap.on_right_click(x, y, view.width, view.height);
        }

        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        hoverEnabled: true
        cursorShape: containsMouse ? Qt.PointingHandCursor : Qt.ArrowCursor
        onPressed: function (event) {
            mouse.tipDismissed = true;
            mouse.dispatch(event.button, event.x, event.y);
        }
        onExited: mouse.tipDismissed = false
        onPositionChanged: function (event) {
            if (event.buttons & Qt.LeftButton)
                mouse.dispatch(Qt.LeftButton, event.x, event.y);
        }

        containmentMask: QtObject {
            function contains(place: point): bool {
                return view.minimap ? view.minimap.is_on_map(place.x, place.y, view.width, view.height) : false;
            }
        }

        Design.IronTooltip {
            visible: mouse.containsMouse && !mouse.pressed && !mouse.tipDismissed
            text: view.tip
        }
    }
}
