# Iron and Ember

Select a mixed group of troops and hover over an order. Its stone can tell
you how many units are already carrying it out, why the rest cannot take it
or what the next click will do. Keyboard focus opens the same explanation.

That interaction is a good starting point for the interface. The simulation
decides which orders are legal. A view model publishes the result, and a
shared QML control turns it into text, a visual state and an accessible
description. The same division of work applies to prices, production progress
and the weapons in a commander's pack.

## How a screen is built

Import the [shared QML module](../ui/qml/design/README.md) with
`import StandardOfIron.Design 1.0 as Design`. A screen supplies data and
handles requests. The module supplies controls, surfaces, layouts and overlays.

To trace a setting, try changing the interface scale.
[UiPreferences](../ui/preferences.cpp) saves the value and signals the change.
[A11y](../ui/qml/design/A11y.qml) exposes it to QML, and
[Metrics](../ui/qml/design/Metrics.qml) converts it to dimensions. At 150%
scale, `Design.Metrics.iconMedium` grows from 20 to 30 pixels. A control that
binds to that property resizes automatically. Applying another scale factor
in the screen would enlarge it twice.

Use `Typography` for text, `Motion` for transitions, and `Theme` and
`FactionTheme` for colours. The default palette and reading face come from
[ui/theme.h](../ui/theme.h), which also supplies the Qt Widgets stylesheet
for the Arena and the editor.

## The page on the wall

A page of the menus is written on a limewashed wall, as notices were in the towns of
the time. `IronScreenFrame` stands the wall on the foot of the screen, and
`IronScreenBackdrop` shows the painting beside and above it, bright and without a veil.
Over a battle in progress the backdrop is the paused field at dusk instead.

There is one ink. Whatever is written on limewash or parchment is written in
`Theme.ink`, a heading in `Theme.rubric`, and only words over the open field are limewash
with a dark edge. A test holds every ink to a contrast of 4.5 to 1 in all vision modes.

- **A choice is a word on a thin line.** The first choice of a page is painted over with
  a solid `IronStroke` of the red brush, and there is only one such stroke at a time.
- **A picked row is a fading stroke** (`IronRowFace`). The words on it stay in ink.
- **A place to write or to pick from is a line** (`IronWell` with `ruled: true`), and a
  warning is a sentence on a red line. Nothing is boxed in. Only a picture that has not
  arrived yet keeps a faint wash of ink.
- **A dialog, a menu or a tooltip is a slip of parchment** (`IronSlip`), and so is
  everything told to the player in battle (`IronPanel`).
- **The commander's weapons hang on the same wall.** An empty place is a nail, and the
  colour of the line under a weapon is its grade.

`IronScreenHeader` reserves space for actions so that the title in `IronHeading` fits
beside them. Use a single `IronStandard` for the screen, then align sections with shared
baselines, spacing and an occasional `IronRule`. Keep corners square and give keyboard
focus a distinct outline.

In the mission picker, keep the proportions of the battlefield in
`MapPreview` and leave orders visible as the briefing scrolls. A warning
marks a possible loss. A cross marks an objective that has already failed.
Use `IronHotkeyLabel` to show a key and `IronKeyHint` to pair it with an action.

For a HUD panel whose contents rarely change, set `IronPanel.still` to
`true`. [IronStill](../ui/qml/design/surfaces/IronStill.qml) renders its
children into a Qt Quick layer that can be reused across frames. A panel
with a constantly animated child would have to redraw the layer every frame.

## The low wall

In battle there are no panels. A low wall of plastered stones stands at the foot of
the screen, and little men, houses and goods stand on it: photographs of the game's
own models. It is only as long as what it has to carry, and the field beside it stays
open to the eye and to the mouse.

- **One stone carries one thing.** Its name is painted on the face, a short second line
  gives the key, the number or the price, and the thing itself is what you click. An
  order is a man doing it. Goods are a heap of what is in store.
- **What is offered lies in rows of one size.** Orders, recruits and buildings each stand
  in the niche of a tile, every one in the same room, however large the real thing is.
  Nothing is left out or put on a second page: a crew sees all it can build at once.
- **The thing is the gauge.** A squad that lost men shows empty rings in its ranks. A
  figure loses its paint as it is wounded and is painted from the feet up as a skill
  comes back or a recruit is trained. A shield breaks, jugs of stamina are emptied, and
  a commander's life is a row of battlements. There are no bars.
- **One great foe at a time has a tablet.** His name is cut into a stone at the top of
  the screen, and under it his life is a band of red paint that flakes off with every
  blow. `FoeTablet` shows the champion, the dragon and the barracks under attack alike.
  Never add a second bar for anybody's life.
- **Painted means ready, bare plaster means not yet.** A red ring lies round what is
  chosen. Red letters mean that something runs short.
