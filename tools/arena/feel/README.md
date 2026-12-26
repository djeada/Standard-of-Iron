# Commander feel playback routes

## Commander proving ground

`course.mission.json` opens a playable 128 × 128 battlefield in the game. The
first spawn is Scipio with his stock sword and shield. Hannibal guards the duel
lane, three swordsman squads guard the pressure lane and a stationary archer
covers their approach. Four friendly cohorts hold the formation lane. The river
has a 0.45 m ford, a dry bridge and an uncrossable section. Trees, rocks, a cart
and a weapon rack are authored props. The wall network builds its own stairs.

### Capture and compare

Build `standard_of_iron` under `build/`. Run from the repository root with a
working display, Python 3.11+ and FFmpeg. Use a fresh directory per build and
record your actual hardware in place of the bracketed fields.

```sh
python3 scripts/commander_course.py artifacts/rpg-feel/baseline \
  --hardware '[CPU], [GPU], [driver version], [display Hz]'
python3 scripts/commander_course.py artifacts/rpg-feel/candidate \
  --hardware '[CPU], [GPU], [driver version], [display Hz]'
```

Use repeated `--route` options for a subset, for example `--route bridge --route
ford`. The runner invokes `scripts/film-game.sh` sequentially. Every take starts
a new match with the same mission, terrain and actors. Only the player start and
camera centre change. Reuse the same graphics settings, input files, map and
hardware for comparisons. The script pins the medium preset, English HUD, 1×
speed, 1280 × 720, 60 fps, biome seed 4471 and expected match seed
`5eed5eed5eed5eed`. AI, damage, input refusals and hit stop stay active.

| Take      | Grid start | Watch at ordinary speed                                                                                                                |
| --------- | ---------- | -------------------------------------------------------------------------------------------------------------------------------------- |
| gate      | 30, 15     | Start, stop and reverse, strafe both ways, sprint, jump at 5.2 s, land, pass the narrow opening at z=36 and cross three rough patches. |
| stairs    | 26, 30     | Walk up the friendly stair to the 2 m wall deck, then back down. Watch the feet and camera at both ends.                               |
| ford      | 52, 50     | Enter shallow water, slow down, leave the water and regain speed.                                                                      |
| bridge    | 84, 50     | Take the approach, deck and far ramp without wading. Climb past the crest at z=90.                                                     |
| deep      | 68, 55     | Meet the riverbank between crossings and reverse onto land.                                                                            |
| bank      | 110, 71    | Push into the steep face, stop, then back away.                                                                                        |
| formation | 50, 18     | Move between friendly ranks and reverse. Watch separation pushes.                                                                      |
| target    | 114, 44    | Approach the stationary enemy wall, try light and heavy strikes, then retreat.                                                         |
| duel      | 106, 25    | Lock on to Hannibal, circle, strike, guard and dodge.                                                                                  |
| pressure  | 74, 17     | Take the opening blow unguarded. Raise guard at 3 s, counter, retreat and roll under archer fire.                                      |

`run.json` stores the revision, build hash, machine, operating system, worktree
status and commands. Archive it with `worktree.patch`, any untracked source
files, and each take's mission, map and input. Compare `review.mp4` at 1× with
`review.frames/commander.jsonl`, `film.json`, `game.log` and `observed.json`.
Add `--keep-frames` to retain PNGs. The optional `--film-commander-trace` flag
writes one record per saved film frame with its index, film time, match tick,
mode, seed and, during control, Arena's input, motor, camera and combat fields.
Wall elevation is separate from ground height. Compare by tick and commander
sequence because hit stop can repeat a tick. The runner rejects missing ticks,
unexpected starts and incomplete checkpoints. Lower capture rates can skip ticks.

### Real-time review

Run `python3 scripts/commander_course.py artifacts/rpg-feel/play --prepare-only`
for isolated starts without filming. For example, launch the wall lane with

```sh
build/bin/standard_of_iron \
  --mission-file artifacts/rpg-feel/play/stairs/course.mission.json \
  --skip-briefing --graphics-preset medium --game-speed 1
```

Record an ordinary-speed screen capture and the actual display settings. Repeat
each direction by hand, varying the timing of turns and attacks.

