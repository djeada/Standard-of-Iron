# Map editor ownership

The executable starts the window. The desktop editor and the offscreen widget
tests link the same `map_editor_widgets` library. The command-line tool can
read and edit documents without linking Qt Widgets.

```mermaid
flowchart TD
    app["map_editor"] --> widgets["map_editor_widgets"]
    tests["tools_tests"] --> widgets
    widgets --> core["map_editor_core"]
    cli["map_cli"] --> core
    core --> game["game_sim and soi_strategic"]
    core --> qt["Qt Core and Gui"]
    widgets --> shell["Qt Widgets and ui_shell"]
```

## Battlefield and mission

- `editor_window.cpp` composes the window, viewport and inspector. It owns
  document lifetimes and routes undo and redo to the active workspace.
- `editor_actions.cpp` registers menus, shortcuts and palette commands.
  `editor_workspaces.cpp` handles transitions, linked campaign sites and the
  workspace bar. Campaign context and JSON render on demand in Details.
- `editor_files.cpp` owns the open, save, linked map and close flows.
  `document_files.cpp` performs document type detection and path resolution
  without dialogs. A relative mission link prefers an existing repository
  asset, then a file beside the mission. An absolute file path stays absolute.
- `environment_panel.cpp` binds lighting and weather controls to `MapData`.
  Document refreshes block outgoing control signals.
- Add a static battlefield rule to `battlefield_problems.cpp`. The Problems
  dock, road checks and placement audit live in `editor_problems.cpp`.
  `editor_objects.cpp` connects the Objects dock to the canvas. Its search
  rows and problem references are valid until the map changes.
- For a saved mission, validation and game or Arena launches live in
  `editor_launch.cpp`. For an unsaved playtest, `editor_playtest.cpp` builds
  a request and `playtest_launcher.cpp` manages snapshots and processes.

## Campaign

`campaign_workspace.cpp` owns `WorldDocument`, the canvas and connections
between them. Keep world edits and undo history in `world_document.cpp`.
Each dock builds its controls alongside the code that updates them.

- `campaign_explorer.cpp` handles the outline, layers and graph queries.
  The outline stores a lookup by entity ID for canvas selections.
- `campaign_properties.cpp` owns forms and the inspector dock.
  `campaign_inspector.cpp` generates rich text from a read-only document.
  Shared controls and links live in `campaign_ui.cpp`.
- `campaign_timeline.cpp` owns the chronology strip and event detail.
  `campaign_problems.cpp` presents validation findings.
- `campaign_actions.cpp` owns toolbar tools, context actions and requests
  to open or generate a battlefield.

## Verify

Run from the repository root with a test-enabled build.

```sh
cmake --build build --target map_editor tools_tests
build/bin/tools_tests --gtest_filter='EditorFiles.*:EditorWorkspace.*:ObjectIndex.*:WorldDocument.*'
cmake --build build --target map_editor_objects_benchmark
QT_QPA_PLATFORM=offscreen build/bin/map_editor_objects_benchmark
```

The optional benchmark times 100 search edits against 8,000 props, excluding
painting and map validation. Compare runs using the same Qt version, compiler
flags and hardware. The total match count checks the workload. The last column
counts calls to a substitute audit source after choosing **With problems** and
changing the search five times. It should stay at one until a document edit.