- **What you command is on stone, what is told to you is on parchment.** Tooltips, tasks
  and messages are slips of parchment. A few words over the open field, such as a
  refused order, are painted in limewash with a dark edge (`Lime`) and have no box.
- **The wall is built by whoever you lead.** Roman stones are warm with red letters,
  Carthaginian ones pale with a purple band. The Iron Sepulcher brings gravestones.

`WallStyle` holds the measures, inks and picture paths. `WallStone` is one stone,
`SquadStone` one with ranks on it and `WallTile` one that is laid in rows, with a niche, a
key and a price. `Miniature` fits a picture into its room by what is painted on it, not by
the size of the file. `HUDBottom` lays the stones for the army view,
`CommanderWall` for the commander's own view and `HUDBottomSpectator` for somebody who
watches. All three put the map on `MapStone` or, for the commander, in the corner.
`OrderBook`, `OfferBook`, `StateBook` and `TroopReport` know what can be ordered, what
can be made, how the match stands and what there is to read about troops. They draw
nothing, so they are tested without a screen.

Short names on the wall and over the field share a pair of small spear points
(`Inscription`). On stone the points use only the room left by the name.
They disappear when the words wrap or run out of room. Keep compact unit
marks plain so the detailed standards and commanders stand out.

A crowded wall folds in steps. First the men stand closer, then squads of one kind share
a stone. After that the tiles are laid in more rows, then the stores go, and at last the
stones get smaller. What a step saves is asked of the step and never of the wall as it
stands, or it would swing between two lengths. The stones keep their place and width
while numbers change, so a click always lands on what was aimed at. Every order has a
place of its own in the grid. Where the selection has no use for one that others stand
on, the tile is bare.

The pictures are taken by `tools/miniatures` from `figures.json`, each once painted and
once as bare plaster. Whatever a crew can build needs one of its own; a picture borrowed
from another building tells the player something false. After a change to a model or a pose, take them again:

```sh
cmake --build build --target miniatures
build/bin/miniatures --help
python3 tools/miniatures/paint_stones.py assets/ui/wall
python3 tools/miniatures/paint_tablet.py assets/ui/wall
```

## Controls explain themselves

[OrderBook](../ui/qml/OrderBook.qml) knows every order and
[OfferBook](../ui/qml/OfferBook.qml) everything that can be made or traded.
Three cases are useful to test when adding an entry.

- For an available order, supply a label, the current hotkey and a short
  `hint`. The first two are painted on its stone, and the hint opens the
  tooltip.
- For a partial selection, supply the units that act and those that could.
  With three of eight acting, the tooltip reads “3 of 8”. At zero or eight the
  count disappears.
- For a temporarily unavailable order, leave the stone in bare plaster and
  give the reason. It stays enabled so that it can receive hover, and the
  tooltip says what is missing.

[IronCommandTooltip](../ui/qml/design/controls/IronCommandTooltip.qml)
shows the summary and rule details, then the current status or warning. The
[order tests](../tests/ui/qml/tst_order_book.qml) and
[offer tests](../tests/ui/qml/tst_offer_book.qml) cover these cases.

### When a request takes time

Open the commander's equipment panel with Tab. Select a weapon and press
Enter. In [RpgEquipmentPanel.qml](../ui/qml/RpgEquipmentPanel.qml),
`try_equip()` remembers which item to check and emits `equipRequested` with
its key. The panel waits for the next status that shows that weapon in hand
before reporting success. This matters because the simulation can decline
the request.

The HUD polls for status every 100 ms. Each poll produces a fresh object,
even when the inventory hasn't changed. The panel therefore compares the hand
slots and the pack by their contents and replaces only the model that
changed. That keeps the card under the pointer stable while the player
compares stats. The same panel reads skill progress and merchant offers from
`equipment.progress` and `equipment.market`.

## Notifications and hints

[Design.Notifications](../ui/qml/design/Notifications.qml) orders messages by
priority, then arrival time. The priorities are `critical`, `urgent`, `info`
and `ambient`, highest first.

Give repeated reports of the same event a shared `channel`. For example,
another warning about a building under attack updates the existing message,
increments its count and keeps the higher priority. Use a different channel
for a second building if both alerts should stay visible.
[NotificationHost](../ui/qml/design/overlays/NotificationHost.qml) shows up
to three entries by default, subject to the space available.

Coaching tips have a longer lifetime. Register them in
[UiHints](../ui/hints.h), which tracks whether a hint is enabled and whether
the player has seen it. The settings screen reads the same registry.

## Text

