# Carves the statues, ruins and other sculpted props into props.smpk. It is kept
# apart from bpat_baker so that touching one of them bakes in a second instead of
# running every creature through the animation baker again.
add_executable(prop_baker main.cpp)
target_link_libraries(prop_baker PRIVATE prop_sculptor soi_mesh_packs)
target_include_directories(prop_baker PRIVATE ${CMAKE_SOURCE_DIR})
set_target_properties(prop_baker PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

set(_soi_prop_profile development)
if(SOI_RELEASE_ASSET_COMPRESSION)
    set(_soi_prop_profile release)
endif()
set(_soi_prop_profile_file "${CMAKE_CURRENT_BINARY_DIR}/bake_profile.txt")
file(CONFIGURE OUTPUT "${_soi_prop_profile_file}" CONTENT "${_soi_prop_profile}\n")

set(_soi_prop_pack "${CMAKE_BINARY_DIR}/bin/assets/meshes/props.smpk")
set(_soi_prop_pack_source "${CMAKE_SOURCE_DIR}/assets/meshes/props.smpk")
set(_soi_prop_stamp "${CMAKE_CURRENT_BINARY_DIR}/bake.stamp")
add_custom_command(
    OUTPUT "${_soi_prop_stamp}" "${_soi_prop_pack}"
    COMMAND
        "$<TARGET_FILE:prop_baker>" "${CMAKE_BINARY_DIR}/bin/assets/meshes" "${_soi_prop_profile}"
        "${CMAKE_BINARY_DIR}/baked-asset-metadata"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_SOURCE_DIR}/assets/meshes"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${_soi_prop_pack}" "${_soi_prop_pack_source}"
    COMMAND "${CMAKE_COMMAND}" -E touch "${_soi_prop_stamp}"
    DEPENDS prop_baker "${_soi_prop_profile_file}"
    COMMENT "Carving sculpted props"
    VERBATIM
)

add_custom_target(bake_prop_meshes DEPENDS "${_soi_prop_stamp}" "${_soi_prop_pack}")
# Whatever needs the baked creatures and buildings needs these as well.
add_dependencies(bake_creature_assets bake_prop_meshes)
