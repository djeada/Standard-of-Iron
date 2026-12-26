import QtQuick 2.15
import QtTest 1.15
import "../../../ui/qml"
import "../../../ui/qml/mod_labels.js" as ModLabels

TestCase {
    id: testCase

    name: "ModsPanel"
    when: windowShown
    width: 900
    height: 640
    visible: true

    function entry(id, enabled, error) {
        return {
            "id": id,
            "name": id,
            "version": "1.0",
            "active": false,
            "enabled": enabled,
            "description": "A test package",
            "dependencies": "",
            "error": error
        };
    }

    QtObject {
        id: fakeManager

        property var entries: []
        property string error: ""
        property string directory: "/mods"
        property bool has_active_mods: false
        property bool needs_restart: false
        property bool reloaded: false
        property bool reject: false

        function refresh(reload) {
            reloaded = reload;
        }

        function open_folder() {
            return false;
        }

        function set_enabled(id, enabled) {
            if (reject) {
                error = "Missing dependency";
                return;
            }
            entries = entries.map(function (row) {
                    return id === row.id ? testCase.entry(id, enabled, "") : row;
                });
            needs_restart = enabled;
        }

        function disable_all() {
            entries = [];
            error = "";
        }
    }

    ModsPanel {
        id: panel

        anchors.fill: parent
        visible: false
        labels: ModLabels.forLanguage("en")
        manager: fakeManager
    }

    SignalSpy {
        id: cancelSpy

        target: panel
        signalName: "cancelled"
    }

    function init() {
        fakeManager.entries = [];
        fakeManager.error = "";
        fakeManager.needs_restart = false;
        fakeManager.reject = false;
        fakeManager.reloaded = false;
        cancelSpy.clear();
    }

    function cleanup() {
        panel.visible = false;
    }

    function test_empty_and_refresh() {
        panel.visible = true;
        verify(!findChild(panel, "toggleMod").enabled);
        verify(findChild(panel, "emptyStateText").visible);
        compare(fakeManager.reloaded, false);
        findChild(panel, "refreshMods").clicked();
        compare(fakeManager.reloaded, true);
        findChild(panel, "openModsFolder").clicked();
        compare(findChild(panel, "modsError").text, panel.labels.folderError);
        keyClick(Qt.Key_Escape);
        compare(cancelSpy.count, 1);
    }

    function test_selection_stays_on_changed_package_until_restart() {
        fakeManager.entries = [entry("first", false, ""), entry("second", false, "")];
        panel.visible = true;
        var list = findChild(panel, "installedMods");
        list.currentIndex = 1;
        keyClick(Qt.Key_Return);
        compare(panel.selected.id, "second");
        compare(panel.selected.enabled, true);
        compare(panel.selected.active, false);
        verify(findChild(panel, "modsRestartNotice").visible);
        verify(!fakeManager.entries[0].enabled);
        findChild(panel, "toggleMod").clicked();
        compare(panel.selected.enabled, false);
        verify(!findChild(panel, "modsRestartNotice").visible);
    }

    function test_bad_packages_and_rejected_changes() {
        fakeManager.entries = [entry("broken", false, "Invalid manifest"), entry("dependent", false, "")];
        panel.visible = true;
        verify(!findChild(panel, "toggleMod").enabled);
        findChild(panel, "installedMods").currentIndex = 1;
        fakeManager.reject = true;
        panel.toggle_selected();
        compare(panel.selected.enabled, false);
        compare(findChild(panel, "modsError").text, "Missing dependency");
        verify(!findChild(panel, "modsRestartNotice").visible);
        findChild(panel, "disableAllMods").clicked();
        var dialog = findChild(panel, "modsResetDialog");
        verify(dialog.visible);
        compare(fakeManager.entries.length, 2);
        dialog.primaryActivated();
        dialog.close();
        compare(fakeManager.error, "");
    }

    function test_all_mod_labels_are_available() {
        var english = ModLabels.forLanguage("en");
        var languages = ["de", "es", "pt_br", "ar", "tr", "pl", "ru", "fr", "it"];
        for (var i = 0; i < languages.length; ++i) {
            var labels = ModLabels.forLanguage(languages[i]);
            verify(labels !== english);
            for (var key in english)
                verify(!!labels[key], languages[i] + " lacks " + key);
        }
    }
}
