import QtQuick 2.15
import ".." as Design

Item {
    id: root

    property int visibleCount: 3
    property int alignment: Qt.AlignRight
    property real maxHeight: -1

    readonly property var entries: Design.Notifications.queue.slice(0, Math.max(1, visibleCount))
    readonly property int fittingCount: root.count_fitting(rowsRevision)
    property int rowsRevision: 0

    function count_fitting(revision) {
        var total = rows.count;
        if (root.maxHeight < 0)
            return total;
        var used = 0;
        var shown = 0;
        for (var i = 0; i < total; ++i) {
            var row = rows.itemAt(i);
            if (!row)
                break;
            var next = used + (shown > 0 ? column.spacing : 0) + row.implicitHeight;
            if (next > root.maxHeight)
                break;
            used = next;
            shown += 1;
        }
        return shown;
    }

    // A notice keeps its row while it lives: its clock and its fade belong to
    // the row, so a newcomer must not start them again.
    onEntriesChanged: {
        entries.forEach(function (entry, place) {
                var row = {
                    "noticeId": entry.id,
                    "priority": entry.priority,
                    "message": entry.message,
                    "detail": entry.detail,
                    "icon": entry.icon,
                    "repeats": entry.repeats,
                    "sticky": entry.sticky
                };
                var at = place;
                while (at < notices.count && notices.get(at).noticeId !== entry.id)
                    ++at;
                if (at === notices.count) {
                    notices.insert(place, row);
                    return;
                }
                notices.move(at, place, 1);
                notices.set(place, row);
            });
        if (notices.count > entries.length)
            notices.remove(entries.length, notices.count - entries.length);
    }

    ListModel {
        id: notices
    }

    implicitWidth: Design.Metrics.notificationWidth
    implicitHeight: column.implicitHeight
    width: implicitWidth
    height: implicitHeight

    Column {
        id: column

        width: parent.width
        spacing: Design.Metrics.space8

        Repeater {
            id: rows

            model: notices
            onItemAdded: root.rowsRevision += 1
            onItemRemoved: root.rowsRevision += 1

            delegate: Design.IronNotification {
                id: notificationDelegate
                required property var model
                required property int index
                readonly property bool fits: index < root.fittingCount
                readonly property alias dwelling: dwellTimer.running

                objectName: "notificationRow"
                width: column.width
                visible: fits
                priority: model.priority
                message: model.message
                detail: model.detail
                icon: model.icon
                count: model.repeats
                onCountChanged: {
                    if (dwelling)
                        dwellTimer.restart();
                }
                onDismissRequested: Design.Notifications.activate(model.noticeId)

                Timer {
                    id: dwellTimer

                    running: notificationDelegate.fits && !notificationDelegate.model.sticky
                    interval: Design.Motion.dwellFor(notificationDelegate.priority)
                    onTriggered: Design.Notifications.dismiss(notificationDelegate.model.noticeId)
                }

                opacity: 0
                Component.onCompleted: opacity = 1
                Behavior on opacity  {
                    NumberAnimation {
                        duration: Design.Motion.fast
                        easing.type: Design.Motion.standardEasing
                    }
                }
            }
        }
    }
}
