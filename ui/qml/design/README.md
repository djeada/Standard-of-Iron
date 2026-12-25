# Iron and Ember design system

This directory is the shared visual and interaction foundation for Standard of
Iron game screens and tools.

- `Theme.qml` exposes semantic colors and a high-contrast variant. Its default
  values come from the C++ `Theme` singleton, which also generates the QWidget
  stylesheet used by Arena and the map/mission editor.
- `Metrics.qml`, `Typography.qml`, and `Motion.qml` centralize sizing, type, and
  timing. `Motion.reducedMotion` collapses nonessential transitions.
- `controls/`, `surfaces/`, `overlays/`, and `layouts/` contain reusable
  components. New screens should compose these components instead of declaring
  literal colors, radii, margins, or transition durations.
- Use `IronScreenBackdrop` for a panorama or a shaded view of the live field.
  `IronScreenFrame` sets the gutters. `IronScreenHeader` reserves room for
  actions beside the title. `IronHeading` draws the same winged standard
  (`IronStandard`) and fitted capitals on launch, menu and outcome screens.
- Place related content in open columns with shared baselines. Use
  `IronSectionHeading` and `IronRule` to separate groups. Keep the skyline
  clear and important text on the dark portion of the background.
- A primary `IronButton` uses a solid `IronStroke`. The same stroke fades
  across a selected `IronRowFace`. The palette adapts to accessibility
  preferences. Focus, completion and danger also have distinct markers.
- Use `IronPlate` for floating panels, `IronWell` for insets, and
  `IronParchment` with `Theme.ink` for historical notes and tooltips.
  Keep controls square and reserve outlines for meaningful states.
- `IronHotkeyLabel` displays a key. `IronKeyHint` pairs it with an action.
  `IronTextField`, `IronSearchField`, `IronTabBar`, `IronProgressBar` and
  `IronScrollBar` supply the common input and feedback controls.
- `ComponentGallery.qml` displays representative normal, focused, destructive,
  disabled, progress, objective, resource, and notification states.
- The battle screen has its own parts: stones and miniatures, described in
  `docs/UI_DESIGN_SYSTEM.md` under "The low wall".

The game shell is atmospheric and spacious. The tool shell and generated
QWidget stylesheet use the same language at a denser, utilitarian scale.
