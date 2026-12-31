# render_gl static library. One source list per layer folder, lowest first;
# the order is the one scripts/check-render-layers.py enforces.
include(${CMAKE_CURRENT_SOURCE_DIR}/sources_profiling.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/sources_gl.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/sources_geom.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/sources_frame.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/sources_cache.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/sources_backend.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/sources_ground.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/sources_creature.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/sources_equipment.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/sources_entity.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/sources_overlay.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/sources_scene.cmake)

# The CPU triangle rasteriser, on its own because it has no dependency on
# anything -- not GL, not the scene, not the game. Three preview tools and the
# software backend all draw through it.
#
# It is a target rather than a source file the tools each list because
# humanoid_preview did exactly that: it compiled software_rasterizer.cpp into
# itself to avoid dragging in GL, and so reviewed poses through a second copy of
# the rasteriser that no shipped binary contains.
add_library(soi_software_raster STATIC software/software_rasterizer.cpp)
target_include_directories(soi_software_raster PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(
    soi_software_raster
    PUBLIC Qt${QT_VERSION_MAJOR}::Core Qt${QT_VERSION_MAJOR}::Gui
)

add_library(soi_mesh_packs STATIC ${RENDER_MESH_PACK_SOURCES})
target_include_directories(soi_mesh_packs PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(
    soi_mesh_packs
    PUBLIC Qt${QT_VERSION_MAJOR}::Core Qt${QT_VERSION_MAJOR}::Gui animation_core
    PRIVATE soi_meshoptimizer
)
# Baking weighs every edge of every model, so this is optimised in Debug too. The
# results are the same to the bit. -finline takes back Debug's -fno-inline.
if(NOT MSVC)
    target_compile_options(
        soi_mesh_packs
        PRIVATE $<$<CONFIG:Debug>:-O2> $<$<CONFIG:Debug>:-finline>
    )
endif()

add_library(
    render_gl
    STATIC
    ${RENDER_PROFILING_SOURCES}
    ${RENDER_GL_SOURCES}
    ${RENDER_GEOM_SOURCES}
    ${RENDER_FRAME_SOURCES}
    ${RENDER_CACHE_SOURCES}
    ${RENDER_BACKEND_SOURCES}
    ${RENDER_GROUND_SOURCES}
    ${RENDER_CREATURE_SOURCES}
    ${RENDER_EQUIPMENT_SOURCES}
    ${RENDER_ENTITY_SOURCES}
    ${RENDER_OVERLAY_SOURCES}
    ${RENDER_SCENE_SOURCES}
)

target_include_directories(render_gl PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(
    render_gl
    PUBLIC
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Gui
        Qt${QT_VERSION_MAJOR}::OpenGL
        ${OPENGL_LIBRARIES}
        engine_core
        animation_core
        scene_core
        soi_mesh_packs
        soi_software_raster
    PRIVATE soi_meshoptimizer
)

# The name docs/ARCHITECTURE.md gives this layer. See the alias note in
# game/CMakeLists.txt.
add_library(soi_render_gl ALIAS render_gl)

# The first dragon draw samples the skin field for four mesh resolutions.
# Inline its vector arithmetic in Debug, as for the other mesh bakers. The
# precompiled header uses different optimization flags from this one file.
if(CMAKE_BUILD_TYPE STREQUAL "Debug" AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang" AND NOT MSVC)
    set_source_files_properties(
        creature/organic_skin.cpp
        PROPERTIES COMPILE_OPTIONS "-O2;-finline" SKIP_PRECOMPILE_HEADERS ON
    )
endif()

# The baker and the catalog check link the same geometry into different
# executables. Reassociating a transform changes the low bits of a corner,
# which can change the triangles retained by the detail reducer. Compile the
# building mesh pipeline once, with the same arithmetic for both consumers.
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang" AND NOT MSVC AND NOT CMAKE_BUILD_TYPE STREQUAL "Debug")
    set_source_files_properties(
        cache/static_building_batch.cpp
        entity/building_archetype_desc.cpp
        entity/building_blocks.cpp
        entity/building_decay.cpp
        frame/render_archetype.cpp
        geom/transforms.cpp
        geom/detail_build.cpp
        geom/detail_corners.cpp
        geom/detail_facets.cpp
        PROPERTIES COMPILE_OPTIONS "-fno-lto;-fno-fast-math" SKIP_PRECOMPILE_HEADERS ON
    )
endif()

# Bake recipes: how a species' animation assets are produced from its source
# asset. Deliberately a separate library so the game executable never links the
# source-clip samplers or the bake clip tables — drawing a creature must not
# require knowing how it was built. Only the baker (and preview tools that
# regenerate assets) may link this.
add_library(
    creature_bake
    STATIC
    ${CMAKE_CURRENT_SOURCE_DIR}/creature/horse/horse_bake_recipe.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/creature/elephant/elephant_bake_recipe.cpp
)
target_include_directories(creature_bake PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(creature_bake PUBLIC render_gl)

# The sculptor behind the carved props. The game never links it: it loads what
# tools/prop_baker made with it.
include(${CMAKE_CURRENT_SOURCE_DIR}/sources_sculpt.cmake)
add_library(prop_sculptor STATIC ${RENDER_SCULPT_SOURCES})
target_include_directories(prop_sculptor PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(
    prop_sculptor
    PUBLIC Qt${QT_VERSION_MAJOR}::Core Qt${QT_VERSION_MAJOR}::Gui
    PRIVATE soi_meshoptimizer
)
# Carving evaluates a field millions of times. As for soi_mesh_packs, undo
# Debug's -fno-inline so -O2 can inline the small field and vector operations.
if(NOT MSVC)
    target_compile_options(
        prop_sculptor
        PRIVATE -O2 $<$<CONFIG:Debug>:-finline> -fno-math-errno -fno-trapping-math
    )
endif()

# Optimization flags for render hot paths. Distribution builds must not use
# -march=native: that would make the artifact depend on the CI runner's CPU.
if(CMAKE_BUILD_TYPE STREQUAL "Release" OR CMAKE_BUILD_TYPE STREQUAL "RelWithDebInfo")
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(render_gl PRIVATE -fno-math-errno -fno-trapping-math)
    endif()
endif()
