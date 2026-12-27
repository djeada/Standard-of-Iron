# How Standard of Iron works

Select three units and right-click a clearing. The game has to answer two
different questions. Can these units take the order now? Where will each one
stand when it gets there?

The distinction matters on a crowded battlefield. By the time the units cross
a bridge, another company may have occupied the clearing. The game can record
one destination when you click and find room for each unit as it arrives.
That choice shows up in the input handler, the simulation and the replay file.

## From a click to a march

The [input handler](../app/input/input_command_handler.cpp) first works out
what you clicked. An enemy can turn the gesture into an attack. A builder
clicking a resource can start a job. On open ground,
[the movement code](../app/orders/movement_utils.cpp) projects the cursor
onto the terrain and checks whether the selected units can be placed there.

For an ordinary group move the resulting
[`Move`](../game/command/command.h) contains three entity IDs and one target.
That shape has a meaning. `sends_a_company()` is true when several units
share a single destination. A climb onto a wall needs individual positions
on the walkway, so the planner can also supply one target per unit.

[Order submission](../app/orders/order_submission.cpp) checks the request
for immediate feedback. The simulation makes the final decision when the
order runs. Suppose one unit dies in between. The
[validator](../game/command/command_validator.cpp) removes it, keeps the
shared destination and lets the other two march. If all three are gone, it
returns `NoSubjects`. With individual targets, each survivor keeps its own
position even if the first unit in the list died.

The [order handler](../game/command/command_unit_orders.cpp) can now send
the company together or issue individual moves. Follow
[how units find a route](PATHFINDING_ARCHITECTURE.md) for what happens at
the bridge, or [how formations work](FORMATION_ARCHITECTURE.md) for how
soldiers arrange themselves around a unit.

For the exact functions to put breakpoints on, start with the
[application guide](../app/README.md) and continue in the
[simulation guide](../game/README.md).

## What belongs to a match

[SessionContext](../game/session/session_context.cpp) owns the world, terrain,
player registries, stockpiles, command queue, clock and random generator.
Use `Game::Session::session_for(world)` to reach the services for a particular
world. A test can run two battles in one process, each with its own clock
and seed.

The world uses an entity-component system. An entity is identified by a
[64-bit handle](../game/core/entity_id.h). The low 32 bits select a slot
and the high 32 bits identify its generation. If a dead unit's slot is
reused before the move runs, its old handle cannot send the new occupant
marching. Components hold data such as position and health. Systems query
the combinations they need and update them in a defined order.

The [build targets](../game/CMakeLists.txt) reflect that division of work.
`engine_core` provides the world. `game_sim` combines the session and commands
with movement, combat, economy and wildlife. The game and the headless runner
share this code. The AI, missions, save storage and networking live in separate
targets. `game_view` supplies services such as camera control and picking.

In the [root build](../CMakeLists.txt), `render_gl` links `game_sim`.
The simulation can run without a renderer or a Qt Quick window. The
application brings these pieces together in `app_core` and exposes view
models to QML.

## What happens in one tick

The default step is [1/60 of a second](../game/core/simulation_timing.h).
At normal speed, 50 ms of elapsed time gives the simulation three steps.
At a high frame rate, two frames can show the same tick. The
[clock](../game/session/simulation_clock.cpp) carries fractional time into
the next update.

For each step, the session prepares the next tick's inputs, applies clock
changes and advances visibility. In the client, `GameEngine::advance_match_tick`
updates mission waves and stages, runs the world and updates the player's
view of the battlefield. The frame orchestrator then checks victory.

Inside [`World::update`](../game/core/world.cpp), the
[system registry](../game/systems/runtime_system_registry.cpp) sets the
order. Input runs before movement, movement before combat, and strategy
before the economy. The world applies deferred changes between phases
and after the final system. To understand why a unit can move on the tick
its order runs, look at where `CommandSystem` and `MovementSystem` sit in
that list.

The [client](../app/core/runtime_frame_orchestrator.cpp) normally allows
eight simulation steps per update at 1× speed. The budget grows with speed
up to 64. If a local match falls further behind, the clock counts and
discards excess whole steps. The match slows down relative to wall time.
A replay or a network guest follows a recorded sequence of ticks and
preserves the backlog.

## Why a replay can reproduce a battle

The [command log](../game/command/command_log.cpp) assigns a tick and a
sequence number to each local input. Once `CommandQueue` seals a tick,
new orders go to a later tick. The log also carries direct commander input,
clock changes and markers that say when a tick is complete.

The [AI](AI_ARCHITECTURE.md) plans from a snapshot of what its player can
see. Worker jobs have scheduled completion ticks. The simulation waits for
a late result so that CPU speed cannot decide which tick receives an order.
Random choices use the session's generator. A change to iteration order,
tie-breaking or the number of random draws can affect the next decision
even if the current frame looks identical.

[Replay playback](../game/command/replay.cpp) checks the format, simulation
build and content digest before it starts. During playback the session feeds
recorded inputs into the log and checks the resulting state. Two kinds of
records serve different purposes.

- A **digest** summarizes the state for comparison with the original run.
  The default interval is 30 ticks. If the digests agree at tick 90 and
  differ at tick 120, start by inspecting ticks 91 through 120.
