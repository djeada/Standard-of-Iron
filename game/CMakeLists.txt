# The simulation, one static library per domain.
#
# Every target below is a layer, and the link lines are the layering: a target
# links the domains it is allowed to use and nothing else, so a file that starts
# including a header from a domain above it fails to link instead of quietly
# adding an edge. scripts/module_rules.json is the same map at header
# granularity -- it also separates the modules that still share one archive
# (unit_catalog / registries / world in soi_world; simulation / session in
# game_sim) -- and scripts/check-modules.py enforces it on every build.
#
# Bottom-up:
#
#   engine_core       ECS, the vocabulary types, the ambient session binding
#   soi_world         what a unit type is, the registries, terrain and maps
#   soi_navigation    nav grid, pathfinding, spatial index, walls and gates
#   soi_units         the unit and building factories, the map-to-world spawner
#   soi_formations    unit layouts, army formations, structure/formation geometry
#   soi_movement      movement, local avoidance, order and command services
#   soi_economy       production, gathering, delivery, capture, the marketplace
#   soi_combat        every damage pipeline, projectiles, healing, guard/patrol
#   soi_wildlife      the ambient creatures
#   game_sim          the session, the command pipeline, and the systems that
#                     compose a match (victory, cleanup, selection, settlement)
#
# game_sim links all of them PUBLIC, so linking `game_sim` still means "the
# whole simulation kernel" -- the name every test and tool already spells.

# ---- engine_core: the ECS and everything every layer names -------------------
#
# The vocabulary types (formation roles, army formation types) and the
# simulation clock live here because every layer above names them and none of
# them names anything above. The ambient session binding is here for the same
# reason: the registries define their `instance()` accessors against it, and
# the session module fills it in.
add_library(
    engine_core
    STATIC
    core/entity.cpp
    core/player_feedback.cpp
    core/registry.cpp
    core/component.cpp
    core/system.cpp
    core/world.cpp
    core/world_motion_presentation.cpp
    core/world_creature_presentation.cpp
    core/commander_climb.cpp
    core/commander_ride.cpp
    core/render_phase.cpp
    core/world_render_snapshot.cpp
    core/world_spatial_index.cpp
    core/system_profiler.cpp
    core/startup_profiler.cpp
    core/nav_profile.cpp
    core/system_schedule.cpp
    core/deferred_mutations.cpp
    core/ambient_session.cpp
    core/system_access_recorder.cpp
    core/event_manager.cpp
    core/simulation_timing.cpp
    core/movement_facts.cpp
    core/route.cpp
    core/presentation_coverage.cpp
    core/movement_trace.cpp
    core/movement_trace_analysis.cpp
    core/movement_trace_troop_analysis.cpp
    core/movement_trace_soldier_analysis.cpp
    core/movement_trace_progress_detectors.cpp
    core/movement_trace_presentation_detectors.cpp
    core/movement_trace_format.cpp
    core/movement_trace_digest.cpp
    session/simulation_clock.cpp
    systems/unit_activity.cpp
    util/asset_text.cpp
    util/box_field.cpp
    util/box_walk.cpp
    util/json_vec_utils.cpp
    systems/resource_types.cpp
    systems/resource_json.cpp
    formation/formation_roles.cpp
    formation/army_formation_types.cpp
)

target_include_directories(engine_core PUBLIC .)
target_link_libraries(
    engine_core
    PUBLIC Qt${QT_VERSION_MAJOR}::Core Qt${QT_VERSION_MAJOR}::Gui animation_core
)

# Accessibility settings the simulation and the renderer have to honour.
#
# It is its own target because both ends of the stack need it and neither may
# depend on the other: the simulation assigns owner colours from it and the
# renderer picks ring shapes from it, while the UI preferences push the
# player's choices into it. A leaf with no dependencies of its own is the only
# thing both can safely share.
add_library(
    accessibility_runtime
    STATIC
    accessibility/team_identity.cpp
    accessibility/commander_input_settings.cpp
    accessibility/motion_settings.cpp
    accessibility/commander_chatter_settings.cpp
)
target_include_directories(accessibility_runtime PUBLIC ..)

# ---- soi_world: catalogues, registries, terrain -------------------------------
#
# What a unit type *is*, who owns what, and the ground it stands on. Three
# modules share this archive -- unit_catalog, registries, world -- because
# nothing above needs them apart; check-modules.py keeps their internal order.
#
# Qt::Gui is present only for the value types (QVector3D, QImage); it pulls in
# no windowing or GL. Qt::Sql is not linked here or anywhere below
# soi_persistence.
add_library(
    soi_world
    STATIC
    units/commander_catalog.cpp
    units/commander_weapon_catalog.cpp
    units/historical_commander_catalog.cpp
    units/troop_catalog.cpp
    units/troop_catalog_loader.cpp
    visuals/building_asset_key.cpp
    systems/building_collision_registry.cpp
    systems/spawn_flare.cpp
    systems/building_line_of_sight.cpp
    systems/camera_obstruction.cpp
    systems/rigid_bodies.cpp
    systems/player_feedback.cpp
    systems/global_stats_registry.cpp
    systems/nation_loader.cpp
    systems/nation_registry.cpp
    systems/owner_queries.cpp
    systems/owner_registry.cpp
    systems/player_resource_registry.cpp
    systems/run_stamina.cpp
    systems/troop_count_registry.cpp
    systems/troop_profile_service.cpp
    map/base_options.cpp
    map/environment_lighting.cpp
    map/explored_mask_codec.cpp
    map/map_context.cpp
    map/map_loader.cpp
    map/map_loader_entities.cpp
    map/map_loader_env.cpp
    map/map_loader_terrain.cpp
    map/procedural_tree_generation.cpp
    map/scatter/scatter_world.cpp
    map/scatter/spawn_validator.cpp
    map/scatter/tree_scatter_walk.cpp
    map/scatter/world_prop_clearance_index.cpp
    map/harbour.cpp
    map/shoreline.cpp
    map/terrain.cpp
    map/terrain_biome.cpp
    map/terrain_build.cpp
    map/terrain_hill_build.cpp
    map/terrain_hill_ramp.cpp
    map/terrain_hill_nav.cpp
    map/terrain_water_bridges.cpp
    map/terrain_fords.cpp
    map/terrain_erosion.cpp
    map/terrain_landform.cpp
    map/terrain_service.cpp
    map/terrain_road_index.cpp
    map/terrain_surface_queries.cpp
    map/remembered_world_props.cpp
    map/terrain_world_props.cpp
    map/terrain_topology_audit.cpp
    map/undead_shrine_placement.cpp
    map/visibility_service.cpp
    wildlife/wildlife_config.cpp
    wildlife/wildlife_placement.cpp
)
target_include_directories(soi_world PUBLIC .)
target_link_libraries(
    soi_world
    PUBLIC
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Gui
        engine_core
        animation_core
        accessibility_runtime
)

