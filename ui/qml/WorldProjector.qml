import QtQuick 2.15
import QtQuick.Window 2.15

// Where a place in the field stands on the screen. `tick` goes up when the camera has
// moved, once for each picture: whoever reads it stays on the place he names, and with
// the camera at rest nothing is placed anew. `beat` goes up with the world as well, for
// those who name somebody that walks and have to ask where he is.
Item {
    id: root

    property var camera: null
    property bool active: true
    property real topInset: 0
    property real bottomInset: 0

    readonly property bool ready: root.camera !== null && !!root.camera.project_world

    property int tick: 0
    property int beat: 0

    visible: false
    enabled: false
    Accessible.ignored: true

    function project(wx, wy, wz) {
        if (!root.ready)
            return null;
        var proj = root.camera.project_world(wx, wy, wz);
        if (!proj || !proj.valid)
            return null;
        return proj;
    }

    function clamped_y(y, margin) {
        var low = root.topInset + margin;
        var high = root.height - root.bottomInset - margin;
        if (high <= low)
            return y;
        return Math.max(low, Math.min(high, y));
    }

    Connections {
        target: root.active && root.ready ? root.Window.window : null

        function onAfterAnimating() {
            root.tick = root.camera.shown_view();
            root.beat = root.tick + root.camera.shown_world();
        }
    }
}
