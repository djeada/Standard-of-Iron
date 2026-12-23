# How Standard of Iron Is Built

Standard of Iron is a real-time strategy game about Rome and Carthage, with
battles of hundreds of soldiers, cities of a thousand buildings, an opponent that
plans, and a commander you can step down into and fight as. Under all of it sits
one idea:

> **The simulation owns the match. Everything else watches it or asks it for
> something.**

The renderer draws a copy of the world; it never touches the real one. The UI
shows numbers the simulation computed; it never keeps its own. The computer
opponent thinks on another thread from a snapshot, and its decisions go into the
same queue as your mouse clicks. Saves write what the simulation owns and rebuild
everything else. Once you see that rule, most of the code layout explains itself.

This is the entry point to the documentation. The other nine documents go deep
on one part each:

| Document                                                   | What it covers                                                                    |
| ---------------------------------------------------------- | --------------------------------------------------------------------------------- |
| [RENDERING_ARCHITECTURE.md](RENDERING_ARCHITECTURE.md)     | How a frame is drawn, graphics presets, terrain, fog, animation and model formats |
| [PATHFINDING_ARCHITECTURE.md](PATHFINDING_ARCHITECTURE.md) | The navigation grid, A*, group movement, hills, bridges and gates                 |
| [FORMATION_ARCHITECTURE.md](FORMATION_ARCHITECTURE.md)     | Troop layouts, army formations, and how they hold together on the ground          |
| [COMBAT_SYSTEM.md](COMBAT_SYSTEM.md)                       | Targeting, melee and missiles, unit balance, nations, victory, and the commander  |
| [AI_ARCHITECTURE.md](AI_ARCHITECTURE.md)                   | How the computer opponent sees, plans, fights and builds                          |
| [ECONOMY.md](ECONOMY.md)                                   | Resources, farms, homes, markets, and how the game teaches them                   |
| [WORLD_AND_MISSIONS.md](WORLD_AND_MISSIONS.md)             | Maps, terrain features, wildlife, the campaign and the mission format             |
| [AUDIO_SYSTEM.md](AUDIO_SYSTEM.md)                         | Sound cues, music, the mix and the asset pipeline                                 |
| [UI_DESIGN_SYSTEM.md](UI_DESIGN_SYSTEM.md)                 | The Iron and Ember interface, typography, camera controls and accessibility       |

For a guided walk through the source, [app/README.md](../app/README.md) and
[game/README.md](../game/README.md) say what each directory owns and trace four
real call paths step by step: issuing an order, advancing a frame, loading a
match, and saving and restoring one. `scripts/check-navigation-guides.py` fails
the build if any step names a file or function that no longer exists, so those
walks stay true.

## The layers

The build is a stack of libraries, and each one may only lean on the ones below:

```text
   engine_core            ECS, entity handles, world and session primitives
        │
   domain libraries       navigation, units, formations, movement, economy,
        │                 combat, terrain, wildlife
        │
     game_sim             everything needed to run a match without a window
       ├── soi_ai               the computer opponent
       ├── soi_missions         missions and the campaign
       ├── soi_persistence      saves and replays
       ├── game_view            camera, picking and minimap services
       └── render_gl            the renderer
                │
             app_core           Qt-facing controllers and view models
                │
        standard_of_iron        the executable and its QML
```

`game_sim` is the heart of it. The game, the headless runner `soi_headless`, the
replay verifier, `balance_sim`, the Arena test bench and the performance tools
all link the same `game_sim`, so a battle simulated by a tool is the battle you
would have played. `render_gl` links `game_sim`, never the other way round: the
simulation has no idea it is being drawn. CMake enforces the direction, and
`scripts/check-pr-policy.py` adds compiler-free checks for the boundaries CMake
cannot see.

## One match, one session

Everything that belongs to a single match lives in a
`Game::Session::SessionContext`: the ECS `World`, terrain, owners and nations,
stockpiles, the fixed-step clock, the deterministic random generator, the command
log, and the systems registered for that match. Code that needs a match service
asks for the session its world belongs to, with
`Game::Session::services_for(world)`.

Older code reached match state through process-wide singletons. That path still
exists as a fallback for worlds created outside a session, and the remaining
call sites are counted (see _Known limitations_). Setting
`SOI_STRICT_WORLD_BINDING=1` turns the fallback into a crash, which is how the
tests catch new uses.