# ---- soi_navigation: where a unit can stand and how it gets there -----------
#
# The grid, the search, the spatial index, and the walls and gates that carve
# the grid. It knows terrain and the collision registry; it does not know units
# or formations, which is why the unit factories can register walls with it.
add_library(
    soi_navigation
    STATIC
    systems/navigation/nav_grid.cpp
    systems/navigation/navigation_service.cpp
    systems/navigation/pathfinding.cpp
    systems/navigation/pathfinding_astar.cpp
    systems/navigation/pathfinding_clearance.cpp
    systems/navigation/pathfinding_dirty.cpp
    systems/navigation/pathfinding_grid_build.cpp
    systems/navigation/pathfinding_regions.cpp
    systems/navigation/led_ground.cpp
    systems/navigation/ground_around.cpp
    systems/navigation/standing_room.cpp
    systems/navigation/walkability.cpp
    systems/navigation/route_corridor_planner.cpp
    systems/navigation/gate_service.cpp
    systems/navigation/arena_gates.cpp
    systems/navigation/wall_network_service.cpp
    systems/navigation/wall_town_side.cpp
    systems/navigation/wall_walk_file.cpp
    systems/navigation/wall_walk_layer.cpp
    systems/navigation/wall_walk_network.cpp
    systems/navigation/wall_walk_orders.cpp
    systems/navigation/terrain_alignment_system.cpp
)
target_include_directories(soi_navigation PUBLIC .)
# The rung below is PRIVATE and engine_core is PUBLIC: no header in
# soi_navigation names a soi_world type, so a consumer of the nav grid does not
# inherit the terrain and registry stack with it, but its headers do name
# Engine::Core types and Qt value types, so that half of the interface is
# declared rather than inherited through the ladder. Five of the seven ladder rungs are PRIVATE for the same reason; the two
# that are not (soi_formations -> soi_units for TroopType, soi_movement ->
# soi_formations for the army formation types and combat geometry) really do
# expose the rung below in their public headers. Static libraries still
# propagate the link, so this narrows what a dependent *compiles against*, not
# what it links.
target_link_libraries(soi_navigation PUBLIC engine_core PRIVATE soi_world)

# ---- soi_units: the factories ------------------------------------------------
#
# How each unit and building comes into the world, and the spawner that turns a
# loaded map into entities. A factory places things; it does not order them
# about, so nothing here links movement or combat.
add_library(
    soi_units
    STATIC
    units/unit.cpp
    units/commander_epithet.cpp
    units/archer.cpp
    units/swordsman.cpp
    units/skeleton_swordsman.cpp
    units/skeleton_archer.cpp
    units/grave_priest.cpp
    units/iron_dragon.cpp
    units/horse_swordsman.cpp
    units/horse_archer.cpp
    units/horse_spearman.cpp
    units/spearman.cpp
    units/healer.cpp
    units/philosopher.cpp
    units/builder.cpp
    units/catapult.cpp
    units/ballista.cpp
    units/ram.cpp
    units/siege_tower.cpp
    units/elephant.cpp
    units/civilian.cpp
    units/building_spawn_setup.cpp
    units/factory.cpp
    units/barracks.cpp
    units/defense_tower.cpp
    units/home.cpp
    units/marketplace.cpp
    units/saddle_horses.cpp
    units/vessels.cpp
    units/temple.cpp
    units/nation_building.cpp
    units/farm.cpp
    units/wall_segment.cpp
    units/wall_gate.cpp
    units/wall_ladder.cpp
    units/wildlife_unit.cpp
    map/map_transformer.cpp
)
target_include_directories(soi_units PUBLIC .)
target_link_libraries(soi_units PUBLIC engine_core PRIVATE soi_navigation)

