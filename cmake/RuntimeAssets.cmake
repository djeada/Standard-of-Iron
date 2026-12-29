# What a player receives. `cmake --install` with no component argument
# produces the game, its map editor and the content they load -- notably the
# music and ambience, which are deliberately not embedded in the executable.
install(TARGETS standard_of_iron RUNTIME DESTINATION . BUNDLE DESTINATION . COMPONENT runtime)
if(APPLE)
    set(_soi_tools_destination "standard_of_iron.app/Contents/MacOS")
    set(_soi_help_destination "standard_of_iron.app/Contents/Resources")
else()
    set(_soi_tools_destination ".")
    set(_soi_help_destination ".")
endif()
install(TARGETS map_editor RUNTIME DESTINATION "${_soi_tools_destination}" COMPONENT runtime)
install(
    FILES LICENSE THIRD_PARTY_LICENSES.md docs/MAP_EDITOR.md
    DESTINATION "${_soi_help_destination}"
    COMPONENT runtime
)
install(DIRECTORY assets/ DESTINATION assets COMPONENT runtime)

# The packagers also need the images registered outside assets.qrc. Use the
# same lists as the executable, including an empty campaign list when disabled.
set(_soi_embedded_files ${GENERATED_CAMPAIGN_MAP_RESOURCES})
foreach(_picture IN LISTS SOI_WALL_PICTURES)
    file(RELATIVE_PATH _relative "${CMAKE_CURRENT_SOURCE_DIR}" "${_picture}")
    list(APPEND _soi_embedded_files "${_relative}")
endforeach()
string(JOIN "\n" _soi_embedded_paths ${_soi_embedded_files})
file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/embedded-assets.txt" CONTENT "${_soi_embedded_paths}\n")

soi_require_baked_assets(standard_of_iron)

