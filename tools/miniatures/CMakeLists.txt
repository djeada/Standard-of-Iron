# The game ships the pictures. Only build the photographer on request.
add_executable(miniatures EXCLUDE_FROM_ALL main.cpp cast.cpp goods.cpp picture.cpp)

target_link_libraries(
    miniatures
    PRIVATE
        soi_runtime
        render_gl
        engine_core
        game_sim
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Gui
        Qt${QT_VERSION_MAJOR}::OpenGL
)

target_include_directories(miniatures PRIVATE ${CMAKE_SOURCE_DIR})

set_target_properties(miniatures PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
