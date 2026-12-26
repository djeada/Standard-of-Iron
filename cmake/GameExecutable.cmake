# ---- Executable ----
qt6_add_executable(standard_of_iron
    main.cpp
    app/bootstrap/campaign_mission_list.cpp
    app/bootstrap/command_line.cpp
    app/bootstrap/data_paths.cpp
    app/bootstrap/screenshot_capture.cpp
    app/bootstrap/self_test_driver.cpp
    app/bootstrap/startup_self_test.cpp
    app/bootstrap/version_info.cpp
    app/bootstrap/windows_gl_probe.cpp
    ${SOI_ASSET_STRINGS_CPP}
)

# The QML type registrations qmltyperegistrar generates include the view
# headers by their bare file name, so ui/ has to be on the include path.
target_include_directories(standard_of_iron PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/ui)

# ---- QML module ----
if(QT_VERSION_MAJOR EQUAL 6)
    # The generated collections are specific to the game. Shared artwork,
    # including the loading screens and emblems, lives at :/assets/ in
    # soi_resources. Listing it again under RESOURCES embeds a second copy.
    target_sources(standard_of_iron PRIVATE ${SOI_TRANSLATIONS_QRC} ${GENERATED_CAMPAIGN_MAP_QRC})

    # qt6_add_qml_module writes the module's qmldir itself, and a `pragma
    # Singleton` file only becomes a singleton there when the source file carries
    # this property. Without it the type registers as an ordinary component and
    # every `StyleGuide.x` style reference silently evaluates to undefined.
    set_source_files_properties(
        ui/qml/StyleGuide.qml
        ui/qml/EconomyGuide.qml
        ui/qml/CameraGuide.qml
        PROPERTIES QT_QML_SINGLETON_TYPE TRUE
    )

    # Local edit builds can load the embedded QML directly, avoiding a
    # generated C++ translation unit per QML file.
    option(SOI_PRECOMPILE_QML "Precompile the game's embedded QML" ON)
    set(_soi_qml_options)
    if(NOT SOI_PRECOMPILE_QML)
        list(APPEND _soi_qml_options NO_CACHEGEN)
    endif()
    qt6_add_qml_module(standard_of_iron
        ${_soi_qml_options}
        URI StandardOfIron
        VERSION 1.0
        QML_FILES
            ui/qml/Main.qml
            ui/qml/MainMenu.qml
            ui/qml/ModsPanel.qml
            ui/qml/ReplayControls.qml
            ui/qml/ReplayLibraryPanel.qml
            ui/qml/ReplayRecordingOptions.qml
            ui/qml/MapSelect.qml
            ui/qml/SkirmishRoster.qml
            ui/qml/SkirmishNations.qml
            ui/qml/SkirmishBases.qml
            ui/qml/SkirmishCatalog.qml
            ui/qml/SkirmishBriefing.qml
            ui/qml/SkirmishSeats.qml
            ui/qml/SkirmishSeat.qml
            ui/qml/MultiplayerPanel.qml
            ui/qml/LobbyActions.qml
            ui/qml/LobbyBattlefield.qml
            ui/qml/LobbyCaption.qml
            ui/qml/LobbyCouncil.qml
            ui/qml/LobbyFieldLabel.qml
            ui/qml/LobbyHeading.qml
            ui/qml/LobbyModel.qml
            ui/qml/LobbyRoster.qml
            ui/qml/LobbySectionLabel.qml
            ui/qml/MultiplayerConnect.qml
            ui/qml/MultiplayerStatus.qml
            ui/qml/ChatLine.qml
            ui/qml/ChatPanel.qml
            ui/qml/MatchChat.qml
            ui/qml/LobbySeatCard.qml
            ui/qml/MapPreview.qml
            ui/qml/DifficultyCatalog.qml
            ui/qml/ScenarioChallenge.qml
            ui/qml/DifficultySelector.qml
            ui/qml/DifficultyBadge.qml
            ui/qml/CompletedDifficultyChip.qml
            ui/qml/DifficultyStars.qml
            ui/qml/SkirmishChip.qml
            ui/qml/MapListPanel.qml
            ui/qml/MapThumbnails.qml
            ui/qml/PlayerListItem.qml
            ui/qml/PlayerConfigPanel.qml
            ui/qml/MissionsScreen.qml
            ui/qml/MissionOrderList.qml
            ui/qml/CampaignScreen.qml
            ui/qml/MissionListItem.qml
            ui/qml/MissionDetailPanel.qml
            ui/qml/MediterraneanMapPanel.qml
            ui/qml/StyleGuide.qml
            ui/qml/StyledButton.qml
            ui/qml/StyledComboBox.qml
            ui/qml/HUD.qml
            ui/qml/HUDTop.qml
            ui/qml/MinimapOverlay.qml
            ui/qml/SystemVoice.qml
            ui/qml/CameraGuide.qml
            ui/qml/CameraLegend.qml
            ui/qml/EconomyGuide.qml
            ui/qml/AllyAppealPanel.qml
            ui/qml/EconomyCoach.qml
            ui/qml/EconomyHelpPanel.qml
            ui/qml/WaveTracker.qml
            ui/qml/ConvoyTracker.qml
            ui/qml/ErrandTracker.qml
            ui/qml/MissionDeadline.qml
            ui/qml/QuestLog.qml
            ui/qml/MissionWaymark.qml
            ui/qml/HUDBottom.qml
            ui/qml/HudConsolePlate.qml
            ui/qml/HUDBottomCommander.qml
            ui/qml/HUDBottomSpectator.qml
            ui/qml/UnitInspectPanel.qml
            ui/qml/BarracksProductionView.qml
            ui/qml/RecruitCard.qml
            ui/qml/RpgBearingStrip.qml
            ui/qml/RpgChampionBar.qml
            ui/qml/RpgFinaleOverlay.qml
            ui/qml/RpgFpvOverlay.qml
            ui/qml/RpgBowDrawRing.qml
            ui/qml/RpgComboIndicator.qml
            ui/qml/RpgControlsStrip.qml
            ui/qml/RpgCrosshair.qml
            ui/qml/RpgDamageVignette.qml
            ui/qml/RpgEquipmentDetails.qml
            ui/qml/RpgEquipmentHands.qml
            ui/qml/RpgEquipmentPack.qml
            ui/qml/RpgMagicGlow.qml
            ui/qml/RpgOfferCard.qml
            ui/qml/RpgPassing.qml
            ui/qml/RpgPlate.qml
            ui/qml/RpgSlip.qml
            ui/qml/RpgTakePrompt.qml
            ui/qml/RpgTargetPlate.qml
            ui/qml/RpgVitals.qml
            ui/qml/RpgWeaponSlot.qml
            ui/qml/RpgMeter.qml
            ui/qml/RpgEquipmentPanel.qml
            ui/qml/RpgSkillsAndMarket.qml
            ui/qml/WeaponIcon.qml
            ui/qml/FloatingNumbers.qml
            ui/qml/CommanderCombatMarks.qml
            ui/qml/WorldProjector.qml
            ui/qml/FormationPanel.qml
            ui/qml/FormationShape.qml
            ui/qml/FormationReadoutCell.qml
            ui/qml/FormationOptionRow.qml
            ui/qml/FormationStatusBadge.qml
            ui/qml/ControlGroupStrip.qml
            ui/qml/HintCard.qml
            ui/qml/PlacementHintBar.qml
            ui/qml/ProductionPanel.qml
            ui/qml/ProductionBarracksQueue.qml
            ui/qml/ProductionBarracksRoster.qml
            ui/qml/ProductionHomeSection.qml
            ui/qml/ProductionRallySection.qml
            ui/qml/ProductionBuilderSection.qml
            ui/qml/ProductionConstructionCard.qml
            ui/qml/ProductionMarketplaceSection.qml
            ui/qml/ProductionTempleSection.qml
            ui/qml/ProductionResearchSection.qml
            ui/qml/ProductionHiringSection.qml
            ui/qml/ProductionBuildingHeader.qml
            ui/qml/ProductionFarmSection.qml
            ui/qml/ProductionEmptyHint.qml
            ui/qml/SaveGamePanel.qml
            ui/qml/LoadGamePanel.qml
            ui/qml/SaveSlotRow.qml
            ui/qml/SaveProgressOverlay.qml
            ui/qml/ObjectivesPanel.qml
            ui/qml/CommanderMessagePanel.qml
            ui/qml/HelpPanel.qml
            ui/qml/TutorialOverlay.qml
            ui/qml/TutorialFocusOverlay.qml
            ui/qml/SettingsPanel.qml
            ui/qml/AudioSettings.qml
            ui/qml/DisplaySettings.qml
            ui/qml/ControlSettings.qml
            ui/qml/AccessibilitySettings.qml
            ui/qml/SystemSettings.qml
            ui/qml/DiagnosticsSettings.qml
            ui/qml/CreditsSettings.qml
            ui/qml/SettingsLabel.qml
            ui/qml/SettingsSlider.qml
            ui/qml/ContributorRoster.qml
            ui/qml/ControlsBindingList.qml
            ui/qml/HUDVictory.qml
            ui/qml/BattleSummary.qml
            ui/qml/GameView.qml
            ui/qml/ProfilingOverlay.qml
            ui/qml/CommanderInputLayer.qml
            ui/qml/CursorLayer.qml
            ui/qml/PlayerFeedbackLayer.qml
            ui/qml/LoadScreen.qml
            ui/qml/BootScreen.qml
        RESOURCES
            ui/qml/ui_audio.js
            ui/qml/settings_values.js
            ui/qml/skirmish_rules.js
            ui/qml/mod_labels.js
            ui/qml/contributors.js
        assets/shaders/include/environment_lighting.glsl
        assets/shaders/include/local_lighting.glsl
        assets/shaders/include/directional_shadows.glsl
        assets/shaders/include/visibility_mask.glsl
        assets/shaders/include/shrine_corruption.glsl
        assets/shaders/include/noise.glsl
        assets/shaders/include/farmland.glsl
        assets/shaders/include/lamplight.glsl
        assets/shaders/include/foliage_bump.glsl
        assets/shaders/include/terrain_noise.glsl
        assets/shaders/include/frame_data.glsl
        assets/shaders/include/symbol_outline.glsl
        assets/shaders/include/lens_crown.glsl
        assets/shaders/include/lens_line.glsl
        assets/shaders/include/carved_surface.glsl
        assets/shaders/include/carved_vertex.glsl
        assets/shaders/directional_shadow_depth.vert
        assets/shaders/directional_shadow_depth_instanced.vert
        assets/shaders/directional_shadow_depth.frag
            assets/shaders/basic.frag
            assets/shaders/basic.vert
            assets/shaders/bridge.frag
            assets/shaders/bridge.vert
            assets/shaders/cylinder_instanced.frag
            assets/shaders/cylinder_instanced.vert
            assets/shaders/firecamp.frag
            assets/shaders/firecamp.vert
            assets/shaders/fog_instanced.frag
            assets/shaders/fog_instanced.vert
            assets/shaders/grass_instanced.frag
            assets/shaders/grass_instanced.vert
            assets/shaders/grid.frag
            assets/shaders/pine_instanced.frag
            assets/shaders/pine_instanced.vert
            assets/shaders/palm_instanced.frag
            assets/shaders/palm_instanced.vert
            assets/shaders/plant_instanced.frag
            assets/shaders/plant_instanced.vert
            assets/shaders/river.frag
            assets/shaders/river.vert
            assets/shaders/riverbank.frag
            assets/shaders/riverbank.vert
            assets/shaders/stone_instanced.frag
            assets/shaders/stone_instanced.vert
            assets/shaders/tent_instanced.frag
            assets/shaders/tent_instanced.vert
            assets/shaders/supply_cart_instanced.frag
            assets/shaders/supply_cart_instanced.vert
            assets/shaders/weapon_rack_instanced.frag
            assets/shaders/weapon_rack_instanced.vert
            assets/shaders/ruins_instanced.frag
            assets/shaders/ruins_instanced.vert
            assets/shaders/dead_tree_instanced.frag
            assets/shaders/dead_tree_instanced.vert
            assets/shaders/terrain_chunk.frag
        assets/shaders/terrain_field_bake.frag
        assets/shaders/terrain_microdetail_bake.frag
            assets/shaders/terrain_chunk.vert
            assets/maps/map_forest.json
            assets/maps/map_rivers.json
            assets/maps/map_mountain.json
            assets/maps/map_copper_canyons.json
            assets/maps/map_amber_delta.json
            assets/campaigns/second_punic_war.json
            assets/campaign_map/campaign_state.json
            assets/visuals/unit_equipment_loadouts.json
            assets/visuals/hannibal.png
            assets/visuals/scipio.png
            ${SOI_UNIT_ICON_RESOURCES}
        DEPENDENCIES
            Qt6::QuickControls2
    )
