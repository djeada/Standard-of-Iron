import QtQuick 2.15
import QtTest 1.15
import "../../../ui/qml"

TestCase {
    id: testCase

    name: "LoadScreen"
    when: windowShown
    width: 800
    height: 400
    visible: true

    function make_host(viewportHeight) {
        var host = createTemporaryObject(hostComponent, testCase, {
                "width": 800,
                "height": viewportHeight
            });
        verify(host !== null, "the loading screen host was not created");
        wait(1);
        return host;
    }

    function check_progress(host, percent) {
        var bar = findChild(host, "loading_progress_bar");
        var label = findChild(host, "loading_percentage");
        verify(bar !== null && label !== null);
        compare(label.text, percent + "%");
        var track = bar.contentItem;
        verify(track.width > 0);
        fuzzyCompare(track.children[0].width, track.width * percent / 100, 0.1);
    }

    function test_fill_matches_the_number_on_the_same_frame() {
        var host = make_host(400);
        check_progress(host, 0);
        host.screen.progress = -0.5;
        check_progress(host, 0);
        host.screen.progress = 0.5;
        check_progress(host, 50);
        host.screen.progress = 0.72;
        host.screen.progress = 0.899999976;
        check_progress(host, 90);
        host.screen.progress = 0.99999;
        check_progress(host, 99);
        host.screen.progress = 1;
        check_progress(host, 100);
        host.screen.progress = 1.5;
        check_progress(host, 100);
    }

    function test_reopening_uses_progress_already_sent_by_the_engine() {
        var host = make_host(400);
        host.screen.progress = 1;
        host.screen.is_loading = false;
        host.screen.progress = 0.03;
        host.screen.is_loading = true;
        check_progress(host, 3);
        host.screen.progress = 0.25;
        var bar = findChild(host, "loading_progress_bar");
        bar.LayoutMirroring.enabled = true;
        check_progress(host, 25);
        var fill = bar.contentItem.children[0];
        fuzzyCompare(fill.x + fill.width, bar.contentItem.width, 0.1);
    }

    function test_loading_content_stays_above_tip_on_short_viewport() {
        var host = make_host(360);
        var content = findChild(host, "loading_content");
        var tip = findChild(host, "tip_plate");
        verify(content !== null, "the loading content was not found");
        verify(tip !== null, "the loading tip plate was not found");
        verify(content.y + content.height <= tip.y, "the loading content overlaps the tip plate");
    }

    Component {
        id: hostComponent

        Item {
            property alias screen: loadScreen

            LoadScreen {
                id: loadScreen

                anchors.fill: parent
                is_loading: true
            }
        }
    }
}
