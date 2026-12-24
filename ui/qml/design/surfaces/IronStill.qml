import QtQuick 2.15
import QtQuick.Window 2.15

// A surface painted once. What is put inside is drawn into a picture, and the
// screen shows that picture until something in it changes. A battle panel is made
// of dozens of plates, icons and words; drawn as they are they cost every frame
// dozens of draws, as a picture they cost one.
// Not for content that moves all the time: it would be painted twice.
Item {
    id: still

    default property alias content: host.data
    // How far the content draws past the edges of this item (a shadow, a glow).
    property real reach: 0
    property bool active: true

    // The picture has to come out one pixel for one pixel, or letters blur. On a
    // screen scaled by 125% only every fourth unit ends on a whole pixel.
    readonly property int step: {
        var ratio = Screen.devicePixelRatio;
        for (var n = 1; n <= 20; ++n) {
            if (Math.abs(n * ratio - Math.round(n * ratio)) < 0.001)
                return n;
        }
        return 1;
    }

    function whole(length) {
        return Math.ceil(length / still.step) * still.step;
    }

    Item {
        id: picture

        readonly property real reach: still.active ? still.reach : 0

        x: -reach
        y: -reach
        width: still.active ? still.whole(still.width + 2 * reach) : still.width
        height: still.active ? still.whole(still.height + 2 * reach) : still.height
        layer.enabled: still.active && still.width > 0 && still.height > 0

        Item {
            id: host

            x: picture.reach
            y: picture.reach
            width: still.width
            height: still.height
        }
    }
}