endif()

add_dependencies(standard_of_iron translations_qm)

target_link_libraries(
    standard_of_iron
    PRIVATE
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Widgets
        Qt${QT_VERSION_MAJOR}::OpenGL
        Qt${QT_VERSION_MAJOR}::Quick
        Qt${QT_VERSION_MAJOR}::Qml
        Qt${QT_VERSION_MAJOR}::Sql
        $<$<TARGET_EXISTS:Qt${QT_VERSION_MAJOR}::Multimedia>:Qt${QT_VERSION_MAJOR}::Multimedia>
        ${OPENGL_LIBRARIES}
        soi_resources
        engine_core
        render_gl
        game_systems
        audio_system
        app_core
        ui_shell
        # ui_shell is a static QML module (StandardOfIron.Core). Its plugin
        # carries the type registrations, so anything that loads QML importing
        # that module has to link it or the import fails at runtime.
        # Static QML modules keep their type registrations in a plugin; linking
        # the plugin is what puts StandardOfIron.Core, .Game and .Views into the
        # type system.
        $<$<TARGET_EXISTS:soi_qml_views>:soi_qml_views>
)

add_dependencies(
    standard_of_iron
    engine_core
    render_gl
    game_sim
    game_view
    audio_system
    app_core
)

# The version reaches the running game from exactly one place: the project()
# call above. main.cpp feeds it to QCoreApplication::applicationVersion(), and
# QML reads it back as Qt.application.version. Nothing else may spell it out --
# a hard-coded copy in a .qml or a .ts file silently outlives the tag it was
# written for.
target_compile_definitions(standard_of_iron PRIVATE SOI_VERSION="${PROJECT_VERSION}")