# Stage assets next to the binary for dev runs.
#
# The runtime resolves ":/assets/..." against the filesystem before the Qt
# resource system, so this staged copy -- not the repo tree, and not the qrc --
# is what a dev build actually reads. It used to be a bare configure-time
# `file(COPY)`, which meant editing a shader or a map and rebuilding changed
# nothing at all until someone happened to re-run CMake. Staging on every build
# makes an edit take effect when you build, which is the only behaviour anyone
# expects.
file(
    GLOB_RECURSE SOI_RUNTIME_ASSET_SOURCES
    CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/*"
)
# The baker updates these files in bin/assets. Exclude them from the copy so
# source-tree copies cannot overwrite a cache restored for this build.
set(_soi_creature_bake_outputs "assets/creatures/.*[.](bpat|bprm)$")
set(_soi_mesh_bake_outputs "assets/meshes/.*[.](smpk|rmpk)$")
list(FILTER SOI_RUNTIME_ASSET_SOURCES EXCLUDE REGEX "${_soi_creature_bake_outputs}")
list(FILTER SOI_RUNTIME_ASSET_SOURCES EXCLUDE REGEX "${_soi_mesh_bake_outputs}")
# The shaders and the code that feeds them have to come from the same build: a game from
# before a change draws soldiers in the wrong colors with the shaders from after it.
# So the game gets its shaders in the step that replaces the game itself, not minutes
# ahead of it.
set(_soi_shaders "assets/shaders/.*")
set(SOI_RUNTIME_SHADERS ${SOI_RUNTIME_ASSET_SOURCES})
list(FILTER SOI_RUNTIME_SHADERS INCLUDE REGEX "/${_soi_shaders}")
list(FILTER SOI_RUNTIME_ASSET_SOURCES EXCLUDE REGEX "/${_soi_shaders}")
set(_soi_stage_assets_script "${CMAKE_CURRENT_BINARY_DIR}/stage_runtime_assets.cmake")
file(
    CONFIGURE
    OUTPUT "${_soi_stage_assets_script}"
    CONTENT
        [=[
file(COPY "@CMAKE_CURRENT_SOURCE_DIR@/assets/"
    DESTINATION "@CMAKE_BINARY_DIR@/bin/assets"
    REGEX "@_soi_creature_bake_outputs@" EXCLUDE
    REGEX "@_soi_mesh_bake_outputs@" EXCLUDE
    REGEX "@_soi_shaders@" EXCLUDE)
# The game lists whole folders. A file the repository does not have would show up there:
# 64 test versions of one city once filled the skirmish menu.
file(GLOB_RECURSE staged RELATIVE "@CMAKE_BINARY_DIR@/bin" "@CMAKE_BINARY_DIR@/bin/assets/*")
list(FILTER staged EXCLUDE REGEX
    "@_soi_creature_bake_outputs@|@_soi_mesh_bake_outputs@|@_soi_shaders@|stamp$")
foreach(asset IN LISTS staged)
    if(NOT EXISTS "@CMAKE_CURRENT_SOURCE_DIR@/${asset}")
        file(REMOVE "@CMAKE_BINARY_DIR@/bin/${asset}")
    endif()
endforeach()
]=]
    @ONLY
)
add_custom_command(
    OUTPUT "${CMAKE_BINARY_DIR}/bin/assets/.stamp"
    COMMAND ${CMAKE_COMMAND} -P "${_soi_stage_assets_script}"
    COMMAND ${CMAKE_COMMAND} -E touch "${CMAKE_BINARY_DIR}/bin/assets/.stamp"
    DEPENDS ${SOI_RUNTIME_ASSET_SOURCES} "${_soi_stage_assets_script}"
    COMMENT "Staging assets into bin/assets"
    VERBATIM
)
add_custom_target(stage_runtime_assets DEPENDS "${CMAKE_BINARY_DIR}/bin/assets/.stamp")
set(_soi_stage_shaders
    COMMAND
    ${CMAKE_COMMAND}
    -E
    copy_directory
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/shaders"
    "${CMAKE_BINARY_DIR}/bin/assets/shaders"
)
add_custom_command(
    OUTPUT "${CMAKE_BINARY_DIR}/bin/assets/.shaders_stamp" ${_soi_stage_shaders}
    COMMAND ${CMAKE_COMMAND} -E touch "${CMAKE_BINARY_DIR}/bin/assets/.shaders_stamp"
    DEPENDS ${SOI_RUNTIME_SHADERS}
    COMMENT "Staging shaders into bin/assets"
    VERBATIM
)
# For the tools that show the game's world.
add_custom_target(stage_runtime_shaders DEPENDS "${CMAKE_BINARY_DIR}/bin/assets/.shaders_stamp")
add_dependencies(stage_runtime_shaders stage_runtime_assets)

add_dependencies(standard_of_iron stage_runtime_assets)
set_property(TARGET standard_of_iron APPEND PROPERTY LINK_DEPENDS ${SOI_RUNTIME_SHADERS})
add_custom_command(
    TARGET standard_of_iron
    POST_BUILD
    ${_soi_stage_shaders}
    COMMENT "Staging the game's shaders into bin/assets"
    VERBATIM
)
add_dependencies(map_editor stage_runtime_shaders)
if(TARGET arena_app)
    # The arena reads the staged copy too -- it is the same runtime -- so
    # without this an asset edited since the last full build is invisible to
    # every arena review and every recorded promo, silently: the tool runs, the
    # capture succeeds, and the frames show the previous version of the file.
    add_dependencies(arena_app stage_runtime_shaders)
endif()
if(TARGET campaign_map_film)
    # The map film reads the campaign map, its shaders and the march from the
    # staged copy, like the game; an unstaged edit would film the old file.
    add_dependencies(campaign_map_film stage_runtime_shaders)
endif()
if(TARGET bake_creature_assets)
    # The baker resolves creature packages against the staged copies under
    # bin/assets before it falls back to the repo tree; staging must run
    # first or a package edited since the last full build fails its
    # integrity check and the bake aborts.
    add_dependencies(bake_creature_assets stage_runtime_assets)
endif()