# ---- soi_formations: layouts and army formations -----------------------------
#
# Soldier offsets inside a troop, multi-unit deployment, and the geometry that
# combat and movement both read (formation frontage, structure contact). The
# formation runtime *plans*; when a plan needs units moved it raises a flag the
# movement layer consumes, so nothing here links movement.
add_library(
    soi_formations
    STATIC
    formation/troop_role_registry.cpp
    formation/formation_doctrine.cpp
    formation/unit_layout.cpp
    formation/unit_layout_styles_generic.cpp
    formation/unit_layout_styles_rome.cpp
    formation/unit_layout_styles_carthage.cpp
    formation/unit_layout_styles_sepulcher.cpp
    formation/unit_layout_resolver.cpp
    formation/army_formation_planner.cpp
    formation/army_formation_plan.cpp
    formation/army_formation_members.cpp
    formation/formation_frame.cpp
    formation/formation_row_split.cpp
    formation/formation_footprint_claims.cpp
    formation/formation_slot_fitter.cpp
    formation/formation_slot_adjust.cpp
    formation/formation_seed.cpp
    formation/formation_silhouette_shapes.cpp
    formation/formation_battle_orders.cpp
    formation/army_formation_manoeuvre.cpp
    formation/formation_silhouette.cpp
    formation/formation_assignment.cpp
    formation/army_formation_registry.cpp
    formation/army_formation_codec.cpp
    formation/march_geometry.cpp
    formation/army_formation_march.cpp
    formation/army_formation_cohesion.cpp
    formation/army_formation_runtime.cpp
    formation/army_formation_service.cpp
    formation/formation_data_loader.cpp
    formation/unit_layout_state_system.cpp
    systems/cohort_system.cpp
    systems/combat_actions/combat_action_definition.cpp
    systems/combat_actions/weapon_trace_baked.cpp
    systems/combat_actions/weapon_trace_sampling.cpp
    systems/defensive_unit_layout_service.cpp
    systems/duel_spacing.cpp
    systems/formation_geometry_cache.cpp
    systems/formation_layout_definition.cpp
    systems/formation_layout_cache.cpp
    systems/formation_work_site.cpp
    systems/hill_footing.cpp
    systems/formation_spatial_anchors.cpp
    systems/formation_contact.cpp
    systems/formation_engagement.cpp
    systems/squad_service.cpp
    systems/combat_system/structure_combat.cpp
)
target_include_directories(soi_formations PUBLIC .)
target_link_libraries(soi_formations PUBLIC soi_units PRIVATE soi_navigation)

# ---- soi_movement: moving units and issuing them orders ----------------------
add_library(
    soi_movement
    STATIC
    systems/movement/order_service.cpp
    systems/movement/body_profile.cpp
    systems/movement/command_service.cpp
    systems/movement/company_arrival_system.cpp
    systems/movement/dark_portal_system.cpp
    systems/movement/route_follow_system.cpp
    systems/movement/route_follow_system_arrival.cpp
    systems/movement/route_follow_system_gate.cpp
    systems/movement/route_follow_system_progress.cpp
    systems/movement/route_follow_system_stall.cpp
    systems/movement/route_follow_system_steering.cpp
    systems/movement/movement_system.cpp
    systems/movement/movement_system_collision.cpp
    systems/movement/movement_system_duel_footwork.cpp
    systems/movement/movement_system_gates.cpp
    systems/movement/movement_system_heading.cpp
    systems/movement/movement_system_motor.cpp
    systems/movement/unit_traversal_layout_system.cpp
    systems/movement/hilltop_fit.cpp
    systems/movement/movement_pipeline.cpp
    systems/movement/movement_orders.cpp
    systems/movement/movement_orders_assignment.cpp
    systems/movement/movement_orders_group.cpp
    systems/movement/movement_orders_targets.cpp
    systems/movement/local_avoidance_system.cpp
    systems/movement/body_contact_system.cpp
    systems/movement/formation_move_dispatch_system.cpp
    systems/movement/queued_move_system.cpp
)
target_include_directories(soi_movement PUBLIC .)
target_link_libraries(soi_movement PUBLIC soi_formations)

# ---- soi_economy: production, gathering, delivery, capture, trade -----------
add_library(
    soi_economy
    STATIC
    systems/economy/build_site.cpp
    systems/economy/construction_cost_catalog.cpp
    systems/economy/production_service.cpp
    systems/economy/production_system.cpp
    systems/economy/production_system_approach.cpp
    systems/economy/production_system_builder.cpp
    systems/economy/production_system_builder_task.cpp
    systems/economy/production_system_construction.cpp
    systems/economy/production_system_food.cpp
    systems/economy/production_system_repair.cpp
    systems/economy/production_system_shared_site.cpp
    systems/economy/production_system_site_ghosts.cpp
    systems/economy/production_system_training.cpp
    systems/economy/recruitment_gate.cpp
    systems/economy/production_system_wall.cpp
    systems/economy/civilian_delivery_system.cpp
    systems/economy/civilian_reporting_system.cpp
    systems/economy/resource_delivery_system.cpp
    systems/economy/gather_loop_system.cpp
    systems/economy/farm_system.cpp
    systems/economy/food_targets.cpp
    systems/economy/capture_system.cpp
    systems/economy/marketplace_system.cpp
    systems/economy/nation_collapse_service.cpp
    systems/economy/nation_recruitment.cpp
    systems/economy/building_research.cpp
    systems/economy/nation_economy_system.cpp
)
target_include_directories(soi_economy PUBLIC .)
target_link_libraries(soi_economy PUBLIC engine_core PRIVATE soi_movement)