Entities are 64-bit handles: a 32-bit slot index and a 32-bit generation. When a
soldier dies and the slot is reused, an old handle stops resolving instead of
quietly pointing at the newcomer. Components are plain data, and systems query
the world for the combinations they need.

## Every order goes through one door

Your clicks, the AI's decisions, a replay being played back and a mission
script all produce the same thing: a typed command placed on the `CommandQueue`.

```text
player input ─┐
AI            ├──► CommandQueue ─► CommandLog ─► validate ─► dispatch ─► systems
mission/tools ┘                       ▲
replay / network peers ───────────────┘
```

The log stamps each command with a tick and a sequence number, and validation
happens at that tick, for every source alike. There is exactly one definition of
what a legal move is, and the player cannot do something the AI could not, or
the other way round. The UI may ask the simulation whether an action is
available, to grey out a button, but the decision is made when the command runs.

This is also how multiplayer works (`game/net`). It is host-authoritative
lockstep over the same log. The host stamps every command, runs the computer
opponents, and sends each finished tick to the guests, who replay it. A guest's
orders travel to the host and take effect a fixed number of ticks later; which
seat they act for comes from the connection, not the message. Peers compare
digests of the world now and then, and a guest that disagrees leaves the match.

## Fixed steps and determinism

Gameplay advances in fixed ticks. Timers, cooldowns, AI scheduling and replay
checks all count ticks, never frames, so the frame rate cannot change what
happens. If a frame falls so far behind that it cannot run the backlog, the
backlog is dropped and counted (the F10 overlay shows `dropped N ticks`). The
battle then runs slower than real time, but every tick that does run is the same
tick a headless replay would run.

Replays depend on that, and a few rules keep it true:

- **Randomness belongs to the session.** Every draw comes from the session's
  `DeterministicRng`. A `static` generator would carry its sequence from one match
  into the next one played in the same process.
- **AI results land on a scheduled tick.** A decision job carries the tick it is
  due on. If the worker thread is late, the simulation waits for it rather than
  applying it one tick later, so a slower CPU costs time but never changes the
  game.
- **Revisions are unique per process.** Terrain revisions (props, navigation
  topology) come from one process-wide counter, so a cache keyed on a revision can
  never mistake a new map for the previous one. When each map counted from zero, a
  second AI match in the same test binary inherited the first match's obstacles.

A replay file (format 8) is a build header followed by checksummed,
length-prefixed records, with periodic checkpoints for seeking. Every 30 ticks
the recorder stores digests of the world: identity, movement, combat, economy and
wildlife per entity, plus the clock, the random draw count, and every session
system that registers a digest. A divergence is reported at the first checkpoint
that disagrees. The victory service and mission waves are owned by `GameEngine`
rather than the session, so they are not covered by the digest yet.

## The renderer draws a copy

The render thread never reads the live world. At the end of a tick the
simulation publishes a _render snapshot_: everything needed to draw that moment,
frozen. The render thread builds its draw work from the newest snapshot while the
simulation carries on. If no snapshot is ready, the frame is skipped rather than
taking a peek at the live world. What a picture needs besides the world, such as the
camera, the light, the fog, the weather and the order markers, crosses over the same
way, in one frozen `PresentationFrame`. The simulation never calls the renderer, and
`scripts/check-frame-lock.py` fails the build if it starts to: a call would land in the
middle of a picture and shake it. That buys three things: the simulation keeps
sole ownership of mutation, a frame always sees one consistent moment, and every
renderer cache can be thrown away and rebuilt without touching gameplay.

The full path from snapshot to pixels is in
[RENDERING_ARCHITECTURE.md](RENDERING_ARCHITECTURE.md).

## The opponent thinks from a snapshot

The computer opponent is a command producer, not a second simulation. The main
thread builds a compact, immutable `AISnapshot` of what an owner can know;
worker threads reason over it and hand back typed commands, which go through the
same queue as yours. Workers never hold the live world, so threading the AI did
not turn every component into shared mutable state. See
[AI_ARCHITECTURE.md](AI_ARCHITECTURE.md).

## The application and the interface

`app/` composes the running game. It owns the Qt-facing controllers and the view
models QML binds to (selection, command availability, save status,
preferences), but it is not a second simulation. When a tooltip shows a unit's
damage, the number comes from the simulation's data through a view model, not
from a constant in QML. QML reads published snapshots and takes a lock only to
send commands; `scripts/check-frame-lock.py` keeps it that way.

That separation is what lets the simulation tests run without Qt Quick, and the
headless tools without a window.

## Starting a match

