# render/cache: baked static meshes and attachment specs. See scripts/check-render-layers.py.
set(RENDER_CACHE_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/cache/building_occlusion.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cache/static_attachment_spec.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cache/static_building_batch.cpp
)

# The packs models lie in, from the coarser versions made of them to the file. The game
# reads them and tools/prop_baker writes one, without anything else of the renderer.
set(RENDER_MESH_PACK_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/cache/merged_mesh.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cache/mesh_pack.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cache/static_mesh_pack.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/geom/detail_build.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/geom/detail_corners.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/geom/detail_facets.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/geom/detail_moving.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/geom/detail_surface.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/geom/far_figure.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/geom/rigged_detail.cpp
)