# `standard_of_iron --version` also names the commit and the build type. The
# commit is the one game/CMakeLists.txt already stamps into replays ("unknown"
# without git, which --version leaves out). Like there, only the one source that
# prints it gets the definitions, so a new commit recompiles one small object.
get_directory_property(
    SOI_BUILD_COMMIT
    DIRECTORY ${CMAKE_SOURCE_DIR}/game
    DEFINITION SOI_SIMULATION_BUILD_ID
)
set_property(
    SOURCE app/bootstrap/version_info.cpp
    APPEND
    PROPERTY COMPILE_DEFINITIONS SOI_BUILD_COMMIT="${SOI_BUILD_COMMIT}" SOI_BUILD_TYPE="$<CONFIG>"
)

# Windows-specific OpenGL linking
if(WIN32)
    target_link_libraries(standard_of_iron PRIVATE opengl32)
    # Ensure we have access to wglGetProcAddress and related functions
    target_compile_definitions(standard_of_iron PRIVATE NOMINMAX)
endif()

target_link_libraries(standard_of_iron PRIVATE Qt6::QuickControls2)

set_target_properties(
    standard_of_iron
    PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
if(APPLE)
    # The macOS release workflow deploys, signs, and packages the application
    # as a bundle. Without this property CMake emits only a bare executable,
    # so macdeployqt cannot find the expected .app directory.
    set_target_properties(standard_of_iron PROPERTIES MACOSX_BUNDLE TRUE)
    # Without these, Qt's Info.plist template fills in com.yourcompany.<target>
    # and a two-part version. Notarization, Gatekeeper and Steam all key on the
    # bundle identifier, so it is fixed here once and never changed.
    # CFBundleName does not move saves: App::Core::apply_application_identity
    # pins the name QStandardPaths uses.
    set_target_properties(
        standard_of_iron
        PROPERTIES
            MACOSX_BUNDLE_GUI_IDENTIFIER "io.github.djeada.standardofiron"
            MACOSX_BUNDLE_BUNDLE_NAME "Standard of Iron"
            MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
            MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
            MACOSX_BUNDLE_COPYRIGHT "Standard of Iron contributors"
    )
endif()
if(WIN32)
    set_target_properties(standard_of_iron PROPERTIES WIN32_EXECUTABLE TRUE)
endif()
