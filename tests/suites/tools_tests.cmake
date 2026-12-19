# ---- tools_tests -------------------------------------------------------
# The map editor and the balance runner. Neither needs a
# renderer, so this binary links neither render_gl nor game_view -- an editor
# change that starts reaching for the scene graph fails here.
add_executable(
    tools_tests
    tools/map_editor_map_data_test.cpp
    tools/map_editor_mission_data_test.cpp
    tools/map_editor_canvas_transform_test.cpp
    tools/map_editor_canvas_input_test.cpp
    tools/map_editor_canvas_geometry_test.cpp
    tools/map_editor_wall_geometry_test.cpp
    tools/map_editor_element_ops_test.cpp
    tools/map_editor_wildlife_test.cpp
    tools/map_editor_json_schema_test.cpp
    tools/map_editor_commander_preview_test.cpp
    tools/map_editor_tool_catalog_test.cpp
    tools/map_editor_element_edit_json_test.cpp
    tools/map_editor_generator_client_test.cpp
    tools/map_editor_generated_document_test.cpp
    tools/map_editor_generator_e2e_test.cpp
    tools/hill_projection_model_test.cpp
    tools/balance_sim_test.cpp
    tools/campaign_film_spec_test.cpp
    tools/map_editor_world_document_test.cpp
    tools/map_editor_workspace_test.cpp
    tools/map_editor_road_network_test.cpp
    tools/map_editor_playtest_test.cpp
    tools/map_editor_player_export_test.cpp
    tools/map_editor_recovery_test.cpp
    tools/map_editor_problems_test.cpp
    tools/map_editor_objects_test.cpp
    tools/map_editor_map_diff_test.cpp
    tools/map_editor_walkability_test.cpp
    tools/map_editor_lossless_save_test.cpp
    tools/map_editor_town_ops_test.cpp
    tools/map_editor_world_backdrop_test.cpp
    widget_main.cpp
)
target_link_libraries(
    tools_tests
    PRIVATE
        GTest::gtest
        GTest::gmock
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Gui
        Qt${QT_VERSION_MAJOR}::Widgets
        engine_core
        game_sim
        map_editor_widgets
        balance_sim_harness
        campaign_film_core
)
soi_register_test_binary(tools_tests)
if(TARGET bake_creature_assets)
    add_dependencies(tools_tests bake_creature_assets)
endif()