# ---- soi_combat: every way a unit hurts or heals another --------------------
add_library(
    soi_combat
    STATIC
    systems/combat_system.cpp
    systems/combat_system/combat_utils.cpp
    systems/combat_system/target_assignment.cpp
    systems/combat_system/target_rules.cpp
    systems/combat_system/structure_fire.cpp
    systems/combat_system/damage_application.cpp
    systems/combat_system/death_variant.cpp
    systems/combat_system/formation_casualties.cpp
    systems/combat_system/damage_processor.cpp
    systems/combat_system/combat_mode_processor.cpp
    systems/combat_system/formation_contact_processor.cpp
    systems/combat_system/formation_contact_fronts.cpp
    systems/combat_system/formation_combat_roles.cpp
    systems/combat_system/formation_soldier_walk.cpp
    systems/combat_system/formation_crowd.cpp
    systems/combat_system/formation_surround.cpp
    systems/combat_system/formation_reform_walk.cpp
    systems/combat_system/formation_slot_directive.cpp
    systems/combat_system/formation_terrain_constraint.cpp
    systems/combat_system/formation_structure_facade.cpp
    systems/combat_system/formation_presentation_publisher.cpp
    systems/combat_system/soldier_exchange.cpp
    systems/combat_system/auto_engagement.cpp
    systems/combat_system/engagement_trace.cpp
    systems/combat_system/threat_alert.cpp
    systems/combat_system/hit_feedback_processor.cpp
    systems/combat_system/combat_hit_resolver.cpp
    systems/combat_system/weapon_contact_marks.cpp
    systems/combat_system/combat_action_processor.cpp
    systems/combat_system/combat_action_predicates.cpp
    systems/combat_system/commander_signature_effects.cpp
    systems/combat_system/commander_root_motion.cpp
    systems/combat_system/authored_action_reaction.cpp
    systems/combat_system/action_contact_damage.cpp
    systems/combat_system/rts_melee_contact.cpp
    systems/combat_system/spear_brace_processor.cpp
    systems/combat_system/mounted_charge_processor.cpp
    systems/combat_system/combat_status_effect_processor.cpp
    systems/combat_system/field_defences.cpp
    systems/combat_system/combat_state_processor.cpp
    systems/combat_system/attack_processor.cpp
    systems/combat_system/iron_dragon_breath.cpp
    systems/combat_system/attack_control.cpp
    systems/combat_system/attack_chase.cpp
    systems/combat_system/scramble_after.cpp
    systems/combat_system/attack_eligibility.cpp
    systems/combat_system/attack_stat_modifiers.cpp
    systems/combat_system/arrow_volley.cpp
    systems/combat_system/melee_lock.cpp
    systems/combat_system/rts_commander_attack.cpp
    systems/combat_system/melee_exchange.cpp
    systems/combat_system/elephant_special_processor.cpp
    systems/combat_system/ridden_animal.cpp
    systems/combat_system/elephant_lane_run.cpp
    systems/combat_system/siege_special_processor.cpp
    systems/combat_actions/blow_step.cpp
    systems/combat_actions/body_impact.cpp
    systems/combat_actions/combat_action_events.cpp
    systems/combat_actions/combat_action_service.cpp
    systems/combat_actions/commander_combo.cpp
    systems/combat_actions/melee_intent_solver.cpp
    systems/combat_actions/projectile_release.cpp
    systems/combat_actions/weapon_trace.cpp
    systems/rpg_combat_system/commander_sight.cpp
    systems/rpg_combat_system/rpg_bow_aim.cpp
    systems/rpg_combat_system/rpg_bow_draw.cpp
    systems/rpg_combat_system/rpg_bow_shot.cpp
    systems/rpg_combat_system/body_wounds.cpp
    systems/rpg_combat_system/rpg_commander_damage.cpp
    systems/rpg_combat_system/rpg_damage_resolver.cpp
    systems/rpg_combat_system/rpg_combat_processor.cpp
    systems/rpg_combat_system/rpg_engagement_system.cpp
    systems/rpg_combat_system/rpg_targeting.cpp
    systems/patrol_system.cpp
    systems/order_resume_system.cpp
    systems/guard_system.cpp
    systems/skirmish_screen_system.cpp
    systems/engagement_slot_system.cpp
    systems/target_commitment_system.cpp
    systems/attack_range.cpp
    systems/attack_targeting.cpp
    systems/target_focus.cpp
    systems/arrow_system.cpp
    systems/arrow_visual_profile.cpp
    systems/combat_status_effect_system.cpp
    systems/projectile_system.cpp
    systems/projectile_checkpoint.cpp
    systems/arrow_projectile.cpp
    systems/stone_projectile.cpp
    systems/commander_system.cpp
    systems/duel/duel_tactics.cpp
    systems/duel/duellist_system.cpp
    systems/commander_equipment.cpp
    systems/healing_rules.cpp
    systems/healing_system.cpp
    systems/healing_beam.cpp
    systems/healing_beam_system.cpp
    systems/stamina_system.cpp
)
target_include_directories(soi_combat PUBLIC .)
target_link_libraries(soi_combat PUBLIC engine_core PRIVATE soi_economy)

# ---- soi_wildlife: the ambient creatures -------------------------------------
add_library(
    soi_wildlife
    STATIC
    wildlife/wildlife_terrain_probe.cpp
    wildlife/wildlife_threats.cpp
    wildlife/bird_flock.cpp
    wildlife/wildlife_system.cpp
    wildlife/wildlife_census.cpp
    wildlife/wildlife_nature_actions.cpp
    wildlife/wildlife_persistence.cpp
    wildlife/wildlife_predation.cpp
    wildlife/wildlife_spawner.cpp
    wildlife/nature_ai.cpp
)
target_include_directories(soi_wildlife PUBLIC .)
target_link_libraries(soi_wildlife PUBLIC engine_core PRIVATE soi_combat)

