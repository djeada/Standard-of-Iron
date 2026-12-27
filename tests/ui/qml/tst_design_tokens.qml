import QtQuick 2.15
import QtTest 1.15
import StandardOfIron.Core 1.0 as Core
import StandardOfIron.Design 1.0

TestCase {
    id: testCase

    name: "DesignTokens"

    function init() {
        Core.UiPreferences.reset_to_defaults();
    }

    function cleanupTestCase() {
        Core.UiPreferences.reset_to_defaults();
    }

    function test_module_exposes_every_documented_singleton() {
        verify(Theme !== undefined, "Theme singleton missing");
        verify(Metrics !== undefined, "Metrics singleton missing");
        verify(Typography !== undefined, "Typography singleton missing");
        verify(Motion !== undefined, "Motion singleton missing");
        verify(Icons !== undefined, "Icons singleton missing");
        verify(A11y !== undefined, "A11y singleton missing");
        verify(FactionTheme !== undefined, "FactionTheme singleton missing");
        verify(Notifications !== undefined, "Notifications singleton missing");
    }

    function test_spacing_scale_is_monotonic() {
        verify(Metrics.space2 < Metrics.space4);
        verify(Metrics.space4 < Metrics.space8);
        verify(Metrics.space8 < Metrics.space12);
        verify(Metrics.space12 < Metrics.space16);
        verify(Metrics.space16 < Metrics.space24);
        verify(Metrics.space24 < Metrics.space32);
    }

    function test_type_scale_is_monotonic() {
        verify(Typography.caption < Typography.label);
        verify(Typography.label < Typography.body);
        verify(Typography.body < Typography.bodyLarge);
        verify(Typography.bodyLarge < Typography.subheading);
        verify(Typography.subheading < Typography.heading);
        verify(Typography.heading < Typography.title);
        verify(Typography.title < Typography.hero);
    }

    function test_glyph_scale_is_monotonic() {
        verify(Typography.glyphSmall < Typography.glyph);
        verify(Typography.glyph < Typography.glyphLarge);
    }

    function test_gameplay_type_never_falls_below_the_legibility_floor() {
        Core.UiPreferences.uiScale = Core.UiPreferences.minUiScale;
        verify(Typography.minimumSize >= 12, "the floor itself is under 12px");
        verify(Typography.caption >= Typography.minimumSize, "caption fell under the floor");
        verify(Typography.label >= Typography.minimumSize, "label fell under the floor");
        verify(Typography.body >= Typography.minimumSize, "body fell under the floor");
        compare(Typography.scaled(4), Typography.minimumSize);
    }

    function test_display_sizes_follow_the_scale_without_the_floor() {
        Core.UiPreferences.uiScale = 1.0;
        compare(Typography.display(54), 54);
        Core.UiPreferences.uiScale = 2.0;
        compare(Typography.display(54), 108);
    }

    function test_ui_scale_resizes_spacing_and_type() {
        var baseSpace = Metrics.space16;
        var baseBody = Typography.body;
        var baseControl = Metrics.controlHeight;
        Core.UiPreferences.uiScale = 1.5;
        compare(A11y.uiScale, 1.5);
        verify(Metrics.space16 > baseSpace, "spacing did not follow the UI scale");
        verify(Typography.body > baseBody, "type did not follow the UI scale");
        verify(Metrics.controlHeight > baseControl, "controls did not follow the UI scale");
    }

    function test_touch_targets_never_shrink_below_the_floor() {
        Core.UiPreferences.uiScale = Core.UiPreferences.minUiScale;
        verify(Metrics.minTouchTarget >= 32, "touch target fell under the 32px floor");
    }

    function test_ui_scale_is_clamped_to_the_supported_range() {
        Core.UiPreferences.uiScale = 99.0;
        compare(A11y.uiScale, Core.UiPreferences.maxUiScale);
        Core.UiPreferences.uiScale = 0.01;
        compare(A11y.uiScale, Core.UiPreferences.minUiScale);
    }

    function test_reduced_motion_collapses_every_duration() {
        verify(Motion.normal > 0, "durations should be non-zero by default");
        Core.UiPreferences.reducedMotion = true;
        compare(Motion.fast, 0);
        compare(Motion.normal, 0);
        compare(Motion.deliberate, 0);
        compare(Motion.cinematic, 0);
        verify(!Motion.allowAmbientLoops, "ambient loops must stop under reduced motion");
    }

    function test_reduced_motion_keeps_notification_dwell_times() {
        Core.UiPreferences.reducedMotion = true;
        verify(Motion.dwellFor("critical") > 0);
        verify(Motion.dwellFor("critical") > Motion.dwellFor("info"));
    }

    function test_high_contrast_changes_the_surface_palette() {
        var base = Theme.parchment.toString();
        Core.UiPreferences.highContrast = true;
        verify(Theme.highContrast, "Theme did not follow the high contrast preference");
        verify(Theme.parchment.toString() !== base, "high contrast reused the default background");
    }

    function luminance(c) {
        return [c.r, c.g, c.b].reduce((sum, v, i) => sum + [0.2126, 0.7152, 0.0722][i] * (v <= 0.03928 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4)), 0);
    }

    function contrast(a, b) {
        var la = luminance(a), lb = luminance(b);
        return (Math.max(la, lb) + 0.05) / (Math.min(la, lb) + 0.05);
    }

    function test_every_ink_is_readable_on_parchment_data() {
        return [{
                "tag": "plain"
            }, {
                "tag": "high contrast",
                "highContrast": true
            }, {
                "tag": "red and green alike",
                "vision": "deuteranopia"
            }, {
                "tag": "blue and yellow alike",
                "vision": "tritanopia"
            }];
    }

    // A page is a little darker than a slip where a painting of the night shows through it.
    readonly property color night_page: "#bbab8c"

    function test_every_ink_is_readable_on_parchment(data) {
        Core.UiPreferences.highContrast = data.highContrast === true;
        Core.UiPreferences.colorVisionMode = data.vision || "none";
        ["ink", "inkMuted", "rubric", "success", "danger", "warning"].forEach(name => {
                verify(contrast(Theme[name], Theme.parchment) >= 4.5, name + " on parchment: " + contrast(Theme[name], Theme.parchment).toFixed(2));
                verify(contrast(Theme[name], night_page) >= 4.5, name + " on a page by night: " + contrast(Theme[name], night_page).toFixed(2));
            });
        verify(contrast(Theme.inkFaint, night_page) >= 3, "what is not to be had can still be read");
        ["limewash", "ochre"].forEach(name => {
                verify(contrast(Theme[name], Theme.pigment) >= 4.5, name + " on the red brush: " + contrast(Theme[name], Theme.pigment).toFixed(2));
            });
        Core.UiPreferences.highContrast = false;
        Core.UiPreferences.colorVisionMode = "none";
    }

    function test_red_green_modes_repaint_status_colors() {
        var defaultSuccess = Theme.success.toString();
        var defaultDanger = Theme.danger.toString();
        Core.UiPreferences.colorVisionMode = "deuteranopia";
        verify(A11y.redGreenImpaired);
        verify(Theme.success.toString() !== defaultSuccess, "success stayed green for a red/green deficiency");
        verify(Theme.danger.toString() !== defaultDanger, "danger stayed red for a red/green deficiency");
        verify(Theme.success.toString() !== Theme.danger.toString(), "success and danger collapsed to one colour");
    }

    function test_unknown_color_vision_mode_is_rejected() {
        Core.UiPreferences.colorVisionMode = "not-a-mode";
        compare(A11y.colorVisionMode, "none");
    }

    function test_status_color_lookup_covers_the_semantic_names() {
        compare(Theme.statusColor("success").toString(), Theme.success.toString());
        compare(Theme.statusColor("danger").toString(), Theme.danger.toString());
        compare(Theme.statusColor("warning").toString(), Theme.warning.toString());
        compare(Theme.statusColor("selected").toString(), Theme.pigment.toString());
        compare(Theme.statusColor("something-new").toString(), Theme.rubric.toString());
    }
}
