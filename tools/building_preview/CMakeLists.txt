add_executable(building_preview main.cpp)

target_link_libraries(
    building_preview
    PRIVATE render_gl engine_core game_sim Qt${QT_VERSION_MAJOR}::Core Qt${QT_VERSION_MAJOR}::Gui
)

target_include_directories(building_preview PRIVATE ${CMAKE_SOURCE_DIR})

set_target_properties(
    building_preview
    PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

# Package just the GLSL tree. An art preview must work before the main game
# has baked its creature packs or staged any other runtime assets.
file(
    GLOB_RECURSE preview_shaders
    CONFIGURE_DEPENDS
    "${CMAKE_SOURCE_DIR}/assets/shaders/*.vert"
    "${CMAKE_SOURCE_DIR}/assets/shaders/*.frag"
    "${CMAKE_SOURCE_DIR}/assets/shaders/*.glsl"
)
qt_add_resources(
    building_preview
    "building_preview_shaders"
    PREFIX "/"
    BASE "${CMAKE_SOURCE_DIR}"
    FILES ${preview_shaders}
)