# ---- game_sim: the session and the systems that compose a match --------------
#
# The top of the kernel: the session context that owns every per-match service,
# the command pipeline that every order -- player, AI, script -- goes through,
# and the systems that are about the match rather than any one domain. It links
# everything below, so `game_sim` still means "the whole simulation kernel".
#
# It deliberately does NOT link scene_core or render_gl. Headless balance runs,
# deterministic replay and a dedicated server all consume this target alone.
# Nor does it contain the AI, the mission and campaign loaders, the save stack
# or the system composition root: those are separate targets below, stacked on
# top of this one, so the kernel cannot call into them.
add_library(
    game_sim
    STATIC
    commander/commander_abilities.cpp
    commander/commander_body_facing.cpp
    commander/commander_defence.cpp
    commander/commander_entity_access.cpp
    commander/commander_handoff.cpp
    commander/commander_input_port.cpp
    commander/commander_jump.cpp
    commander/commander_boating.cpp
    commander/commander_riding.cpp
    commander/wagon_hail.cpp
    commander/commander_latency_probe.cpp
    commander/commander_locomotion.cpp
    commander/commander_lunge.cpp
    commander/commander_motor.cpp
    commander/commander_traversal.cpp
    commander/rampage_system.cpp
    commander/scramble_system.cpp
    commander/commander_primary_scan.cpp
    commander/commander_runtime.cpp
    commander/commander_strike.cpp
    commander/commander_targeting.cpp
    commander/commander_tick_trace.cpp
    commander/commander_trace_json.cpp
    command/command.cpp
    command/command_codec.cpp
    command/command_log.cpp
    command/commander_input.cpp
    command/command_dispatcher.cpp
    command/command_unit_orders.cpp
    command/command_worker_orders.cpp
    command/command_alliance_orders.cpp
    command/command_queue.cpp
    command/command_system.cpp
    command/command_validator.cpp
    command/json_u64.cpp
    command/log_format.cpp
    command/replay.cpp
    command/replay_runtime.cpp
    map/match_loader.cpp
    map/skirmish_camp_start.cpp
    map/skirmish_roster.cpp
    systems/forest_cover_system.cpp
    systems/ford_system.cpp
    session/map_session.cpp
    session/session_context.cpp
    systems/alliance_board.cpp
    session/session_snapshot.cpp
    session/world_digest.cpp
    systems/default_content.cpp
    systems/dismantle_system.cpp
    systems/interaction_targeting.cpp
    systems/structure_placement_service.cpp
    systems/wall_plan_service.cpp
    systems/cleanup_system.cpp
    systems/gate_system.cpp
    systems/siege_tower_system.cpp
    systems/wall_garrison.cpp
    systems/wall_walk_system.cpp
    systems/home_system.cpp
    systems/town_growth_system.cpp
    systems/rain_manager.cpp
    session/selection_service.cpp
    systems/settlement_life_system.cpp
    systems/showcase_routine_system.cpp
    systems/cursed_gold_vein_system.cpp
    systems/rockfall_system.cpp
    systems/commander_loot_system.cpp
    systems/commander_market.cpp
    systems/raft_system.cpp
    systems/saddle_horse_system.cpp
    systems/vessel_system.cpp
    systems/undead_awakening_system.cpp
    systems/undead_guardians.cpp
    systems/undead_shrine.cpp
    systems/undead_zone_music.cpp
    systems/undead_zone_persistence.cpp
    systems/victory_service.cpp
    systems/victory_rule_builder.cpp
    systems/victory_rule_traits.cpp
    # Rebuilding the registries that are derived from world contents rather than
    # stored with them. It was in app/persistence, which meant the mission code
    # that needs it depended on the client -- the one edge that kept
    # app/mission/ out of game/. It is not in the save stack either: a mission
    # setup needs it and never touches a save file.
    systems/world_restore.cpp
)

target_include_directories(game_sim PUBLIC . ${CMAKE_SOURCE_DIR})
target_link_libraries(game_sim PUBLIC soi_wildlife soi_combat soi_economy soi_movement)

# The replay header identifies the build that can play the command log.
# Floating-point settings can differ across targets built from the same revision.
find_package(Git QUIET)
set(SOI_SIMULATION_REV "unknown")
if(GIT_FOUND)
    execute_process(
        COMMAND ${GIT_EXECUTABLE} rev-parse --short=12 HEAD
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
        OUTPUT_VARIABLE SOI_GIT_REV
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
    )
    if(SOI_GIT_REV)
        set(SOI_SIMULATION_REV "${SOI_GIT_REV}")
    endif()
endif()
if(MSVC OR CMAKE_BUILD_TYPE STREQUAL "Debug")
    set(SOI_FP_MODE "precise")
else()
    set(SOI_FP_MODE "fast-math-finite-checks")
endif()
string(
    SHA256 SOI_SIMULATION_FLAGS_HASH
    "${CMAKE_CXX_FLAGS}|${CMAKE_CXX_FLAGS_DEBUG}|${CMAKE_CXX_FLAGS_RELEASE}|${CMAKE_CXX_FLAGS_RELWITHDEBINFO}|${CMAKE_CXX_FLAGS_MINSIZEREL}|${CMAKE_OSX_ARCHITECTURES}|${CMAKE_INTERPROCEDURAL_OPTIMIZATION}"
)
string(SUBSTRING "${SOI_SIMULATION_FLAGS_HASH}" 0 12 SOI_SIMULATION_FLAGS_HASH)
string(
    CONCAT SOI_SIMULATION_BUILD_ID
    "${SOI_SIMULATION_REV}-${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}-"
    "${CMAKE_CXX_COMPILER_ID}-${CMAKE_CXX_COMPILER_VERSION}-${SOI_FP_MODE}-$<CONFIG>-"
    "Qt${Qt6_VERSION}-${SOI_SIMULATION_FLAGS_HASH}"
)
# Keep the per-commit ID with replay file I/O. SessionContext also runs in
# build tools such as bpat_baker, which only need replay_runtime.cpp. Linking
# the ID into that executable would invalidate the bake on every commit.
set_property(
    SOURCE command/replay.cpp
    APPEND
    PROPERTY COMPILE_DEFINITIONS SOI_SIMULATION_BUILD_ID="${SOI_SIMULATION_BUILD_ID}"
)

