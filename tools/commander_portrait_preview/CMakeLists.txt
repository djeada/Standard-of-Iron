add_executable(commander_portrait_preview main.cpp)

target_link_libraries(
    commander_portrait_preview
    PRIVATE
        soi_commander_portrait
        render_gl
        engine_core
        game_sim
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Gui
        Qt${QT_VERSION_MAJOR}::OpenGL
)

target_include_directories(commander_portrait_preview PRIVATE ${CMAKE_SOURCE_DIR})

set_target_properties(
    commander_portrait_preview
    PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