- [ ] Select Scipio and press Return. Start, stop and reverse on level ground.
      Strafe into the corner at (16, 36), dodge toward the cart and jump through
      the doorway. Watch for snagging, foot drift or camera clipping.
- [ ] Approach the stair obliquely, turn on the deck and descend. Reverse on
      both bridge ramps. Compare sprint and dodge in the ford and at deep water.
- [ ] Cross the gentle crest and stop halfway up the steep bank. Check sliding,
      recovery and whether the camera follows the terrain.
- [ ] Push through a friendly formation. Try both attacks against the wall and
      the holding spearmen at (98, 48). Fight Hannibal with and without a lock.
      Take a hit from the three squads, guard the next and dodge a projectile.
- [ ] Switch back to army control during recovery. Re-enter immediately and
      compare health, stamina, orientation, camera position and selection.

Log timestamp, tick if available, symptom, subsystem owner and issue URL in
`symptoms.csv`. Route checks append missed checkpoints at the end of the take.
For manual findings, give the time of the first visible defect. Use movement for
speed or separation, terrain for support and collision, camera for visual jumps,
combat for hit/guard timing and control for input or mode changes. Start with
[#1641](https://github.com/djeada/Standard-of-Iron/issues/1641) and replace the
link with the specific defect when filed.

Run `python3 tests/scripts/test_commander_course.py` and
`scripts/run-rpg-gates.sh` alongside this review. `ArenaCommanderCourseTest`
loads the mission, queries the runtime terrain and wall network and parses
every input file. A green check establishes the measured checkpoints only.
Frame-stepped film cannot establish real-time response or subjective feel.

### Headless crossing baseline

The crossing test loads the same production map and holds forward and sprint
for 690 ticks at 60 Hz with the commander runtime, ford and stamina systems.
Its clock starts on the first input tick. It excludes mission AI, handoffs,
rendering and the initial stationary section of the film.

| Route  | Wet ticks | Bridge ticks | Final grid z |
| ------ | --------- | ------------ | ------------ |
| ford   | 276       | 0            | 95.644234    |
| bridge | 0         | 145          | 107.050140   |

These are observed values from a focused build of `ArenaCommanderCourseTest`
against the production simulation libraries on Debian 13, AMD EPYC 9V74,
GCC 14.2, Qt 6.8.2 with `-O0 -DNDEBUG -ffast-math`. The source was
`c2e0fe4a44b94ecb389ce1ffbf24e056fe5d87e7` with the course changes in this
branch. The SHA-256 of `course.map.json` was
`43ab2751cf267b97c59730e02e249052a077e20c01ceb51f3abfa14ed97e5489`.
Two independent runs produced identical 1,380-line traces (SHA-256
`3588fe8342f3e5460c42efb68697045f69d8648e3a3f6b3b4159a371eefa727c`).
The headless trace excludes wall-clock profiling costs. Floating-point results
can differ across builds.

To repeat with the regular test binary, give the trace a fresh path. It writes
one JSON record per tick per lane. The XML includes the table values as test
properties. Compare the first differing tick within each lane, including depth,
support, speed and stamina. Keep the revision and any local changes alongside
the results. The video and real-time checks above remain separate.

```sh
mkdir -p artifacts/rpg-feel
SOI_COMMANDER_COURSE_TRACE=artifacts/rpg-feel/crossings.jsonl \
  build/bin/arena_tests --gtest_filter='ArenaCommanderCourseTest.*' \
  --gtest_output=xml:artifacts/rpg-feel/crossings.xml
```

## Focused movement and duel routes

The movement and duel routes run the production duel mission with live
opposition. Use the ford route below to check water and ramps.

From the repository root, after building `standard_of_iron`:

```sh
build/bin/standard_of_iron \
  --mission-file tools/arena/promos/film/steam/duel.mission.json \
  --skip-briefing --graphics-preset medium \
  --action-fixture tools/arena/feel/locomotion.action.json \
  --film artifacts/rpg-feel/review --film-fps 30 --film-seconds 9 \
  --film-size 960x540
```

| Time (seconds) | Action to inspect                                             |
| -------------- | ------------------------------------------------------------- |
| 0.2–1.2        | Enter commander control and strafe right without a lock       |
| 1.5–2.5        | Acquire a lock, then strafe right; direction must not reverse |
| 2.8–3.5        | Strafe left around the target                                 |
| 3.8–4.7        | Retreat and dodge backward                                    |
| 5.1–6.1        | Jump and land                                                 |
| 6.2–7.8        | Attack, then guard under live enemy pressure                  |
| 8.0–9.0        | Return to RTS control                                         |

The route is a visual integration check, not an assertion that every action must
succeed: live combat can refuse an action based on stamina or the current phase.
Exact stamina boundaries and blocked-dodge velocity are tested by
`CommanderMotorTest`. The fixture's required coverage only verifies selection;
inspect the video and tests before claiming the behavior passed.

For real-time play, launch the same mission without `--film` or `--action-fixture`.
Select the commander and press Return. Repeat the route manually, then press
left/right while acquiring and releasing lock-on. Roll into a wall or friendly
traffic, repeatedly spend stamina, and verify refusals don't grant free movement.
By default, press `Space` to jump and `V` to dodge. You can rebind both in Settings.

Preserve matching baseline/candidate captures and their worktree diffs. Film time
is controlled and cannot measure real-time input latency or frame pacing. Do not
run multiple renderers while measuring performance. Keep the broader outstanding
checks in that plan open.

## Close duel and camera orbit

```sh
build/bin/standard_of_iron \
  --mission-file tools/arena/promos/film/steam/duel.mission.json \
  --skip-briefing --action-fixture tools/arena/feel/orbit.action.json \
  --film artifacts/rpg-feel/orbit --film-fps 60 --film-seconds 12 \
  --film-size 1280x720 --film-audio
```

| Seconds   | What to watch                                                                                                  |
| --------- | -------------------------------------------------------------------------------------------------------------- |
| 0–3.1     | Lock on, rush toward the opposing commander, orbit right and strike. Watch the camera track across the target. |
| 3.35–5.85 | Guard, bash, release and hold light. Check that the pips and available moves match the hits that land.         |
| 6.05–8.75 | Dodge left, attack with a heavy, then roll back. Check the arc and the recovery into motion.                   |
| 9.2–12    | Use Second Wind, rush, strike and return to army control. Check stamina and commander marks across the switch. |

For a numerical check on a machine with a working graphics display, run
`SOI_ARENA_BATCH_BACKGROUND=1 scripts/run-rpg-gates.sh`. This keeps the batch
window out of the way. Let scenarios render one at a time for comparable
frame times. Use `--enforce-performance` on reference hardware.

## Resource continuity during mode changes

`mode_resources.action.json` repeatedly dodges and switches out/in before stamina
recovery is due, then guards and returns to RTS. Use the same mission and command
above with this fixture, `--film-seconds 8`, and a fresh output directory. Compare
stamina changes and mode transitions before/after; the exact resource boundaries
and guard-break lockout are verified by `CommanderModeResourcesTest`, not inferred
from a HUD bar. The live battle may interrupt an action, which should be recorded
rather than mistaken for a successful authored dodge.

## Ford traversal slice

`traversal.mission.json` loads a small production-game inspection map. In grid
coordinates, the commander starts at (48, 34), facing the ford at (48, 48).
The river runs east–west. A separate bridge crosses at x=72, and a hill lies
beyond the ford at (48, 76). Water away from the two crossings is blocked.
The ford uses the existing authored 0.55 speed multiplier and 0.45 m depth;
it is temperate so chill does not obscure the entry/exit comparison.

```sh
build/bin/standard_of_iron \
  --mission-file tools/arena/feel/traversal.mission.json \
  --skip-briefing --graphics-preset medium \
  --action-fixture tools/arena/feel/ford.action.json \
  --film artifacts/rpg-feel/ford-review --film-fps 30 --film-seconds 13 \
  --film-size 960x540
```

The route holds forward+sprint for 11.5 seconds, crossing the ford and resuming
sprint on the far bank. Inspect the reduced travel speed, wading pose, foot
support and stamina bar. Selection coverage only proves selection; numerical
water behavior is checked in `CommanderMotorTest`.

For keyboard play, omit the action fixture and film arguments. Click the
commander in army view and press Return to enter RPG mode. (Action fixtures run
only during film/benchmark playback.) Walk/sprint into the ford, roll in the
water, reverse onto the bank, then approach the bridge and hill. The proving ground above adds the wall, stairs, weapon
target and formation lanes to the review.