# engine_core once linked game_sim as well, in a declared cycle.
#
# core/world.cpp called the owner, building-collision and troop-count
# registries; core/serialization.cpp called terrain, the terrain service and the
# formation registry. Both archives genuinely needed each other, resolution
# depended on which one the linker reached first, and persistence_tests failed
# under Ninja/Debug while Make/Release linked.
#
# None of it was the ECS's work:
#
#   * the ownership queries became Game::Systems::allied_units and friends
#     (game/systems/owner_queries.h);
#   * releasing a destroyed building's footprint became an entity-destroyed
#     observer that SessionContext installs -- World already had the mechanism;
#   * serialization moved to soi_persistence, which is what it always was.
#
# The same shape came back once more when the registries were split from the
# session: their `instance()` accessors were defined in game/session/, so the
# registries archive needed the session archive to link. The accessors now
# resolve through game/core/ambient_session.h, a leaf the session fills in.
# `nm -u` on any archive below game_sim names nothing from the archives above.

# ---------------------------------------------------------------------------
# Domains stacked on the kernel.
#
# None of these is reachable from `game_sim`: the kernel does not include a
# single one of their headers, and does not link them, so the day a kernel file
# calls the AI or the save stack, the kernel stops linking.
#
# They stack, they do not interleave:
#
#     game_sim  <-  soi_campaign  <-  soi_missions
#           ^-----  soi_persistence
#           ^-----  soi_ai  <-  soi_runtime
#           ^-----  game_view
# ---------------------------------------------------------------------------

# The strategic world: regions, sites, routes, armies, supply and the campaign
# chronology above any one battlefield. Pure data and graph queries on Qt Core;
# it names nothing in the simulation, so the editor, the content validator and
# any campaign layer can read it without a match. See docs/WORLD_AND_MISSIONS.md.
add_library(
    soi_strategic
    STATIC
    strategic/strategic_types.cpp
    strategic/strategic_world.cpp
    strategic/strategic_geometry.cpp
    strategic/strategic_json.cpp
    strategic/strategic_json_format.cpp
    strategic/strategic_graph.cpp
    strategic/strategic_supply.cpp
    strategic/strategic_events.cpp
    strategic/strategic_encounter.cpp
    strategic/strategic_validation.cpp
    strategic/strategic_map_checks.cpp
    strategic/strategic_campaign_checks.cpp
    strategic/strategic_assets.cpp
)
target_include_directories(soi_strategic PUBLIC .)
target_link_libraries(soi_strategic PUBLIC Qt${QT_VERSION_MAJOR}::Core)
# Fast math can replace division by the rounding scale with a reciprocal
# multiply. Keep canonical JSON and definition fingerprints build-independent.
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    set_property(SOURCE strategic/strategic_json.cpp APPEND PROPERTY COMPILE_OPTIONS -fno-fast-math)
endif()
# GCC 11 crashes in its register allocator during the editor's LTO link
# for parse_region. Compile just the JSON reader to native code up front.
if(
    CMAKE_CXX_COMPILER_ID STREQUAL "GNU"
    AND CMAKE_CXX_COMPILER_VERSION MATCHES "^11[.]"
    AND CMAKE_INTERPROCEDURAL_OPTIMIZATION
)
    set_property(SOURCE strategic/strategic_json.cpp APPEND PROPERTY COMPILE_OPTIONS -fno-lto)
endif()
# The shared precompiled header pulls in QtGui; this library links Core only.
set_target_properties(soi_strategic PROPERTIES DISABLE_PRECOMPILE_HEADERS ON)

# The campaign definition: which missions exist, in what order, and what a
# province is worth. Read before a match starts and by the save database, never
# during one.
add_library(soi_campaign STATIC map/campaign_loader.cpp)
target_include_directories(soi_campaign PUBLIC .)
target_link_libraries(soi_campaign PUBLIC game_sim)

# ---- soi_missions: reading mission content ------------------------------------
#
# The mission file, its victory rules, its wave archetypes, the catalogue that
# indexes maps, missions and campaigns together, the commander each side is
# given, and the view of a definition the menus read. The catalogue is what
# makes this depend on soi_campaign.
#
# It links no AI and no save database on purpose. Reading a mission must not
# require a match to be running or a save slot to exist, and this link line is
# what says so -- see the campaign_tests comment in tests/CMakeLists.txt.
add_library(
    soi_missions
    STATIC
    map/commander_message_grammar.cpp
    map/mission_loader.cpp
    mods/loader/mod_registry.cpp
    mods/loader/package_loader.cpp
    map/mission_stage_tracker.cpp
    map/mission_victory_rules.cpp
    map/wave_archetype_catalog.cpp
    map/map_catalog.cpp
    map/mission_catalog.cpp
    mission/commander_voice_bank.cpp
    mission/difficulty_profile.cpp
    mission/mission_commander_setup.cpp
    mission/mission_definition_view.cpp
    mission/tutorial_director.cpp
    mission/tutorial_step_text.cpp
    mission/tutorial_step_coaching.cpp
)
target_include_directories(soi_missions PUBLIC .)
target_compile_definitions(
    soi_missions
    PRIVATE SOI_MOD_ENGINE="${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}"
)
target_link_libraries(soi_missions PUBLIC game_sim soi_campaign)
# TutorialDirector reports step changes with signals.
set_target_properties(soi_missions PROPERTIES AUTOMOC ON)

