# The game client

A player clicks a field, a marker appears and the troops start moving.
The first two events can happen before the simulation has processed the
order. If the marker appears but the troops stay put, the most useful
breakpoint is where the client hands the order to the simulation.

This guide follows the client side of four operations. The
[simulation guide](../game/README.md) picks up the other side of each one.
See the [architecture overview](../docs/ARCHITECTURE.md) for how the two
fit together.

## Issuing an order

Start with a single right-click on open ground while troops are selected.

1. [`ui/qml/GameView.qml` `on_right_release`](../ui/qml/GameView.qml) forwards
   the release to `game.orders`.
2. [`app/viewmodels/orders_view_model.cpp` `OrdersViewModel::on_right_release`](viewmodels/orders_view_model.cpp)
   checks for a pending click and rules out formation or construction placement.
   Its `on_right_click` takes the frame lock before calling the input handler.
3. [`app/input/input_command_handler.cpp` `InputCommandHandler::on_right_click`](input/input_command_handler.cpp)
   handles special cases such as gathering and repair. An ordinary move or
   attack goes to the command controller.
4. [`app/orders/command_controller.cpp` `CommandController::on_move_or_attack_click`](orders/command_controller.cpp)
   packages the pointer and viewport information.
   [`app/orders/movement_commands.cpp` `MovementCommands::on_move_or_attack_click`](orders/movement_commands.cpp)
   adds the selection and the queue modifier.
5. [`app/orders/movement_utils.cpp` `issue_move_or_attack_command`](orders/movement_utils.cpp)
   checks for an enemy under the cursor. Otherwise it projects the point
   onto the ground. `submit_ground_move` checks walkability and placement
   before building the order.
