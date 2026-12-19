# Five seconds of gameplay

These recipes reuse the Arena camera and group exports, the trailer's original
mission action tracks and the game's own replay verifier. The documentary edit
can use the same masters. No second renderer or overlay simulation is involved.

| Hook       | What to watch for at normal speed                                                                                             | Source time |
| ---------- | ----------------------------------------------------------------------------------------------------------------------------- | ----------- |
| bridge     | Four spear units hold the approach as two columns of seven units in total advance. The archers and reserve are still in play. | 10–15 s     |
| commander  | The river mission selects the commander, enters direct control and moves forward.                                             | 12–17 s     |
| elephants  | The Zama elephant screen receives an attack-move order. Check that the charge is readable from the portrait lens.             | 6–11 s      |
| settlement | The builder places a home and a second builder starts a farm. The take ends before the speed change.                          | 0–5 s       |
| sepulcher  | The troops approach the barrows and trigger an awakening. Check what is actually visible before naming a wave.                | 1.5–6.5 s   |

The bridge caption describes the task. The local spear line is outnumbered,
but the totals of the two armies differ from those of the units on the deck.
Keep the charge and defense captions neutral about who wins.

## Capture

Use a clean checkout with its matching assets, a working OpenGL display,
FFmpeg with drawtext, ffprobe and Python 3.11 or newer. From the repository root
run the checks, then build the tools.

```sh
python3 scripts/gameplay_hooks.py --check
cmake --build build --target arena_app standard_of_iron
python3 scripts/gameplay_hooks.py --hook bridge --overlay clean --out artifacts/proof
python3 scripts/gameplay_hooks.py --out artifacts/hooks
```

Omit both filters to produce five hooks with **clean** and **gameplay**
overlays. Each directory contains **wide.mp4** at 1920 × 1080 and
**vertical.mp4** at 1080 × 1920. Use a fresh output directory for another
take. All cuts are silent, five seconds at 60 fps with no speed adjustment.
The original HUD stays in the source footage for the gameplay variant.
The clean take suppresses the HUD. Both use the same caption treatment from
`scripts/promo-edit.py`, including font fitting, first-frame, flash and motion
checks. Review the first, middle and last second on a phone to confirm the
caption clears the HUD and that the subject stays in frame.

- **Arena** renders both lenses in the same pass. Keep the shot manifest,
  camera matrices, terrain and source clips. The scenario and seed are in
  the generated spec.
- **Missions** run the original player actions and camera moves through
  `scripts/film-game.sh` at each native size. The game records commands and
  the view sidecar, then verifies the replay before editing. A nonzero exit,
  an empty command stream or missing matching digests stops the run. Review
  the original `game.log` and `replay.log` if it stops. Replay verification
  checks world state. The live HUD and cinematic framing are visual checks.

For reproducibility archive the whole take directory with the corresponding
build and assets. `source.json` records the revision and binary SHA-256.
Keep the mission at the same absolute path for replay, since the game stores
the launch path in the replay header. To recheck a mission use the original
binary and the path to its `match.soireplay`.

```sh
build/bin/standard_of_iron --replay "$TAKE/match.soireplay" --replay-verify
```

## Experiment log

Copy [experiments.csv](experiments.csv) for each test. Keep platform, audience,
timing and cut fixed when comparing HUD treatments. Record observed counts
and a measurement window. Divide 3 s and 5 s viewers by starts, and link
clicks by impressions for CTR. Mark unavailable results as missing. Use
campaign attribution for Steam visits, wishlists and demo starts. A clean
export alone says nothing about engagement.