# The save stack: what a snapshot contains, how it is encoded, and the SQL
# database it lands in. It reads the campaign to record progress.
#
# Nothing in the kernel may reach back into this. A save is written *about* the
# simulation, not *by* it.
add_library(
    soi_persistence
    STATIC
    save/snapshot_contract.cpp
    # Serialization used to sit in engine_core. It writes the owner registry,
    # the formation registry and the terrain into a save file, so having it
    # there meant the ECS core reached into three gameplay modules -- most of
    # what made engine_core and game_sim a declared static-library cycle. It was
    # never the ECS's job: nothing in game/core/ calls it.
    save/serialization.cpp
    save/replay_checkpoint.cpp
    save/component_checkpoint_codec.cpp
    save/component_core_codec.cpp
    save/component_combat_codec.cpp
    save/component_ability_codec.cpp
    save/component_status_codec.cpp
    save/component_commander_codec.cpp
    save/component_economy_codec.cpp
    save/component_structures_codec.cpp
    save/terrain_codec.cpp
    save/terrain_biome_codec.cpp
    systems/persistence/save_format.cpp
    systems/persistence/save_validation.cpp
    systems/persistence/save_load_service.cpp
    systems/persistence/save_storage.cpp
    systems/persistence/save_schema.cpp
    systems/persistence/save_slots.cpp
    systems/persistence/save_campaign_progress.cpp
    systems/persistence/save_campaign_armoury.cpp
    systems/persistence/save_campaign_catalog.cpp
)
target_include_directories(soi_persistence PUBLIC .)
# The save database is the only thing in the simulation stack that speaks SQL.
target_link_libraries(soi_persistence PUBLIC Qt${QT_VERSION_MAJOR}::Sql game_sim soi_campaign)

# The computer opponent. It reads a snapshot of the world and emits commands
# through the same queue a player's clicks go through, which is why it can sit
# strictly above the kernel: it has no privileged entry point.
add_library(
    soi_ai
    STATIC
    systems/ai_system.cpp
    systems/ai_system/ai_command_applier.cpp
    systems/ai_system/ai_command_filter.cpp
    systems/ai_system/ai_base_manager.cpp
    systems/ai_system/ai_snapshot_builder.cpp
    systems/ai_system/ai_reasoner.cpp
    systems/ai_system/ai_context_census.cpp
    systems/ai_system/ai_doctrine_rules.cpp
    systems/ai_system/ai_expansion_planner.cpp
    systems/ai_system/ai_force_assignment.cpp
    systems/ai_system/ai_macro_targets.cpp
    systems/ai_system/ai_executor.cpp
    systems/ai_system/ai_worker.cpp
    systems/ai_system/ai_formation.cpp
    systems/ai_system/ai_tactical.cpp
    systems/ai_system/ai_strategy.cpp
    systems/ai_system/ai_commander_doctrine.cpp
    systems/ai_system/ai_doctrine_catalog.cpp
    systems/ai_system/ai_attack_wave.cpp
    systems/ai_system/ai_stall_recovery.cpp
    systems/ai_system/ai_settlement_frame.cpp
    systems/ai_system/behaviors/production_behavior.cpp
    systems/ai_system/behaviors/gather_behavior.cpp
    systems/ai_system/behaviors/harass_behavior.cpp
    systems/ai_system/behaviors/ally_aid_behavior.cpp
    systems/ai_system/ai_tribute.cpp
    systems/ai_system/behaviors/assault_behavior.cpp
    systems/ai_system/behaviors/attack_behavior.cpp
    systems/ai_system/behaviors/local_engagement_behavior.cpp
    systems/ai_system/behaviors/defend_behavior.cpp
    systems/ai_system/behaviors/retreat_behavior.cpp
    systems/ai_system/behaviors/expand_behavior.cpp
    systems/ai_system/behaviors/gold_vein_behavior.cpp
    systems/ai_system/behaviors/sepulcher_expedition_behavior.cpp
    systems/ai_system/behaviors/garrison_behavior.cpp
    systems/ai_system/behaviors/rampart_behavior.cpp
    systems/ai_system/behaviors/builder_behavior.cpp
    systems/ai_system/behaviors/builder_affordability.cpp
    systems/ai_system/behaviors/builder_catalog.cpp
    systems/ai_system/behaviors/builder_gather_crew.cpp
    systems/ai_system/behaviors/builder_intent.cpp
    systems/ai_system/behaviors/builder_ledger.cpp
    systems/ai_system/behaviors/builder_orders.cpp
    systems/ai_system/behaviors/builder_pool.cpp
    systems/ai_system/behaviors/builder_site_geometry.cpp
    systems/ai_system/behaviors/builder_site_planner.cpp
    systems/ai_system/behaviors/builder_stall_watch.cpp
    systems/ai_system/behaviors/builder_town_plan.cpp
    systems/ai_system/behaviors/economy_behavior.cpp
    systems/ai_system/behaviors/mercenary_behavior.cpp
    systems/ai_system/behaviors/squad_discipline_behavior.cpp
    systems/ai_system/behaviors/commander_behavior.cpp
)
target_include_directories(soi_ai PUBLIC .)
target_link_libraries(soi_ai PUBLIC game_sim)

