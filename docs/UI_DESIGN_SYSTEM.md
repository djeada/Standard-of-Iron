# Iron and Ember

Standard of Iron uses a red military standard and an inscription in ivory
capitals to identify a screen. The same standard appears beside the title at
the start of the game, on the march into battle and at the final reckoning.
The landscape is part of the composition. Keep its skyline visible and let
the darker foreground carry the text.

## How a screen is built

The shared QML module lives in `ui/qml/design/`. Import it as
`StandardOfIron.Design`. Four layers connect the player's settings to the
screen.

1. `UiPreferences` saves interface scale, motion, contrast, colour vision,
   focus, team patterns and combat feedback preferences.
2. `Metrics`, `Typography`, `Theme`, `Motion` and `FactionTheme` turn those
   preferences into values shared across screens. The default palette and
   reading face live in `ui/theme.h`. The editor stylesheet uses them too.
3. Controls, surfaces, overlays and layouts implement appearance and behaviour.
   Reuse these pieces so keyboard, mouse and accessibility support travel with
   a control.
4. Each screen supplies its data and binds actions to the game. The simulation
   determines prices, progress, eligibility and results.

## The standard and the field

- `IronScreenBackdrop` places the panorama behind a charcoal gradient. During
  battle it shades the live field. High contrast gives the text an opaque
  ground. `IronScreenFrame` sets margins, leaving the space between columns
  open. Use alignment, spacing and a fine rule to group related information.
- `IronHeading` pairs the title with `IronStandard`, a vexillum bearing a
  winged spear. Lettering fits the space left by the exit button. A section
  inside the screen needs only a heading.
- `IronStroke` draws a solid stroke with a rough end for the primary action.
  A selected `IronRowFace` uses a stroke that fades under the text. The
  direction follows the reading order. Keyboard focus has its own outline.
- Keep rectangular controls square. Use `IronPlate` for a solid control or
  floating information over the field, `IronWell` for recessed content and
  `IronParchment` for tooltips and historical notes. Reserve contrasting
  edges for focus, team ownership and changes in state.
- The mission picker uses `MapPreview` with the selected battlefield and
  player colours. Preserve the map's proportions. Keep orders visible while
  the rest of the dispatch scrolls. A warning in the briefing marks a
  possible loss. The cross means the objective has already failed.
- The battle HUD leaves space for the field. With nothing selected the lower
  tray becomes a short selection hint. The convoy and watch displays show the
  next decision, while `IronKeyHint` and `IronHotkeyLabel` show the keys.

- A battle panel that changes now and then, and not all the time, sets `still` on
  its `IronPanel`. It is then painted once and shown as a picture until something in
  it changes, which costs a frame one draw instead of dozens. `IronStill` does the
  same for anything else.

## Controls explain themselves

A control that cannot be used right now is **blocked**, not disabled: it still
receives hover and focus, so its tooltip can say _why_ ("Not enough reserve: 7
/ 18 men", "Requires a siege engine in the selection"). A greyed-out control
that will not tell you why is treated as a bug.

`IronCommandTooltip` is the long form of that idea for the command grid: the
action, its hotkey, a summary, rule rows, current availability, and the refusal
in words. Selection and inspection panels follow a fixed order: who it is, its
health and current activity, what it is doing to whom, the commands available,
then the detail.

The commander's equipment panel (Tab while riding a commander,
`RpgEquipmentPanel`) is the RPG version of the same rule. It shows the weapons
in hand, the pack as a grid of cards with empty cells up to its capacity, and
the details of the selected weapon. Each card is drawn by `WeaponIcon` from the
same shape numbers as the 3D model, and a band along its foot shows its tier. Every stat
has a bar and a ▲ or ▼ against the weapon in hand. A weapon the commander
cannot wield is marked ⊘, and pressing EQUIP on it says why instead of doing
nothing. New finds carry a NEW badge until the panel has been opened. The
panel reads one `equipment` map from the commander view model, polled like the
rest of the HUD. Its models are replaced only when that map changes, so a poll
does not rebuild the cards or repaint their art.

## Notifications and hints

`Design.Notifications` is the one queue for everything the game wants to tell
you, in four priority bands: critical, urgent, info, ambient. Within a band,
first in is first out. Repeated messages on the same _channel_ (for example
"under attack" during a long siege) collapse into one card with a count, instead
of a stack of identical cards. Game code only publishes; `NotificationHost`
decides where cards sit and how they move.

Coaching hints live in one C++ registry (`UiHints`), which knows whether each
hint is enabled and whether it has been seen. The settings list is built from the
same registry, so a new hint appears in the settings automatically.

## Text

The game ships its own fonts, so text looks the same on every machine, in every
screenshot and in every promotional reel:

| Token                      | Face                  | For                                          |
| -------------------------- | --------------------- | -------------------------------------------- |
| `Typography.family`        | Alegreya Sans         | body text, settings, anything read at length |
| `Typography.displayFamily` | Alegreya              | serif headings, buttons, chosen titles       |
| `Typography.titleFamily`   | Standard Iron Display | titles, outcome headlines, large numbers     |

**Standard Iron Display has no lowercase letters.** It is a face of Roman
capitals and figures, so mixed-case text must never be set in it. Qt would
quietly fill the lowercase from another font, and a single word would be built
from two faces. Tests check the face with `QRawFont`, which sees one physical
font with no fallback, because `QFontMetrics` would hide exactly that failure.