Loading a battle is a series of separate steps, and the loading screen stays up
until the last one is done.

1. **The map is parsed once.** `MapContextStore` keeps the parsed map, keyed by
   path, size and modification time, and every subsystem that needs it (world
   building, mission setup, terrain, AI, minimap) shares the same immutable copy.
   An edited map file is parsed again.
2. **The world is built.** Terrain, authored entities, environment, collision and
   navigation indexes. The navigation grid and its region labels are prewarmed
   here; otherwise the first path query of the match paid for them (about 30 ms
   on Ticino) inside a tick.
3. **The mission is applied.** Owners, nations, teams, starting forces,
   objectives, waves and commanders. This has to happen before the AI starts,
   because the AI cannot take its first look at an owner that does not exist yet.
4. **The AI makes its first decisions.** The engine waits up to 1.5 seconds for
   them before moving on.
5. **The reveal waits for readiness.** The loading overlay stays up until the
   first render snapshot is published, the terrain scatter is on the GPU, the AI's
   first decisions are in, the unit templates are baked and the mission's audio is
   decoded. Anything left lazy at the reveal would be paid for in the first
   seconds of play as hitches. After 15 seconds the engine reveals anyway and logs
   what was still pending.

`SOI_STARTUP_TRACE=1` prints the phase timings; the counters `map.parses` and
`map.reuses` are the quickest way to see whether a map was parsed twice.

On Windows a default launch runs the game under a small supervisor process. The
child tries the graphics driver first and reports its progress through a status
file; if it dies before the first frame, the supervisor relaunches it on the
bundled software renderer, so a broken driver costs a slower game instead of a
crash at startup.

## Saving and loading

Saves live in one SQLite database (WAL mode, `synchronous=FULL`) together with
campaign progress and mission results. A save stores what the simulation owns:
entities and their components, terrain and authored props, owners and nations,
stockpiles, statistics, the clock, the random generator's state, the explored
fog, mission progress, the AI's strategic memory. Everything derived (spatial
indexes, movement facts, engagement caches, renderer state) is rebuilt on load.
`game/save/snapshot_contract.*` sorts each piece of state into one of those
categories so that a cache never quietly becomes a second source of truth.
Commands that were queued but not yet run are not saved.

The capture happens on the simulation thread; serialising, compressing and
writing happen on a worker. Each payload carries two SHA-256 checksums, one of
the stored blob and one of the unpacked world, so corruption is caught on both
sides of decompression. An older database is copied to a backup before its
schema is migrated, and a database that fails its integrity check is quarantined
rather than overwritten.

Loading is staged so that a bad save cannot destroy the battle you are in: the
slot is read, verified, unpacked and parsed into a candidate world first, and
only a candidate that passes replaces the live match. The rebuild then goes
through `Game::Session::restore_map_session()`, the same sequence a fresh launch
uses. When loading had its own list of calls, every gap in it was a system that
came back empty: victory conditions that never fired, a garrison that dissolved,
shrines in the wrong place. Clearing the world also advances its content epoch,
so the renderer cannot mistake a restored entity for the one that held the same
handle before the load.

## Speed

The heaviest scene in the game is the Siege of Aurelia Magna: a 769×769
generated city with about a thousand buildings (half a million building parts),
840 people, 17 gates and 56 towers. The first serious pass on it went from 10 to
23 frames per second. A* stopped flooding the whole map for goals it could never
reach. Instanced mesh batches went from 7,287 per frame to 45, and creatures that
failed to load stopped retrying 680 times a second. Most of the lasting lessons
are now structure:

- **Shared spatial indexes** answer "who is near here" for every system, instead
  of each one scanning the world. Full-world scans are counted and budgeted.
- **The cost of a big battle is contact geometry.** Contact and walkability
  probes are most of a crowded tick, so that is where simulation work goes first.
- **Detail is not traded away.** High and Ultra draw everything at full detail;
  performance work must keep the picture identical (within 2/255 per channel).
- **Nothing is built after the reveal.** The frame-pacing gate treats any GPU
  resource created after the battle becomes playable as a failure.

The frame-pacing gate (`render/profiling/frame_pacing.h` holds the budgets)
measures real gameplay, not average FPS. It records presentation intervals,
render-thread CPU time, delayed GPU timings and upload traffic for each frame. It
judges percentiles: a renderer can average 8 ms and still stall for 70 ms every
few seconds. A frame over 33 ms is a hitch; more than two a minute, or two in a
row, fails the preset. Every hitch is charged to the render phase that cost most.
A run must cover at least 30 seconds and 120 frames, at the preset that was
requested, with no compiler or second game running beside it.
`SOI_TRACE_PLAYABLE_GL=1` records where any late GPU resource was created.