# ---- soi_mission_runtime: running a mission in a live world -------------------
#
# Spawning the forces a definition names, configuring its AI opponents, building
# and firing its attack waves, and recording campaign progress.
#
# This was app/mission/ until the layering audit. Nothing in it names a
# renderer, a camera, a QML type or a view model: it is world manipulation, and
# the two edges that held it behind the client boundary were a HUD counter
# struct it wrote directly and the registry rebuild in app/persistence. Both
# were inverted first, so the move needed no new abstraction.
#
# soi_persistence because a campaign records which missions are complete, and
# soi_ai because a definition names its opponents with a strategy and a
# personality. Neither names a mission, so both edges are one-way.
add_library(
    soi_mission_runtime
    STATIC
    mission/campaign_manager.cpp
    mission/campaign_mission_index.cpp
    mission/commander_message_director.cpp
    mission/commander_speaker_roster.cpp
    mission/commander_voice_observer.cpp
    mission/difficulty_forces.cpp
    mission/mission_companions.cpp
    mission/mission_convoy.cpp
    mission/led_commander.cpp
    mission/mission_errands.cpp
    mission/mission_evacuation.cpp
    mission/mission_haunting.cpp
    mission/sepulcher_watch.cpp
    mission/mission_setup_coordinator.cpp
    mission/mission_wave_director.cpp
    mission/mission_wave_runtime.cpp
    mission/mission_waves.cpp
    mission/skirmish_setup.cpp
    mission/spawn_placement.cpp
)
target_include_directories(soi_mission_runtime PUBLIC .)
target_link_libraries(
    soi_mission_runtime
    PUBLIC soi_missions soi_persistence soi_ai accessibility_runtime
)
# CampaignManager reports campaign and mission changes with signals.
set_target_properties(soi_mission_runtime PROPERTIES AUTOMOC ON)

# The composition root for the ECS systems: which systems a running match owns
# and in what order they tick, plus the headless capture harness that drives
# them.
#
# This is the one place that legitimately knows about every system including the
# AI, and it is the reason `soi_ai` could be lifted out at all -- these two files
# were the kernel's only route into it. They belong above the things they
# assemble, not beside them.
add_library(soi_runtime STATIC systems/runtime_system_registry.cpp systems/battlefield_capture.cpp)
target_include_directories(soi_runtime PUBLIC .)
target_link_libraries(soi_runtime PUBLIC game_sim soi_ai)

# ---- soi_net: matches between processes ------------------------------------
#
# The wire protocol, the TCP transport, the lobby and the two sides of a
# lockstep match. soi_persistence because a returning player is sent a
# checkpoint.
add_library(
    soi_net
    STATIC
    net/guest_session.cpp
    net/host_session.cpp
    net/link.cpp
    net/lobby.cpp
    net/lobby_builder.cpp
    net/match.cpp
    net/protocol.cpp
    net/tcp_link.cpp
)
target_include_directories(soi_net PUBLIC .)
target_link_libraries(soi_net PUBLIC game_sim soi_persistence Qt${QT_VERSION_MAJOR}::Network)

# ---- game_view: the render bridge --------------------------------------------
#
# Presentation-facing gameplay services: the ones that need a camera to do their
# job -- unprojecting a click, framing the minimap, writing the camera into a
# save. They consume the kernel; the kernel never consumes them, and neither
# does render_gl.
#
# The sources were spread across game/view/, five loose files in game/systems/
# and game/map/minimap/, so the only place the module was visible as one thing
# was this list and a hand-kept set in tests/architecture/layering_test.cpp.
# They are one directory now, named after the module -- which is also the name
# scripts/module_rules.json and docs/ARCHITECTURE.md already used for it.
add_library(
    game_view
    STATIC
    render_bridge/selection_controller.cpp
    render_bridge/camera_controller.cpp
    render_bridge/camera_follow_system.cpp
    render_bridge/camera_service.cpp
    render_bridge/picking_service.cpp
    render_bridge/game_state_serializer.cpp
    render_bridge/minimap/minimap_generator.cpp
    render_bridge/minimap/minimap_land.cpp
    render_bridge/minimap/minimap_marks.cpp
    render_bridge/minimap/minimap_raster.cpp
    render_bridge/minimap/map_preview_generator.cpp
    render_bridge/minimap/minimap_fog_compositor.cpp
    render_bridge/minimap/unit_layer.cpp
    render_bridge/minimap/camera_viewport_layer.cpp
)

target_include_directories(game_view PUBLIC .)
target_link_libraries(game_view PUBLIC game_sim scene_core)

# Compatibility facade for consumers that just want "all of gameplay". New
# targets should depend on the specific domains they use so the boundary keeps
# meaning something: linking this pulls the AI and the save stack into a binary
# that may want neither.
add_library(game_systems INTERFACE)
target_link_libraries(
    game_systems
    INTERFACE
        game_sim
        game_view
        soi_ai
        soi_runtime
        soi_missions
        soi_mission_runtime
        soi_campaign
        soi_persistence
)

# The names the architecture is described by, mapped onto the targets that
# already carried those responsibilities before the split. Aliases rather than
# renames: `engine_core` and `game_sim` are spelled out in a dozen CMakeLists,
# in docs/ARCHITECTURE.md and in the tests that read it, and churning all of
# that would buy no enforcement. New code may use either spelling.
add_library(soi_components ALIAS engine_core)
add_library(soi_simulation ALIAS game_sim)
add_library(soi_render_bridge ALIAS game_view)

add_subdirectory(audio)
