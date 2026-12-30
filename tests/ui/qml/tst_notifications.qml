import QtQuick 2.15
import QtTest 1.15
import StandardOfIron.Design 1.0

TestCase {
    id: testCase

    name: "Notifications"

    function init() {
        Notifications.clear();
    }

    function cleanup() {
        Notifications.clear();
    }

    function test_higher_priority_preempts_what_is_already_queued() {
        Notifications.info("Spearmen ready");
        Notifications.ambient("Supply route restored");
        Notifications.critical("Commander lost");
        compare(Notifications.count, 3);
        compare(Notifications.current.message, "Commander lost");
        compare(Notifications.queue[1].message, "Spearmen ready");
        compare(Notifications.queue[2].message, "Supply route restored");
    }

    function test_equal_priority_keeps_arrival_order() {
        Notifications.urgent("First");
        Notifications.urgent("Second");
        Notifications.urgent("Third");
        compare(Notifications.queue[0].message, "First");
        compare(Notifications.queue[1].message, "Second");
        compare(Notifications.queue[2].message, "Third");
    }

    function test_repeated_channel_collapses_into_one_row() {
        Notifications.urgent("Barracks under attack", {
                "channel": "under-attack"
            });
        Notifications.urgent("Barracks under attack", {
                "channel": "under-attack"
            });
        Notifications.urgent("Barracks under attack", {
                "channel": "under-attack"
            });
        compare(Notifications.count, 1);
        compare(Notifications.current.repeats, 3);
    }

    function test_a_repeat_can_escalate_the_channel_priority() {
        Notifications.info("Commander wounded", {
                "channel": "commander"
            });
        Notifications.critical("Commander dying", {
                "channel": "commander"
            });
        compare(Notifications.count, 1);
        compare(Notifications.current.priority, "critical");
        compare(Notifications.current.message, "Commander dying");
    }

    function test_a_repeat_never_downgrades_the_channel_priority() {
        Notifications.critical("Commander dying", {
                "channel": "commander"
            });
        Notifications.info("Commander stable", {
                "channel": "commander"
            });
        compare(Notifications.current.priority, "critical");
    }

    function test_watch_expires_a_hidden_wave_but_preserves_other_notices() {
        Notifications.critical("Hold");
        Notifications.info("First rising", {
                "watchSecond": 10
            });
        Notifications.urgent("Post lost", {
                "watchSecond": 10
            });
        Notifications.info("Orders", {
                "watchSecond": 10,
                "sticky": true
            });
        Notifications.expireWatch(18);
        compare(Notifications.count, 3);
        compare(Notifications.queue[1].message, "Post lost");
        Notifications.expireWatch(22);
        compare(Notifications.count, 2);
        compare(Notifications.queue[1].message, "Orders");
    }

    function test_watch_repeat_refreshes_only_that_channel_and_resets_on_retry() {
        Notifications.info("First rising", {
                "channel": "wave",
                "watchSecond": 10
            });
        Notifications.info("First rising", {
                "channel": "wave",
                "watchSecond": 15
            });
        Notifications.expireWatch(18);
        compare(Notifications.count, 1);
        Notifications.expireWatch(0);
        compare(Notifications.count, 0);
    }

    function test_unknown_priority_falls_back_to_info() {
        Notifications.push("whenever", "Reinforcements sighted");
        compare(Notifications.current.priority, "info");
    }

    function test_dismiss_removes_only_the_named_entry() {
        var first = Notifications.info("First");
        Notifications.info("Second");
        verify(Notifications.dismiss(first));
        compare(Notifications.count, 1);
        compare(Notifications.current.message, "Second");
        verify(!Notifications.dismiss(first), "dismissing twice should report no-op");
    }

    function test_activating_an_entry_runs_its_action_and_dismisses_it() {
        var looked = 0;
        var id = Notifications.urgent("Your Barracks is under attack", {
                "activate": function () {
                    looked += 1;
                }
            });
        verify(Notifications.activate(id));
        compare(looked, 1, "clicking an alert should take the player to it");
        compare(Notifications.count, 0);
        var plain = Notifications.info("Spearmen ready");
        verify(Notifications.activate(plain), "an entry without an action still dismisses");
    }

    function test_host_renders_the_top_of_the_queue() {
        Notifications.info("Spearmen ready");
        Notifications.critical("Commander lost");
        var host = hostComponent.createObject(testCase);
        verify(host !== null, "NotificationHost failed to instantiate");
        compare(host.entries.length, 2);
        compare(host.entries[0].message, "Commander lost");
        host.destroy();
    }

    function test_host_shows_at_most_the_configured_row_count() {
        for (var i = 0; i < 6; ++i)
            Notifications.info("Message " + i);
        var host = hostComponent.createObject(testCase, {
                "visibleCount": 2
            });
        compare(host.entries.length, 2);
        host.destroy();
    }

    function test_a_newcomer_leaves_the_rows_of_older_notices_alone() {
        Notifications.info("The graves open");
        var host = hostComponent.createObject(testCase);
        var row = findChild(host, "notificationRow");
        Notifications.critical("Commander lost");
        Notifications.info("Wave incoming");
        compare(host.entries[1].message, "The graves open");
        compare(row.index, 1, "the older notice moves down");
        compare(row.message, "The graves open");
        verify(row.dwelling, "and its clock keeps running");
        host.destroy();
    }

    function test_a_repeat_updates_the_row_in_place() {
        Notifications.info("Barracks under attack", {
                "channel": "under-attack"
            });
        var host = hostComponent.createObject(testCase);
        var row = findChild(host, "notificationRow");
        Notifications.info("Barracks under attack", {
                "channel": "under-attack"
            });
        compare(row.count, 2);
        host.destroy();
    }

    Component {
        id: hostComponent

        NotificationHost {
        }
    }
}