## Testing and continuous integration

CI is arranged around feedback time.

- **Every pull request** runs the compiler-free policy checks
  (`scripts/check-pr-policy.py`: architecture boundaries, this document's
  numbers, QML frame-lock rules, migration ratchets), formatting and linting, and
  a Debug build of all nine test binaries. A handful of tests that simulate whole
  battles or AI matches are listed in `tests/extended_tests.txt` and skipped
  here.
- **Weekly** the whole project runs under sanitizers and coverage, and the
  Windows and macOS packages are built as a dry run.
- **Extended validation** runs the long tests on demand, and the frame-pacing
  workflow runs on a dedicated performance machine.

Tests run from the repository root, since goldens and registries are found
relative to it. `tests/README.md` lists the suites and how to run one.

## Tools that use the real game

A tool is only worth trusting if it runs production code, so all of these do:

- **Arena** (`tools/arena`) stages a scenario (two armies, a hill, a gate) on
  the real simulation and renderer, records traces and screenshots, and checks
  expectations. Most visual and movement fixes are proven there first. See
  `tools/arena/README.md`.
- **soi_headless** plays a map or mission without a window, and an AI-against-AI
  duel of twenty minutes finishes in about fifteen seconds.
- **battlefield_capture** runs fixed battle scenarios at 30 Hz from a seed and
  writes every tick as JSON lines, for replay comparison and metrics.
- **Film mode** (`--film`) records the real game, HUD included, at 60 fps; the
  promotional capture and campaign-map film tools build on it.
- **content_validator** loads every authored file through the runtime's own
  loaders.

## Releases

Releases are built by `.github/workflows/release.yml`, which calls one packaging
workflow per platform. On Windows, `standard_of_iron.exe` is signed with
Authenticode when the `WINDOWS_CERTIFICATE` (a base64 `.pfx`) and
`WINDOWS_CERTIFICATE_PASSWORD` secrets are present; the signature and its RFC
3161 timestamp are verified before packaging continues. On macOS,
`scripts/sign-and-notarize-macos.sh` signs with a Developer ID and notarises. It
signs nothing unless all five credentials are present, because a signed but
unnotarised app is still blocked by Gatekeeper and only looks finished. The app
is deliberately not sandboxed, because Steam cannot launch or overlay a sandboxed
app.

When a player reports a bug, **Settings → Diagnostics → Export support bundle**
writes one zip with the build, the graphics adapter, the settings and the end of
the log. Home directories and paths are redacted, saves and replays are never
included, and the archive is capped at 4 MiB so it fits on an issue.

## Known limitations

These are measured facts about the code today, not plans:

- **49 call sites still reach per-match state through the ambient access path:**
  `app/world` 2, `game/core` 1, `game/formation` 2, `game/map` 11,
  `game/systems` 20, `game/units` 9, `game/visuals` 1, `game/wildlife` 3.
  `scripts/ambient_instance_budget.json` is the source of truth, and
  `scripts/check-architecture-doc.py` fails when this sentence disagrees with it.
- **72 full-world entity scans remain, of which 0 are allow-listed as loop-nested
  scans.** `scripts/world_scan_budget.json` and
  `scripts/world_scan_nested_allow.json` hold those counts, checked by the same
  script.
- **Unbound worlds fall back to the ambient session** unless strict binding is
  on, as described under _One match, one session_.
- **Victory and mission waves sit outside the session**, so replay digests do not
  cover them.

## Where to look in the source

| Concern                  | Where                                                         |
| ------------------------ | ------------------------------------------------------------- |
| ECS and entity handles   | `game/core/`                                                  |
| The session              | `game/session/`                                               |
| Commands                 | `game/command/`                                               |
| Simulation systems       | `game/systems/`                                               |
| The AI                   | `game/systems/ai_system/`                                     |
| Maps, missions, campaign | `game/map/`, `assets/maps/`, `assets/missions/`               |
| Saves and replays        | `game/save/`, `game/systems/persistence/`, `app/persistence/` |
| Rendering                | `render/`, `scene/`, `animation/`                             |
| Application and UI       | `app/`, `ui/`                                                 |
| Policy checks            | `scripts/`, `tests/architecture/`                             |
