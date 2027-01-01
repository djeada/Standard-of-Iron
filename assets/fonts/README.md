# Bundled typography

Every face the game and its tools draw with ships here. Nothing reads a font
by family name off the host machine.

That rule exists because the reels are the most-seen thing this project
produces, and they used to be lettered by whatever fontconfig turned up:
`scripts/promo-edit.py` walked an eight-deep list of `/usr/share/fonts` paths
and took the first hit, so the same promo spec cut on a build box, a laptop and
CI could publish three differently-lettered videos from identical inputs, with
nothing in the output saying which face it got.

## What is here

| File | Role |
| --- | --- |
| `EBGaramond12-Bold.ttf` | The text and fallback face. Covers lowercase, accents and everything the display face has no glyph for. OFL-1.1, Georg Duffner. |
| `AlegreyaSans-{Regular,Medium,Bold,Italic}.ttf` | The interface's text face (`Typography.family`): menus, HUD, settings, tooltips. OFL-1.1, Juan Pablo del Peral / Huerta Tipográfica. |
| `Alegreya-{Regular,Bold}.ttf` | The interface's serif (`Typography.displayFamily`): headings, buttons, chosen titles. Static instances cut from the variable font. OFL-1.1, Juan Pablo del Peral / Huerta Tipográfica. |
| `NotoNaskhArabic-{Regular,Bold}.ttf` | Arabic for all three families above and below, which have no Arabic letters of their own. `register_bundled()` names it as their substitute. OFL-1.1, Google. |
| `StandardIronDisplay-Bold.ttf` | The brand face: titles, headings, outcome screens, big numbers, reel captions. **Caps, digits, punctuation, Latin-1 accented capitals, the Turkish `Ğ İ Ş`, the Polish `Ą Ć Ę Ł Ń Ś Ź Ż` and the Russian `А–Я` only — no lowercase.** Generated; see below. |

`OFL-EBGaramond.txt`, `OFL-Alegreya.txt` and `OFL-NotoNaskhArabic.txt` are the
licenses the bundled EB Garamond, Alegreya and Noto faces are redistributed under;
they have to travel with the files.

The display face uses its own chisel-cut stops for the raised dot between names,
curly apostrophes and quotation marks. A nonbreaking space has the width of a
space and the minus sign shares the en dash.

In all six Alegreya files the digits are mapped to the tabular lining figures
(the `.tf` glyphs the fonts already contain) rather than the default old-style
ones, so a counter in the HUD keeps its width and baseline as it changes. The
remapping only edits the `cmap`; no outline was redrawn.

## How each consumer reaches them

Three paths, and all three must keep working:

- **QML** loads from qrc through `FontLoader` in `ui/qml/design/Typography.qml`,
  which is why the files are listed in `assets.qrc`. `Typography.titleFamily`
  is the display face; `family` and `displayFamily` are Alegreya Sans and
  Alegreya, and symbols neither has (⚔ ⚑ ⛏) fall back per glyph.
- **The widget tools** (arena, map editor) register from disk in
  `Ui::BrandFonts::register_bundled()`, called from `UiShell::apply()`. It
  resolves through `Utils::Resources::resolve_resource_path`, so it finds the
  staged `build/bin/assets/fonts` copy before the qrc one.
- **The reel cutter** `scripts/promo-edit.py` resolves repo-relative and fails
  loudly rather than falling back to a system font.

`tests/ui/brand_fonts_test.cpp` and the title-face cases in
`tests/ui/qml/tst_glyph_coverage.qml` fail if any of that stops resolving. A
silent fallback is readable enough that nobody notices by eye, which is exactly
why it is asserted.

## The display face is generated, not drawn in an editor

`StandardIronDisplay-Bold.ttf` is compiled from the geometry in `tools/font/`:

```
python3 tools/font/build_standard_iron.py     # rebuild the .ttf
python3 tools/font/proof.py proof.png         # look at it
```

Fix letters in `tools/font/glyph_shapes.py` (Latin), `glyph_composites.py`
(accents, and the accented capitals built from them) or `glyph_cyrillic.py`
(the Russian capitals) and rebuild. Eleven Cyrillic capitals -- `А В Е К М Н О
Р С Т Х` -- carry no outline of their own: `ALIASES` in `glyph_cyrillic.py`
points their code points at the Latin glyph, so fixing `O` fixes `О` too and
the pair cannot drift apart. Editing the binary in
a font editor loses the change the next time anyone regenerates.

It has **no lowercase**, and Qt falls back per glyph, so binding
`Typography.titleFamily` to mixed-case text renders half a word in one face and
half in another. Bind it only to digits, or alongside
`font.capitalization: Font.AllUppercase`. `tests/ui/brand_fonts_test.cpp`
asserts the caps-only range so the constraint is discoverable rather than
folklore.

## Adding a face

Drop the file here, add it to `assets.qrc`, and give it a row above. CMake
globs `assets/` so the staged copy follows on the next build. If it should
become the title face, add its family to `k_title_preference` in
`ui/brand_fonts.cpp` -- the list is walked in order and the first registered
family wins, so a new face takes over with no other code change.