- A **checkpoint** stores enough state to resume partway through the match.
  The default interval is 3,600 ticks. Seeking restores a checkpoint and
  runs the remaining ticks to the requested point.

The [digest code](../game/session/world_digest.cpp) separates movement,
combat, status, economy and other state so a failure can name the first
subsystem that differs. To exercise recording, playback and seeking without
opening the game, run this from the repository root after installing the
[build dependencies](../README.md#building-from-source).

```sh
make configure
cmake --build build --target soi_headless
bash scripts/check-headless-replay.sh bot_skirmish 8 7
```

The [script](../scripts/check-headless-replay.sh) records eight seconds with
seed 7, replays the match twice and checks the final digest. It shortens the
checkpoint interval to 240 ticks so even this small example tests a seek.

In multiplayer the [host](../game/net/host_session.cpp) runs the AI and
assigns each incoming order to the seat that sent it. A
[guest](../game/net/guest_session.cpp) forwards local orders to the host
and runs only ticks the host has completed. Both sides can compare the same
subsystem digests used by replays.

## How a tick becomes a frame

The simulation publishes two views of the match. The world snapshot holds
the entities and effects needed for drawing. A separate
[`PresentationFrame`](../app/core/game_engine.cpp) holds the camera,
lighting, fog, selection, order markers and previews. This is why a marker
can appear under the cursor before a unit takes its first step.

The render thread can still be reading a snapshot when the simulation is
ready to publish another. `World::publish_render_snapshot` looks for a
buffer that readers have released. If none is free, the previous snapshot
stays available and the simulation keeps going. Loading a different world
uses a [barrier](../app/core/frame_barrier.h) to let both threads finish
their current work before replacement.

The [rendering guide](RENDERING_ARCHITECTURE.md) follows the frame to the
screen. The [interface guide](UI_DESIGN_SYSTEM.md) covers the QML side,
and the [audio guide](AUDIO_SYSTEM.md) follows a sound from an event to the
mixer.

## Starting and restoring a match

A [skirmish load](../app/session/skirmish_loader.cpp) starts with a parsed
map. Terrain, spawns, collision and navigation use the same map definition.
Mission setup supplies owners, teams, objectives and starting forces before
the AI prepares its first decisions. The [world and mission guide](WORLD_AND_MISSIONS.md)
explains how the files fit together. For a small editable example, start
with the [map editor](MAP_EDITOR.md).

The clock stays still behind the loading screen. That creates a small
problem. Normally a tick publishes the first world snapshot. Waiting for
that tick would leave the renderer warming up an empty battlefield.
`GameEngine::simulate` therefore publishes a snapshot of the stationary
world. The [loading overlay](../app/session/loading_overlay.cpp) normally
waits for five ready frames and at least one second of visibility. After
15 seconds of waiting for components, it logs what is pending and releases
the overlay. Use `SOI_STARTUP_TRACE=1` to investigate a slow start.

A save has a different job from a replay. It captures the current world
and session state, including the clock, random generator, explored terrain,
stockpiles and AI strategy. The [snapshot contract](../game/save/snapshot_contract.cpp)
distinguishes stored state from data rebuilt on load. An order still
waiting in the session command queue is lost on reload. Once the order
has run, any remaining Shift-queued waypoints belong to the unit and
survive in its `QueuedMovesComponent`.

The [save coordinator](../app/persistence/save_load_coordinator.cpp)
normally builds the world document on the simulation thread and checks
its tick and random draw count against the session capture. The [save worker](../game/systems/persistence/save_load_service.cpp)
packs the result and writes it to SQLite. On load, the service tries the
data in a staging world before clearing the live one. It then deserializes
into the live world and restores the map session. A failure during that
last stage can end the match.

## Where to investigate a problem

If an order was accepted but the unit stands still, inspect the validated
payload before tracing its route. If a soldier reaches the target but
never attacks, start with [combat and targeting](COMBAT_SYSTEM.md). If the town has food
but a barracks refuses a recruit, trace the delivery that supplies its
[reserve](ECONOMY.md).

For a visual problem, [Arena](../tools/arena/README.md) can repeat a scene
with the game renderer. For a hitch, check the
[frame pacing measurements](../render/profiling/frame_pacing.h). A frame
taking 70 ms can be obvious to a player even when average FPS is high.
The report separates presentation intervals, CPU and GPU time, and uploads.

The [test guide](../tests/README.md) explains how to run one suite or the
same profile as a pull request. The [contributing guide](../CONTRIBUTING.md)
covers build options, code style, CI and releases.

## Known limitations

- 49 call sites still reach per-match state through the ambient access path.
  The [budget](../scripts/ambient_instance_budget.json) breaks them down by
  directory. `app/world` 2, `game/core` 1, `game/formation` 2, `game/map` 11,
  `game/systems` 20, `game/units` 9, `game/visuals` 1, `game/wildlife` 3.
  Use `SOI_STRICT_WORLD_BINDING=1` to catch fallback access from an unbound
  world during development.
- 72 full-world entity scans remain, of which 0 are allowed inside loops.
  The [scan budget](../scripts/world_scan_budget.json) and
  [nested scan exceptions](../scripts/world_scan_nested_allow.json) track
  these counts.
- The client owns the victory service and mission waves. The session digest
  cannot detect a difference confined to that state.
