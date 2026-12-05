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
- A full-window screen or dialog is built from four pieces and draws none of
  them itself: `IronScreenBackdrop` (the dimmed camp, or a scrim while a battle
  runs underneath), `IronScreenFrame` (the engraved panel and its margin),
  `IronScreenHeader` (eyebrow, title, subtitle, and the way out on the right)
  and `IronSectionHeading` for each block inside. `IronEmptyState` says what an
  empty list is waiting for; `IronNavRow` is an entry of a side rail.
- Anything picked from a list takes its fill and edge from `Theme.rowColor()`
  and `Theme.rowEdge()`: iron at rest, lifted on hover, leather with a brass
  edge when chosen. Red is the primary action, green is a finished one; neither
  marks a selection.
- `ComponentGallery.qml` displays representative normal, focused, destructive,
  disabled, progress, objective, resource, and notification states.

The game shell is atmospheric and spacious. The tool shell and generated
QWidget stylesheet use the same language at a denser, utilitarian scale.
