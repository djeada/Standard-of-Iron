# The Interface: Iron and Ember

The interface of Standard of Iron is called _Iron and Ember_: dark iron panels,
warm bronze and ember accents, Roman capitals for titles, and nation colours
that change the skin of a control without changing how it works. This document
covers how the interface is built, how text is set, how the camera is driven,
and what the game does for players who need something different.

## One module, four layers

Every screen, from the main menu to the battle HUD, is built from one QML
module, `StandardOfIron.Design` (`ui/qml/design/`). It is organised in layers,
and each leans only on the one below:

1. **Preferences.** `UiPreferences` is a C++ object holding everything the
   player chose: interface scale, reduced motion, high contrast, colour-vision
   mode, focus visibility, team patterns, damage numbers. It is saved with the
   settings.
2. **Tokens.** Singletons turn those preferences into concrete values: `Metrics`
   for spacing, sizes and touch targets, `Typography` for the type scale and
   faces, `Theme` for semantic colour (surface, emphasis, warning, danger,
   success, disabled), `Motion` for durations and easing, `FactionTheme` for
   each nation's accent, emblem and motto.
3. **Components.** Controls, surfaces, overlays and layouts (`IronButton`,
   `IronCommandTooltip`, cards, panels) read the tokens and define behaviour.
4. **Screens.** The HUD, menus, mission screens, settings and save/load panels
   put components around live view-model data.

A screen never restates a radius, a colour or a font size; it asks a token. When
the player raises the interface scale to 150% or turns on high contrast, the
whole game follows, because nothing has its own copy.

The interface shows game state and never owns it. A resource counter reads the
stockpile; it does not compute harvesting. A recruit button shows the price and
the reason it is refused; it does not decide affordability. That is why a
tooltip can never disagree with what actually happens.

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
same shape numbers as the 3D model, and its border shows its tier. Every stat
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
| `Typography.family`        | Noto Sans             | body text, settings, anything read at length |
| `Typography.displayFamily` | Noto Serif            | serif headings and symbols (⚔ ⚑ ⚒ ♛ ⛏)       |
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
Russian), and carries a generated kerning table. The bundled Noto faces are
OFL-licensed.

The game is translated into eight languages, including Arabic, which lays the
interface out right to left. Components must not assume that left comes first.

## The camera

The RTS camera has nine controls, and one file, `ui/qml/CameraGuide.qml`,
describes them for every help surface (the in-battle legend, the field manual's
Camera tab):

| Control      | How                                         |
| ------------ | ------------------------------------------- |
| Edge scroll  | push the cursor into a screen edge          |
| Keyboard pan | arrow keys or WASD; Shift for a double step |
| Drag pan     | hold the right mouse button and drag        |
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
only if their contexts overlap, so Space can dodge as the commander and pause in
the army view. Exact modifier matches win, so Ctrl+S and S can do different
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