6. [`app/orders/order_submission.cpp` `submit_player_order`](orders/order_submission.cpp)
   computes immediate feedback and submits the command to the session.
   To see what ultimately runs, follow the
   [command log and validator](../game/README.md#executing-an-order).

Feedback takes a shorter path back.
[`app/orders/order_issuer.cpp` `OrderIssuer::publish`](orders/order_issuer.cpp)
passes the outcome to the client.
[`app/core/order_feedback_presenter.cpp` `OrderFeedbackPresenter::present`](core/order_feedback_presenter.cpp)
updates markers and cues. A rejection during simulation arrives later via
[`app/core/game_engine_ui.cpp` `GameEngine::report_late_command_rejection`](core/game_engine_ui.cpp),
which queues feedback on the GUI thread.

## Advancing a frame

The GUI handles input and QML. The simulation thread owns updates to the
match. The Qt Quick render thread draws published state. The simulation and
renderer can overlap. A [frame barrier](core/frame_barrier.h) stops new work
and waits for both sides to finish when a load needs to replace the world.

1. [`ui/gl_view.cpp` `GLView::GLRenderer::render`](../ui/gl_view.cpp) enters
   the render phase and starts the simulation thread when needed.
2. [`app/core/simulation_lifecycle.cpp` `SimulationLifecycle::run`](core/simulation_lifecycle.cpp)
   wakes roughly every 16.7 ms and caps elapsed time at 100 ms. It takes
   the frame mutex and skips the update if the world is frozen.
3. [`app/core/game_engine.cpp` `GameEngine::run_simulation_tick`](core/game_engine.cpp)
   runs the simulation, updates presentation and drains a pending save
   capture. One pass can contain zero, one or several fixed steps.
4. [`app/core/runtime_frame_orchestrator.cpp` `RuntimeFrameOrchestrator::advance_simulation`](core/runtime_frame_orchestrator.cpp)
   supplies the time budget to the session. For each step it calls back into
   `advance_match_tick` and then updates victory. The world publishes its
   own [render snapshot](../game/README.md#advancing-the-world).
5. [`app/core/game_engine.cpp` `GameEngine::update_presentation`](core/game_engine.cpp)
   updates markers, visibility, camera and UI state.
   [`app/core/presentation_publisher.cpp` `PresentationPublisher::publish`](core/presentation_publisher.cpp)
   publishes the camera and overlays together. Deferred work such as
   painting the minimap runs after the frame mutex is released.
6. [`app/core/game_engine.cpp` `GameEngine::render`](core/game_engine.cpp)
   acquires the presentation frame and supplies terrain, world and overlay
   work to the [renderer](../docs/RENDERING_ARCHITECTURE.md). It returns
   early if no presentation frame is available.

If a frame shows a misplaced order marker, inspect `PresentationFrame`.
If the marker is right but the soldier is missing, inspect the world
snapshot. When closing the view, the renderer stops and joins the simulation
thread before releasing its OpenGL resources.

## Loading a skirmish

[`app/core/game_engine_composition.cpp` `GameEngine::build_client_and_view_models`](core/game_engine_composition.cpp)
creates the session while assembling the client. A skirmish populates
that session with a particular battlefield.

1. [`ui/qml/Main.qml` `start_skirmish`](../ui/qml/Main.qml) calls
   [`app/viewmodels/match_setup_view_model.cpp` `MatchSetupViewModel::start_skirmish`](viewmodels/match_setup_view_model.cpp),
   which builds a `MatchLaunch` and emits `launch_requested`.
2. [`app/core/game_engine_loading.cpp` `GameEngine::launch_match`](core/game_engine_loading.cpp)
   records the launch settings for replay. `start_skirmish_internal` acquires
   a `WorldFreeze` and keeps it alive across the deferred load.
3. [`app/session/skirmish_runtime_coordinator.cpp` `SkirmishRuntimeCoordinator::perform_load`](session/skirmish_runtime_coordinator.cpp)
   calls [`app/session/level_orchestrator.cpp` `LevelOrchestrator::load_skirmish`](session/level_orchestrator.cpp),
   which coordinates the loader, environment, minimap and progress display.
4. [`app/session/skirmish_loader.cpp` `SkirmishLoader::start`](session/skirmish_loader.cpp)
   resolves the player roster and any owner or nation overrides.
   [`app/session/level_loader.cpp` `LevelLoader::loadFromAssets`](session/level_loader.cpp)
   calls the [map loader](../game/README.md#building-a-world-from-a-map)
   and applies the environment to the renderer and camera.
5. [`app/core/game_engine_loading.cpp` `GameEngine::finalize_match_load`](core/game_engine_loading.cpp)
   arms the overlay and releases the world for drawing. Rendering can now warm up
   while the match clock is still stopped.

[LoadingProgressTracker](session/loading_progress_tracker.cpp) assigns a
percentage to each stage. New matches and restored saves report completed
formation work during template preparation. The [loading screen](../ui/qml/LoadScreen.qml)
uses the same whole percentage for its label and fill.

A loaded world and a visible battlefield are separate milestones.
[LoadingOverlay::poll](session/loading_overlay.cpp) counts ready frames for
the current load. These frames advance progress from 90% to at most 99%.
Only releasing the overlay completes the load.

## Saving and restoring

[`app/persistence/save_slot_controller.cpp` `SaveSlotController::begin_save`](persistence/save_slot_controller.cpp)
rejects a second save while one is queued or active. With a running
simulation, [`app/persistence/save_orchestrator.cpp` `SaveOrchestrator::queue`](persistence/save_orchestrator.cpp)
holds the request until `drain` runs after presentation. If capture cannot
be queued, the controller can capture under the frame lock.

[`app/persistence/save_load_coordinator.cpp` `SaveLoadCoordinator::begin_save_to_slot`](persistence/save_load_coordinator.cpp)
builds the session snapshot and world document. It checks that the tick
and random draw count agree before handing the result to the
[storage worker](../game/README.md#saving-and-restoring-state).
[`app/persistence/save_slot_controller.cpp` `SaveSlotController::finish_request`](persistence/save_slot_controller.cpp)
tracks the job and requests a screenshot for the slot.

On restore, [`app/core/game_engine_persistence.cpp` `GameEngine::load_game_from_slot`](core/game_engine_persistence.cpp)
freezes the world.
[`app/persistence/save_load_coordinator.cpp` `SaveLoadCoordinator::load_from_slot`](persistence/save_load_coordinator.cpp)
waits for AI work, asks the service to load the world, then restores
registries, camera, environment, AI and map-specific state. If loading fails,
check `world_discarded`. It distinguishes a failure while the old battle was
intact from one that requires `end_match_after_failed_load`.

## Changing the client

Keep QML conversions in [view models](viewmodels/) and return typed results
from controllers. For new UI files check the [QML module](../cmake/GameExecutable.cmake)
and [interface guide](../docs/UI_DESIGN_SYSTEM.md). Building previews live in
[economy](economy/), direct control in [commander](commander/), and the
minimap and targeting overlays in [world](world/). [Mission logic](mission/)
and [audio coordination](audio/) have separate entry points.

When changing a call path, keep each file and symbol together. Run
`python3 scripts/check-navigation-guides.py` from the repository root to
catch missing files or renamed functions in both guides.