[Typography](../ui/qml/design/Typography.qml) offers three font families.
Use `family` (Alegreya Sans) for body text and settings, `displayFamily`
(Alegreya) for serif headings and buttons, and `titleFamily` (Standard Iron
Display) for capitals and figures. The Alegreya faces use tabular lining
digits so changing a counter leaves the neighbouring labels in place.

Standard Iron Display has no lowercase letters. Mixed case makes Qt borrow
glyphs from another face, sometimes in the middle of a word. The
[font tests](../tests/ui/brand_fonts_test.cpp) inspect the physical font
with `QRawFont` and check how QML uses `titleFamily`. Ordinary text
measurement can hide the fallback.

The generator in `tools/font/` builds the Roman capitals from wedge serifs,
35° chisel cuts and pointed terminals. It also generates kerning pairs and
covers accented and Cyrillic capitals. Check translated labels in the space
available, including Arabic layouts where the reading direction reverses.

## Small icons

[IronHudIcon](../ui/qml/design/controls/IronHudIcon.qml) draws an accent
silhouette in a 20-pixel square at the default scale, on small buttons and
beside the numbers of a guide. Keep the button's hit area independent of the
icon. Use `Design.Metrics.iconCost` for small inline costs.

The [icon exporter](../tools/icon_export/main.cpp) combines HUD art from
`ui/icon_art.cpp` with unit and building silhouettes from
`tools/icon_export/unit_marks.cpp`. To regenerate the transparent 48 × 48
PNGs, run these commands from the repository root with a configured build.

```sh
cmake --build build --target icon_export
build/bin/icon_export assets/visuals/icons
```

## The camera

[CameraGuide.qml](../ui/qml/CameraGuide.qml) supplies the in-battle legend
and the field manual. It looks up the player's current bindings. These are
the defaults for the army view.

| Action           | Control                                          |
| ---------------- | ------------------------------------------------ |
| Edge scroll      | Move the cursor to a screen edge                 |
| Pan              | Arrow keys or WASD, with Shift for a double step |
| Drag pan         | Shift + middle-drag                              |
| Zoom             | Mouse wheel or Page Up and Page Down             |
| Rotate           | Middle-drag left or right, or Q and E            |
| Tilt             | Middle-drag up or down, or Ctrl + Up / Down      |
| Minimap jump     | Left-click or drag on the minimap                |
| Follow selection | More, then Follow, on the wall                   |
| Reset            | Home, or More, then To the camp                  |

Panning moves the point the camera looks at. Rotation orbits that point and
tilt raises or lowers the eye. Follow eases the target towards a unit while
keeping the viewing angle fixed. Reset restores the map's opening framing.
The target stays inside the map, but the eye can move beyond its edges so
the player can centre a corner of the battlefield.

[Edge scrolling](../ui/edge_scroll.cpp) uses the cursor position and a band
that starts at 26 pixels on each side. Its width scales with both interface
scale and sensitivity, with a 10-pixel minimum. Speed rises towards the edge.
At a corner the combined speed is capped to avoid a diagonal boost.

World hover and camera movement need separate hit tests. Over the wall the
player can still scroll at the bottom edge without targeting a unit behind a
stone. Over the minimap, edge scrolling pauses so a click
can move the camera or a right-click can send the selection.

## Accessibility

[InputBindings](../ui/input_bindings.cpp) gives each bindable command a
primary and an alternate chord. Conflicts depend on context. Space pauses
the army view and jumps in commander mode. Exact modifier matches take
precedence, so Ctrl + Up tilts the camera while Up alone pans.

Team palettes for protanopia, deuteranopia and tritanopia work alongside
selection ring patterns such as dashes, double lines and chevrons. Keep an
icon or outline for each order state so that colour is only one of the cues.

The interface scales from 75% to 200%. Players can increase contrast, keep
focus outlines visible, hide damage numbers and turn off edge scrolling or
set its sensitivity from 25% to 200%. The [settings](../app/core/user_settings.h)
define the ranges.

Reduce motion shortens or removes interface transitions. Camera motion
controls effects such as head bob and breathing independently of the player's
own movement. The screen effects setting scales full-screen overlays such as
the damage vignette. At zero intensity those overlays disappear.

## Reviewing the interface

Use the [component gallery](../ui/qml/design/ComponentGallery.qml) to check
representative states without launching a match. Try a narrow window, large
text and keyboard-only navigation. For a blocked command, verify that Tab
reaches it and the tooltip explains how to make it available.

With tests enabled and Qt Quick Test installed, run the
[QML suite](../tests/suites/design_system_qml_tests.cmake) offscreen from
the repository root.

```sh
cmake --build build --target design_system_qml_tests
ctest --test-dir build -R '^design_system_qml$' --output-on-failure
```

The [test guide](../tests/README.md) also covers the C++ tests for
preferences, bindings, scrolling and font coverage.