The display face is generated from code in `tools/font/`, not drawn by hand in a
font editor. Every letter is built from three repeated forms: a wedge for the
flared Roman serifs, a cut at a consistent 35° chisel angle, and a point for
blade-like terminals, combined with boolean geometry. It covers the capitals of
every shipped language (German, Spanish, Portuguese, Turkish, Polish and
Russian), and carries a generated kerning table.

Alegreya and Alegreya Sans were drawn from calligraphic and lapidary hands
rather than for screens, which is why they suit this game. Their digits are
remapped to the tabular lining figures, so counters do not jitter as they
change. Both faces are OFL-licensed.

The game is translated into eight languages, including Arabic, which lays the
interface out right to left. Components must not assume that left comes first.

## HUD icons

Use `Design.IronHudIcon` for orders and counters. It draws a command-gold
silhouette in a 20-pixel square at the default interface scale. Buttons keep
their own hit areas. The top bar wraps its counters when it runs out of room.
Small inline costs use `Design.Metrics.iconCost`.

The PNGs in `assets/visuals/icons` are transparent 48 × 48 exports. The HUD
drawings come from `ui/icon_art.cpp`, and the unit and building silhouettes
come from `tools/icon_export/unit_marks.cpp`. To regenerate them, run

```sh
cmake --build build --target icon_export
build/bin/icon_export assets/visuals/icons
```

## The camera

The RTS camera has nine controls, and one file, `ui/qml/CameraGuide.qml`,
describes them for every help surface (the in-battle legend, the field manual's
Camera tab):

| Control      | How                                         |
| ------------ | ------------------------------------------- |
| Edge scroll  | push the cursor into a screen edge          |
| Keyboard pan | arrow keys or WASD; Shift for a double step |
| Drag pan     | hold the middle mouse button and drag       |
| Zoom         | mouse wheel, or PgUp / PgDown               |
| Rotate       | Q / E                                       |
| Tilt         | Ctrl+Up / Ctrl+Down                         |
| Minimap jump | click or drag the minimap                   |
| Follow       | the button in the top bar                   |
| Reset        | Home, or the Reset button                   |

Pan, rotate and tilt are different operations, kept apart in the code and in
the wording: pan moves the point you look at, rotate swings round it, tilt
raises or lowers the eye. Following a unit eases the look-at point and keeps the
viewing angle fixed. Reset framing is derived from the map's own authored view,
so a small map and a vast battlefield each reset to a sensible distance. The
look-at point is held inside the map, but the eye may go beyond it, so every
corner can be centred at any angle. Camera and mouse picking follow the actual
terrain surface.

Edge scrolling is computed in `ui/edge_scroll.cpp` and tested on its own: a
26-pixel band on every side, scaled with the interface. The cursor position is
polled rather than taken from hover events, which are unreliable at window
edges. Edge scrolling stops over the minimap, which is a camera control of
its own, so the two never fight. Two rules look alike but must stay separate: the full-width top and
bottom HUD panels stop _world hover_ (you cannot select a unit through the
command panel), but camera edge scrolling keeps working behind them, so every
screen edge remains useful.

## Accessibility

Every option has a default that reproduces the game as designed, so turning a
feature on never takes something away from someone else. The settings live in
`game/accessibility/`, a small library with no dependencies that the simulation
and renderer read and the interface writes.

**Controls.** Every gameplay command can be rebound to a key or mouse button,
with modifiers, and each command has two chords (arrows _and_ WASD). Commands
belong to a context (army view, commander, or global), and two commands conflict
only if their contexts overlap, so Space can jump as the commander and pause in
the army view. Within a context a key keeps one meaning: the commander's Space
always jumps, whatever is in front of him, and the prompt never gives it another
name. Exact modifier matches win, so Ctrl+S and S can do different
things. `InputBindings::catalog()` is the single list of bindable commands.

**Seeing teams without colour.** Team identity is carried twice: by palette and
by the pattern of the selection ring (solid, dashed, double, notched, dotted,
chevron). The colour-vision modes swap in palettes built to stay distinguishable
under protanopia, deuteranopia or tritanopia. Order states (active, queued,
unavailable, interrupted) are shown by icon, outline and colour together, never
by colour alone.

**Readability.** The interface scales from 75% to 200%. High contrast separates
panels and text further, and focus outlines can be kept visible at all times.

**Motion.** _Reduce motion_ turns off interface transitions and idle
animations. _Camera motion_ scales the movement the camera adds on its own when
following the commander (head bob, breathing, lean), never the movement you ask
for. _Screen effects_ scales full-screen overlays such as the damage vignette,
and at 0% removes them entirely. Damage numbers can be hidden, edge scrolling
switched off, and its speed and band width scaled from 25% to 200%.

## Reviewing the interface

- `ComponentGallery.qml` shows every component in every state, at every scale
  and contrast, for review without starting a match.
- QML tests in `tests/ui/qml/` run with `design_system_qml_tests`, alongside C++
  tests for preferences, input bindings, edge scrolling and glyph coverage.
- The Arena and the map editor are Qt Widgets tools, but they load the same
  bundled fonts and theme so they look like part of the same game.
