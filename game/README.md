# The simulation

Start with a [move order](command/command.h). Its unit IDs and destination
are enough to follow an ordinary march from the command log to the first
change in position. No camera, mouse coordinates or QML objects have to
survive that journey. The [client](../app/README.md#issuing-an-order)
has already turned the click into a request the simulation can run.

## Executing an order

1. [`game/command/command_queue.cpp` `submit`](command/command_queue.cpp)
   finds the session bound to the world. A world without a session normally
   refuses the order. Tests that deliberately bypass the queue can opt into
   `ScopedImmediateDispatch`.
2. [`game/command/command_log.cpp` `CommandLog::submit`](command/command_log.cpp)
   assigns a sequence number and the next open input tick plus any configured
   delay. A network guest forwards player orders to the host. A replay
   accepts its inputs from the recording.
3. [`game/command/command_system.cpp` `CommandSystem::update`](command/command_system.cpp)
   drains inputs for the current tick. It handles direct commander actions
   and input frames alongside ordinary orders.
4. [`game/command/command_queue.cpp` `CommandQueue::drain`](command/command_queue.cpp)
   seals the tick. `execute` validates each order against the world as it
   stands at that point. An earlier order in the same tick may have changed it.
5. [`game/command/command_validator.cpp` `validate_move`](command/command_validator.cpp)
   keeps the units the owner can still move. One shared target stays shared.
   If each unit has its own target, the validator keeps the matching targets
   and facing angles as it removes ineligible units.
6. [`game/command/command_dispatcher.cpp` `dispatch`](command/command_dispatcher.cpp)
   visits the validated payload.
   [`game/command/command_unit_orders.cpp` `apply_move`](command/command_unit_orders.cpp)
   appends a leg if the new move has `queue` set and the unit is already
   marching. For immediate moves it sends a group with one destination
   through `send_company` and passes individual intents to `move_units`.

A useful debugging distinction is whether the unit has a destination.
If it never received one, inspect the validation result and queued legs.
If it has a destination but makes no progress, follow
[`game/systems/movement/movement_system.cpp` `MovementSystem::move_unit`](systems/movement/movement_system.cpp)
and the [route planner](../docs/PATHFINDING_ARCHITECTURE.md).
For an attack, follow the target into
[`game/systems/combat_system/attack_processor.cpp` `process_attacks`](systems/combat_system/attack_processor.cpp).

## Advancing the world

[`game/session/session_context.cpp` `SessionContext::advance`](session/session_context.cpp)
asks the [simulation clock](session/simulation_clock.cpp) how many fixed
steps are due. Before each step, `prepare_tick` feeds replay records and applies
clock changes. `run_tick` advances visibility and calls the supplied step
function, or the session's default step for callers that supply none.

[`game/systems/runtime_system_registry.cpp` `register_runtime_systems`](systems/runtime_system_registry.cpp)
sets the order once during setup. In a running match,
[`game/core/world.cpp` `World::update`](core/world.cpp) visits the systems
in that order. The phases are input, movement, combat, strategy, economy,
ambient, presentation and cleanup. Deferred mutations take effect when the
phase changes and again after the last system.

That timing matters when adding a system. If it defers the removal of an
entity during movement, another movement system can still see the entity.
By the combat phase the world has applied the removal.

When a renderer has requested snapshots,
[`game/core/world.cpp` `World::publish_render_snapshot`](core/world.cpp)
updates a free buffer and publishes it for readers. An occupied buffer
stays intact. Headless callers can run the same systems without requesting
a copy for drawing.

After the step, the session records or checks any digests due and completes
the tick in the log. If a replay diverges, inspect
[`game/session/world_digest.cpp` `subsystem_digests`](session/world_digest.cpp).
Check iteration order, ties and random draws in the first subsystem that
differs. The [replay example](../docs/ARCHITECTURE.md#why-a-replay-can-reproduce-a-battle)
also exercises restoration from a checkpoint.

## Building a world from a map

[`game/map/map_context.cpp` `MapContextStore::acquire`](map/map_context.cpp)
resolves the map path and checks the file size and modification time. On
a cache miss, [`game/map/map_loader.cpp` `MapLoader::load_from_json_file`](map/map_loader.cpp)
parses the JSON into a `MapDefinition`. The roster, level loader and other
readers can then share that definition.

[`game/map/match_loader.cpp` `load_match`](map/match_loader.cpp) initializes
the terrain through [`game/map/terrain_service.cpp` `TerrainService::initialize`](map/terrain_service.cpp).
It passes the definition and player overrides to `MapTransformer::apply_to_world`
to create the starting entities.

The distinction between [map data](map/) and [mission runtime](mission/)
is easiest to see with reinforcements. The definition describes which troops
arrive and when. The running mission decides when a wave is due and brings
the troops into the world. See [maps and missions](../docs/WORLD_AND_MISSIONS.md)
for the file formats.

## Saving and restoring state

The [client](../app/README.md#saving-and-restoring) captures the session and
calls [`game/save/serialization.cpp` `Serialization::serialize_world`](save/serialization.cpp)
for entities, formations, terrain and ownership.
[`game/save/serialization.cpp` `Serialization::read_capture_stamp`](save/serialization.cpp)
lets the client compare the world's tick and random draw count with the
session snapshot.

[`game/systems/persistence/save_load_service.cpp` `SaveLoadService::begin_save`](systems/persistence/save_load_service.cpp)
queues the document. The worker encodes it as compact JSON, packs it and
calls [`game/systems/persistence/save_slots.cpp` `SaveStorage::write_slot`](systems/persistence/save_slots.cpp)
to update SQLite in a transaction.

On load, [`game/systems/persistence/save_load_service.cpp` `SaveLoadService::load_game_from_slot`](systems/persistence/save_load_service.cpp)
reads and unpacks the slot. It deserializes into a temporary session first
so a bad record can fail while the current match is intact. After rebuilding
the live world, [`game/session/map_session.cpp` `restore_map_session`](session/map_session.cpp)
configures map systems and victory rules before restoring session state.

## Adding a component

Decide which system writes it, which phase first needs to see it, and
whether a saved game could reconstruct it from other state. Record that
decision in the [snapshot contract](save/snapshot_contract.cpp). If the
renderer needs the component, check the render snapshot separately. A value
can survive a save and still be missing from the picture.

Check the [target definitions](CMakeLists.txt) and
[module rules](../scripts/module_rules.json) before introducing a dependency.
The [architecture overview](../docs/ARCHITECTURE.md) explains the library
boundaries. The [test guide](../tests/README.md) shows how to exercise a
change in isolation.
