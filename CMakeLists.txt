cmake_minimum_required(VERSION 3.15)
project(DND-App VERSION 2.0.0 LANGUAGES CXX)

# Release builds stamp the version from the git tag: -DDND_RELEASE_VERSION=1.2.3, or 1.0.0-rc.1 for a release
# candidate (#460: a GitHub pre-release, offered only with Settings > About > Test builds).
# Any other build is a development build, 2.0.0-dev: before 2.0.0 and its candidates, so the updater offers those (#561).
set(DND_APP_VERSION_TEXT ${PROJECT_VERSION}-dev)
if(DND_RELEASE_VERSION MATCHES "^([0-9]+)\\.([0-9]+)\\.([0-9]+)(-rc\\.[0-9]+)?$")
    set(PROJECT_VERSION ${CMAKE_MATCH_1}.${CMAKE_MATCH_2}.${CMAKE_MATCH_3})
    set(PROJECT_VERSION_MAJOR ${CMAKE_MATCH_1})
    set(PROJECT_VERSION_MINOR ${CMAKE_MATCH_2})
    set(PROJECT_VERSION_PATCH ${CMAKE_MATCH_3})
    set(DND_APP_VERSION_TEXT ${DND_RELEASE_VERSION})
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(DND_BUILD_APP "Build the GUI application (requires GLFW + OpenGL)" ON)
option(DND_BUILD_TESTS "Build the unit tests" ON)

function(dnd_set_warnings target)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "MSVC")
        target_compile_options(${target} PRIVATE /W4)
    endif()
endfunction()

# 1. CORE LIBRARY (pure logic, no GUI dependencies)
find_package(nlohmann_json 3.11 QUIET)
if(NOT nlohmann_json_FOUND)
    include(FetchContent)
    FetchContent_Declare(json
        # Shallow clone of the release tag (release-asset downloads are flaky on CI runners).
        GIT_REPOSITORY https://github.com/nlohmann/json.git
        GIT_TAG v3.11.3
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(json)
endif()

add_library(dnd_core STATIC
    src/core/config.cpp
    src/core/dc.cpp
    src/core/ability_scores.cpp
    src/core/spells.cpp
    src/core/names.cpp
    src/core/encounter.cpp
    src/core/encounter_setups.cpp
    src/core/markdown_table.cpp
    src/core/json_util.cpp
    src/core/clock.cpp
    src/core/dice.cpp
    src/core/fivetools.cpp
    src/core/loot.cpp
    src/core/loot_custom.cpp
    src/core/settings.cpp
    src/core/user_paths.cpp
    src/core/text.cpp
    src/core/log.cpp
    src/core/storage.cpp
    src/core/note.cpp
    src/core/session.cpp
    src/core/campaign.cpp
    src/core/vault.cpp
    src/core/sessions.cpp
    src/core/statblock.cpp
    src/core/dice_roller.cpp
    src/core/macros.cpp
    src/core/bestiary.cpp
    src/core/difficulty.cpp
    src/core/npc.cpp
    src/core/reorganize.cpp
    src/core/worlds.cpp
    src/core/new_world.cpp
    src/core/vault_template.cpp
    src/core/zip_file.cpp
    src/core/shop.cpp
    src/core/level_up.cpp
    src/core/books.cpp
    src/core/collections.cpp
    src/core/invite.cpp
    src/core/reference.cpp
    src/core/reference_load.cpp
    src/core/tables.cpp
    src/core/worldgen.cpp
    src/core/calendar.cpp
    src/core/calendar_agenda.cpp
    src/core/vault_health.cpp
    src/core/tag_index.cpp
    src/core/settlements.cpp
    src/core/reports.cpp
    src/core/own_background.cpp
    src/core/new_campaign.cpp
    src/core/themes.cpp
    src/core/timeline.cpp
    src/core/session_prep.cpp
    src/core/quests.cpp
    src/core/relations.cpp
    src/core/shortcuts.cpp
    src/core/handout.cpp
    src/core/party_stash.cpp
    src/core/whispers.cpp
    src/core/cr_calc.cpp
    src/core/symbiote_link.cpp
    src/core/talespire_follow.cpp
    src/core/tunnel.cpp
    src/core/app_update.cpp
    src/core/character.cpp
    src/core/character_gear.cpp
    src/core/character_json.cpp
    src/core/character_party.cpp
    src/core/cards.cpp
    src/core/character_pdf.cpp
    src/core/downtime.cpp
    src/core/recap.cpp
    src/core/recents.cpp
    src/core/campaign_stats.cpp
    src/core/battle_map.cpp
    src/core/sight.cpp
    src/core/map_generator.cpp
    src/core/map_key.cpp
    src/core/map_furniture.cpp
    src/core/map_labels.cpp
    src/core/building_maps.cpp
    src/core/city_scale.cpp
    src/core/map_names.cpp
    src/core/map_part.cpp
    src/core/map_paths.cpp
    src/core/map_layers.cpp
    src/core/map_stamps.cpp
    src/core/town_rows.cpp
    src/core/stamp_decoration.cpp
    src/core/stamp_heights.cpp
    src/core/stamp_drawn.cpp
    src/core/stamp_ranges.cpp
    src/core/stamp_peaks.cpp
    src/core/stamp_crags.cpp
    src/core/stamp_cliffs.cpp
    src/core/stamp_woods.cpp
    src/core/stamp_great_tree.cpp
    src/core/stamp_docks.cpp
    src/core/stamp_ruins.cpp
    src/core/stamp_beast_pen.cpp
    src/core/stamp_pen_kit.cpp
    src/core/stamp_desert.cpp
    src/core/stamp_trees.cpp
    src/core/stamp_cascade.cpp
    src/core/stamp_dragons.cpp
    src/core/stamp_serpents.cpp
    src/core/stamp_arms.cpp
    src/core/stamp_pen_towns.cpp
    src/core/stamp_pen_villages.cpp
    src/core/stamp_lost.cpp
    src/core/stamp_nature.cpp
    src/core/stamp_parts.cpp
    src/core/stamp_pieces.cpp
    src/core/stamp_bridge.cpp
    src/core/stamp_city.cpp
    src/core/stamp_city_parts.cpp
    src/core/stamp_city_trade.cpp
    src/core/stamp_city_rule.cpp
    src/core/stamp_city_harbor.cpp
    src/core/stamp_city_open.cpp
    src/core/stamp_pictures.cpp
    src/core/stamp_places.cpp
    src/core/stamp_town_pieces.cpp
    src/core/stamp_sea.cpp
    src/core/stamp_open_sea.cpp
    src/core/stamp_pen_ships.cpp
    src/core/stamp_ships.cpp
    src/core/stamp_sheet.cpp
    src/core/stamp_storms.cpp
    src/core/stamp_waters.cpp
    src/core/stamp_model.cpp
    src/core/world_map_file.cpp
    src/core/world_paint.cpp
    src/core/world_paint_eerie.cpp
    src/core/world_paint_muted.cpp
    src/core/world_paint_fey.cpp
    src/core/world_paint_hazards.cpp
    src/core/world_paint_land.cpp
    src/core/world_paint_live.cpp
    src/core/world_paint_lowland.cpp
    src/core/world_paint_paths.cpp
    src/core/world_paint_piece.cpp
    src/core/world_paint_sea.cpp
    src/core/world_paint_above.cpp
    src/core/world_paint_ash.cpp
    src/core/world_paint_above_things.cpp
    src/core/world_paint_shapes.cpp
    src/core/world_paint_town.cpp
    src/core/world_paint_weather.cpp
    src/core/map_weather.cpp
    src/core/city_lights.cpp
    src/core/stamp_city_lights.cpp
    src/core/world_paint_upland.cpp
    src/core/map_slab.cpp
    src/core/note_templates.cpp
    src/core/link_text.cpp
    src/core/note_links.cpp
    src/core/routes_note.cpp
    src/core/note_move.cpp
    src/core/note_ids.cpp
    src/core/note_picker.cpp
    src/core/world_settings.cpp
    src/core/folder_layout.cpp
    src/core/battle_map_pdf.cpp
    src/core/pdf.cpp
    src/core/effect_table.cpp
    src/core/companion.cpp
    src/core/ddb_import.cpp
    src/core/player_sheet.cpp
    src/core/player_actions.cpp
    src/core/party_sync.cpp
    src/core/cloud_sync.cpp
    src/core/http_client.cpp
    src/core/changelog.cpp
    src/core/data_update.cpp
    src/core/homebrew.cpp
    src/core/world_homebrew.cpp
    src/core/monster_form.cpp
    src/core/player_view.cpp
    src/core/lan_server.cpp
    src/core/map_route.cpp
    src/core/travel_legs.cpp
    src/core/talespire.cpp
    src/core/music.cpp
    src/core/ambience.cpp
    src/core/nav_history.cpp
    src/core/process.cpp
    src/core/help.cpp
    src/core/tour.cpp
    src/core/campaign_bundle.cpp
    src/core/sha256.cpp
    src/core/text_diff.cpp
    src/core/backups.cpp
    ${CMAKE_CURRENT_BINARY_DIR}/generated/player_page_text.cpp
    ${CMAKE_CURRENT_BINARY_DIR}/generated/help_files.cpp
)
# The player page is plain files in assets/player_page/, compiled in as one generated source, so editing it
# rebuilds only that file.
set(DND_PLAYER_PAGE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/assets/player_page)
set(DND_BACKGROUND_FILES) # the bundled sheet backgrounds (#427), embedded with the page
foreach(bg tavern forest dungeon sea mountains city peaks inferno ruins desert)
    list(APPEND DND_BACKGROUND_FILES ${CMAKE_CURRENT_SOURCE_DIR}/assets/backgrounds/${bg}.jpg)
endforeach()
add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/generated/player_page_text.cpp
    COMMAND ${CMAKE_COMMAND} -DSRC=${DND_PLAYER_PAGE_DIR}
            -DOUT=${CMAKE_CURRENT_BINARY_DIR}/generated/player_page_text.cpp
            -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_player_page.cmake
    DEPENDS ${DND_PLAYER_PAGE_DIR}/index.html ${DND_PLAYER_PAGE_DIR}/style.css ${DND_PLAYER_PAGE_DIR}/fonts.css ${DND_PLAYER_PAGE_DIR}/app.js
            ${DND_PLAYER_PAGE_DIR}/sheet.js ${DND_PLAYER_PAGE_DIR}/spells.js ${DND_PLAYER_PAGE_DIR}/inventory.js
            ${DND_PLAYER_PAGE_DIR}/handouts.js ${DND_PLAYER_PAGE_DIR}/table.js ${DND_PLAYER_PAGE_DIR}/builder.js ${DND_PLAYER_PAGE_DIR}/manage.js
            ${DND_PLAYER_PAGE_DIR}/join.html ${DND_PLAYER_PAGE_DIR}/icon.png ${DND_BACKGROUND_FILES}
            ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_player_page.cmake
    COMMENT "Embedding the player page"
    VERBATIM)
# The help pages (#228), compiled in the same way.
file(GLOB DND_HELP_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/docs/help/*.md ${CMAKE_CURRENT_SOURCE_DIR}/docs/screenshots/*.png)
add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/generated/help_files.cpp
    COMMAND ${CMAKE_COMMAND} -DSRC=${CMAKE_CURRENT_SOURCE_DIR}/docs
            -DOUT=${CMAKE_CURRENT_BINARY_DIR}/generated/help_files.cpp
            -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_help.cmake
    DEPENDS ${DND_HELP_FILES} ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_help.cmake
    COMMENT "Embedding the help pages"
    VERBATIM)
target_include_directories(dnd_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_include_directories(dnd_core SYSTEM PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/external/stb) # zlib for PDF pictures
# The letters on world maps (#261) are drawn with the stb_truetype that comes with Dear ImGui.
set_source_files_properties(src/core/map_labels.cpp PROPERTIES INCLUDE_DIRECTORIES ${CMAKE_CURRENT_SOURCE_DIR}/external/imgui)
target_compile_definitions(dnd_core PUBLIC DND_ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets")
target_link_libraries(dnd_core PRIVATE nlohmann_json::nlohmann_json)
find_package(Threads REQUIRED)
target_link_libraries(dnd_core PUBLIC Threads::Threads)
if(WIN32)
    target_link_libraries(dnd_core PUBLIC ws2_32 shell32) # Player View sharing (lan_server)
    # Keep <windows.h> from defining min/max (and other short) macros.
    target_compile_definitions(dnd_core PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
endif()
dnd_set_warnings(dnd_core)
# Local ambience (#338): miniaudio (public domain / MIT-0) with stb_vorbis for .ogg, in their own library built
# without our warnings. On Linux it finds PulseAudio or ALSA at run time (dlopen).
add_library(miniaudio STATIC external/miniaudio/miniaudio_impl.cpp)
target_include_directories(miniaudio SYSTEM PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/external/miniaudio)
target_include_directories(miniaudio SYSTEM PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/external/stb)
if(MSVC)
    target_compile_options(miniaudio PRIVATE /w)
else()
    target_compile_options(miniaudio PRIVATE -w)
endif()
if(APPLE)
    target_link_libraries(miniaudio PUBLIC "-framework CoreFoundation" "-framework CoreAudio" "-framework AudioToolbox")
elseif(UNIX)
    target_link_libraries(miniaudio PUBLIC ${CMAKE_DL_LIBS} m Threads::Threads)
endif()
target_link_libraries(dnd_core PRIVATE miniaudio)

# 2. GUI APPLICATION
if(DND_BUILD_APP)
    find_package(OpenGL REQUIRED)
    find_package(glfw3 3.3 QUIET)
    if(NOT glfw3_FOUND)
        # Windows (and systems without a GLFW package): build GLFW from source.
        include(FetchContent)
        set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
        set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
        set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
        set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
        # Shallow clone of the release tag (release-asset downloads are flaky on CI runners).
        FetchContent_Declare(glfw
            GIT_REPOSITORY https://github.com/glfw/glfw.git
            GIT_TAG 3.4 # commit 7b6aead9fb88b3623e3b3725ebb42670cbe4c579
            GIT_SHALLOW TRUE
        )
        FetchContent_MakeAvailable(glfw)
    endif()

    set(IMGUI_DIR ${CMAKE_CURRENT_SOURCE_DIR}/external/imgui)
    add_library(imgui STATIC
        ${IMGUI_DIR}/imgui.cpp
        ${IMGUI_DIR}/imgui_draw.cpp
        ${IMGUI_DIR}/imgui_tables.cpp
        ${IMGUI_DIR}/imgui_widgets.cpp
        ${IMGUI_DIR}/backends/imgui_impl_glfw.cpp
        ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp
        ${IMGUI_DIR}/misc/cpp/imgui_stdlib.cpp
    )
    target_include_directories(imgui PUBLIC ${IMGUI_DIR} ${IMGUI_DIR}/backends)
    # Item hooks for the screenshot overflow check (src/ui/overflow_check.cpp); idle unless it is on.
    target_compile_definitions(imgui PUBLIC IMGUI_ENABLE_TEST_ENGINE)
    target_link_libraries(imgui PUBLIC glfw OpenGL::GL)

    set(APP_RESOURCES "")
    if(WIN32)
        # Icon + version info compiled into the .exe.
        set(ICON_PATH ${CMAKE_CURRENT_SOURCE_DIR}/packaging/icons/dnd-toolbox.ico)
        configure_file(packaging/windows/dnd-app.rc.in ${CMAKE_CURRENT_BINARY_DIR}/dnd-app.rc @ONLY)
        set(APP_RESOURCES ${CMAKE_CURRENT_BINARY_DIR}/dnd-app.rc)
    endif()

    add_executable(${PROJECT_NAME}
        ${APP_RESOURCES}
        src/main.cpp
        src/ui/application.cpp
        src/ui/dc_page.cpp
        src/ui/ability_page.cpp
        src/ui/spell_page.cpp
        src/ui/name_page.cpp
        src/ui/encounter_page.cpp
        src/ui/encounter_setups.cpp
        src/ui/vault_file.cpp
        src/ui/world_view.cpp
        src/ui/world_new.cpp
        src/ui/setup_window.cpp
        src/ui/cloud_guide.cpp
        src/ui/tour.cpp
        src/ui/note_ids.cpp
        src/ui/note_move.cpp
        src/ui/note_picker.cpp
        src/ui/world_settings.cpp
        src/ui/vault_new.cpp
        src/ui/homebrew_forms.cpp
        src/ui/homebrew_class_forms.cpp
        src/ui/homebrew_species_forms.cpp
        src/ui/homebrew_monster_form.cpp
        src/ui/encounter_add.cpp
        src/ui/encounter_rows.cpp
        src/ui/encounter_panels.cpp
        src/ui/encounter_talespire.cpp
        src/ui/map_maker_building_panel.cpp
        src/ui/map_maker_buildings.cpp
        src/ui/map_maker_canvas.cpp
        src/ui/map_maker_page.cpp
        src/ui/map_maker_label_panel.cpp
        src/ui/map_maker_city.cpp
        src/ui/map_maker_names.cpp
    src/ui/map_maker_labels.cpp
        src/ui/map_maker_panel.cpp
    src/ui/map_maker_path_panel.cpp
    src/ui/map_maker_catalog.cpp
    src/ui/map_maker_keys.cpp
    src/ui/map_maker_layers.cpp
    src/ui/map_maker_parts.cpp
    src/ui/map_maker_lights.cpp
    src/ui/map_maker_paths.cpp
        src/ui/map_maker_stamp_panel.cpp
        src/ui/map_maker_stamps.cpp
        src/ui/map_maker_store.cpp
        src/ui/map_route_canvas.cpp
        src/ui/map_route_routes.cpp
        src/ui/map_route_popups.cpp
        src/ui/world_generators.cpp
        src/ui/world_calendar.cpp
        src/ui/world_calendar_tab.cpp
        src/ui/world_timeline.cpp
        src/ui/campaign_new.cpp
        src/ui/move_share.cpp
        src/ui/backups.cpp
        src/ui/backups_window.cpp
        src/ui/world_downtime.cpp
        src/ui/loot_controls.cpp
        src/ui/loot_result.cpp
        src/ui/application_chrome.cpp
        src/ui/application_frame.cpp
        src/ui/file_picker.cpp
        src/ui/data_settings.cpp
        src/ui/loot_page.cpp
        src/ui/app_state.cpp
        src/ui/theme.cpp
        src/ui/fonts.cpp
        src/ui/window_utils.cpp
        src/ui/home_page.cpp
        src/ui/settings_page.cpp
    src/ui/settings_health.cpp
    src/ui/reports_ui.cpp
    src/ui/undo.cpp
        src/ui/widgets.cpp
        src/ui/toast.cpp
        src/ui/gallery_page.cpp
        src/ui/help_panel.cpp
        src/ui/history.cpp
        src/ui/shell_extras.cpp
        src/ui/autosave.cpp
        src/ui/campaign_store.cpp
        src/ui/campaign_page.cpp
        src/ui/campaign_stats.cpp
        src/ui/battle_map_view.cpp
        src/ui/vault_store.cpp
        src/ui/textures.cpp
        src/ui/markdown_view.cpp
        src/ui/notes_page.cpp
        src/ui/overflow_check.cpp
        src/ui/handouts.cpp
        src/ui/session_scenes.cpp
        src/ui/dice_page.cpp
        src/ui/monsters.cpp
        src/ui/npc_page.cpp
        src/ui/party_resources.cpp
        src/ui/reorganize_window.cpp
        src/ui/shop_page.cpp
        src/ui/slabs_page.cpp
        src/ui/music_page.cpp
        src/ui/music_ambience.cpp
        src/ui/session_page.cpp
        src/ui/quest_log.cpp
        src/ui/relations_page.cpp
        src/ui/world_maps.cpp
        src/ui/shortcuts.cpp
    src/ui/symbiote.cpp
    src/ui/cloud_sync.cpp
    src/ui/internet_share.cpp
    src/ui/app_update.cpp
    src/ui/ddb_import_dialog.cpp
    src/ui/characters_page.cpp
    src/ui/characters_links.cpp
    src/ui/characters_actions.cpp
    src/ui/characters_background.cpp
    src/ui/characters_details.cpp
    src/ui/characters_dm.cpp
    src/ui/characters_edit.cpp
    src/ui/characters_features.cpp
    src/ui/characters_header.cpp
    src/ui/characters_inventory.cpp
    src/ui/characters_invite.cpp
    src/ui/characters_party.cpp
    src/ui/characters_roll_feed.cpp
    src/ui/characters_spells.cpp
    src/ui/characters_stash.cpp
    src/ui/whispers_window.cpp
        src/ui/reference_books.cpp
        src/ui/reference_collections.cpp
        src/ui/reference_view.cpp
        src/ui/reference_page.cpp
        src/ui/print_cards.cpp
        src/ui/tables_page.cpp
        src/ui/world_page.cpp
        src/ui/homebrew_page.cpp
        src/ui/homebrew_settings.cpp
        src/ui/player_view_window.cpp
        src/ui/map_route_window.cpp
    )
    target_include_directories(${PROJECT_NAME} SYSTEM PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/external/stb
        ${CMAKE_CURRENT_SOURCE_DIR}/external/IconFontCppHeaders
        ${CMAKE_CURRENT_SOURCE_DIR}/external/portable-file-dialogs
    )
    # QR codes for the shared Player View address (Nayuki, MIT).
    add_library(qrcodegen STATIC external/qrcodegen/qrcodegen.cpp)
    target_include_directories(qrcodegen SYSTEM PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/external/qrcodegen)
    # WebP pictures (maps from Dungeondraft, handouts): libwebp's decoder, built from source (#335).
    include(FetchContent)
    foreach(opt ANIM_UTILS CWEBP DWEBP GIF2WEBP IMG2WEBP VWEBP WEBPINFO WEBPMUX EXTRAS LIBWEBPMUX)
        set(WEBP_BUILD_${opt} OFF CACHE BOOL "" FORCE)
    endforeach()
    FetchContent_Declare(libwebp
        GIT_REPOSITORY https://github.com/webmproject/libwebp.git
        GIT_TAG v1.5.0
        GIT_SHALLOW TRUE
    )
    # libwebp asks for CMake 3.7, which newer CMake warns about on every configure: build it with 3.10's rules.
    set(CMAKE_POLICY_VERSION_MINIMUM 3.10)
    FetchContent_MakeAvailable(libwebp)
    unset(CMAKE_POLICY_VERSION_MINIMUM)
    target_link_libraries(${PROJECT_NAME} PRIVATE dnd_core imgui qrcodegen nlohmann_json::nlohmann_json webpdecoder)
    target_include_directories(${PROJECT_NAME} SYSTEM PRIVATE ${libwebp_SOURCE_DIR}/src)
    target_compile_definitions(${PROJECT_NAME} PRIVATE DND_APP_VERSION="${DND_APP_VERSION_TEXT}")
    if(DND_RELEASE_VERSION MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+(-rc\\.[0-9]+)?$")
        target_compile_definitions(${PROJECT_NAME} PRIVATE DND_RELEASE_BUILD=1) # updates itself
    endif()
    # CHANGELOG.md is compiled in (Settings > About, "What's new"), in chunks MSVC accepts.
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/CHANGELOG.md)
    file(READ ${CMAKE_CURRENT_SOURCE_DIR}/CHANGELOG.md DND_CHANGELOG)
    string(LENGTH "${DND_CHANGELOG}" DND_CHANGELOG_LENGTH)
    set(DND_CHANGELOG_HEADER "// Generated from CHANGELOG.md\n#pragma once\nstatic const char* const kChangelogChunks[] = {\n")
    set(DND_OFFSET 0)
    while(DND_OFFSET LESS DND_CHANGELOG_LENGTH)
        string(SUBSTRING "${DND_CHANGELOG}" ${DND_OFFSET} 8000 DND_CHUNK)
        string(APPEND DND_CHANGELOG_HEADER "R\"dndchangelog(${DND_CHUNK})dndchangelog\",\n")
        math(EXPR DND_OFFSET "${DND_OFFSET} + 8000")
    endwhile()
    string(APPEND DND_CHANGELOG_HEADER "nullptr};\n")
    file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/generated/changelog_text.h.tmp "${DND_CHANGELOG_HEADER}")
    configure_file(${CMAKE_CURRENT_BINARY_DIR}/generated/changelog_text.h.tmp
                   ${CMAKE_CURRENT_BINARY_DIR}/generated/changelog_text.h COPYONLY)
    target_include_directories(${PROJECT_NAME} PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
    if(WIN32)
        # GUI app (no console window); DWM colours the native title bar to match the theme.
        set_target_properties(${PROJECT_NAME} PROPERTIES WIN32_EXECUTABLE TRUE)
        target_link_libraries(${PROJECT_NAME} PRIVATE dwmapi)
        if(MINGW)
            target_link_options(${PROJECT_NAME} PRIVATE -mwindows)
        elseif(MSVC)
            target_link_options(${PROJECT_NAME} PRIVATE /ENTRY:mainCRTStartup) # keep main() as the entry point
        endif()
        # Windows builds find their assets next to the executable.
        add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/assets $<TARGET_FILE_DIR:${PROJECT_NAME}>/assets
            COMMENT "Copying assets next to the executable")
    endif()
    # X11 access lets the app-drawn title bar hand window moves to the window manager.
    if(UNIX AND NOT APPLE)
        find_package(X11)
        if(X11_FOUND)
            target_compile_definitions(${PROJECT_NAME} PRIVATE DND_HAVE_X11)
            target_link_libraries(${PROJECT_NAME} PRIVATE X11::X11)
        endif()
    endif()
    dnd_set_warnings(${PROJECT_NAME})
endif()

# 3. TESTS
if(DND_BUILD_TESTS)
    enable_testing()
    add_executable(dnd_tests
        tests/test.cpp
        tests/test_core.cpp
        tests/test_dc.cpp
        tests/test_ability_scores.cpp
        tests/test_spells.cpp
        tests/test_names.cpp
        tests/test_encounter.cpp
        tests/test_encounter_setups.cpp
        tests/test_markdown_table.cpp
        tests/test_json_util.cpp
        tests/test_clock.cpp
        tests/test_player_actions_fixture.cpp
        tests/test_fivetools.cpp
        tests/test_loot.cpp
        tests/test_loot_custom.cpp
        tests/test_settings.cpp
        tests/test_text.cpp
        tests/test_log.cpp
        tests/test_note_storage.cpp
        tests/test_session.cpp
        tests/test_campaign.cpp
        tests/test_vault.cpp
        tests/test_sessions.cpp
        tests/test_statblock.cpp
        tests/test_dice_roller.cpp
        tests/test_macros.cpp
        tests/test_bestiary.cpp
        tests/test_difficulty.cpp
        tests/test_npc.cpp
        tests/test_reorganize.cpp
        tests/test_worlds.cpp
        tests/test_vault_template.cpp
        tests/test_zip_file.cpp
        tests/test_shop.cpp
        tests/test_books.cpp
        tests/test_collections.cpp
        tests/test_invite.cpp
        tests/test_reference.cpp
        tests/test_tables.cpp
        tests/test_worldgen.cpp
        tests/test_calendar.cpp
        tests/test_calendar_agenda.cpp
    tests/test_vault_health.cpp
    tests/test_tag_index.cpp
    tests/test_settlements.cpp
    tests/test_reports.cpp
        tests/test_own_background.cpp
        tests/test_new_campaign.cpp
        tests/test_campaign_bundle.cpp
        tests/test_backups.cpp
        tests/test_themes.cpp
        tests/test_timeline.cpp
        tests/test_session_prep.cpp
        tests/test_quests.cpp
        tests/test_relations.cpp
        tests/test_shortcuts.cpp
        tests/test_handout.cpp
        tests/test_party_stash.cpp
        tests/test_whispers.cpp
        tests/test_cr_calc.cpp
    tests/test_symbiote_link.cpp
    tests/test_talespire_follow.cpp
    tests/test_tunnel.cpp
    tests/test_app_update.cpp
    tests/test_character.cpp
    tests/test_pdf.cpp
    tests/test_cards.cpp
    tests/test_downtime.cpp
    tests/test_recap.cpp
    tests/test_recents.cpp
    tests/test_map_layers.cpp
    tests/test_campaign_stats.cpp
    tests/test_battle_map.cpp
    tests/test_sight.cpp
    tests/test_map_generator.cpp
    tests/test_map_key.cpp
    tests/test_map_furniture.cpp
    tests/test_world_map_file.cpp
    tests/test_map_labels.cpp
    tests/test_building_maps.cpp
    tests/test_city_lights.cpp
    tests/test_city_scale.cpp
    tests/test_map_names.cpp
    tests/test_map_part.cpp
    tests/test_map_paths.cpp
    tests/test_map_stamps.cpp
    tests/test_town_rows.cpp
    tests/test_stamps.cpp
    tests/test_world_paint.cpp
    tests/test_map_slab.cpp
    tests/test_note_templates.cpp
    tests/test_help.cpp
    tests/test_tour.cpp
    tests/test_note_links.cpp
    tests/test_routes_note.cpp
    tests/test_note_move.cpp
    tests/test_note_ids.cpp
    tests/test_note_picker.cpp
    tests/test_folder_layout.cpp
    tests/test_battle_map_pdf.cpp
    tests/test_companion.cpp
    tests/test_ddb_import.cpp
    tests/test_level_up.cpp
    tests/test_player_sheet.cpp
    tests/test_party_sync.cpp
    tests/test_cloud_sync.cpp
        tests/test_changelog.cpp
        tests/test_data_update.cpp
        tests/test_homebrew.cpp
        tests/test_player_view.cpp
        tests/test_lan_server.cpp
        tests/test_map_route.cpp
        tests/test_travel_legs.cpp
        tests/test_talespire.cpp
        tests/test_music.cpp
        tests/test_ambience.cpp
        tests/test_nav_history.cpp
    )
    target_link_libraries(dnd_tests PRIVATE dnd_core nlohmann_json::nlohmann_json)
    target_compile_definitions(dnd_tests PRIVATE DND_TEST_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
    dnd_set_warnings(dnd_tests)
    add_test(NAME dnd_tests COMMAND dnd_tests WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

    # Player page preview for the overflow check (scripts/check_player_page.sh).
    add_executable(player_page_preview tools/player_page_preview/preview.cpp)
    target_link_libraries(player_page_preview PRIVATE dnd_core nlohmann_json::nlohmann_json)
    dnd_set_warnings(player_page_preview)
    # The cloud Worker's own tests and the TaleSpire Symbiote's link parser (JavaScript), when Node is installed.
    find_program(DND_NODE node)
    if(DND_NODE)
        add_test(NAME cloud_worker COMMAND ${DND_NODE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/cloud/worker_test.mjs)
        add_test(NAME talespire_symbiote COMMAND ${DND_NODE}
                                                 ${CMAKE_CURRENT_SOURCE_DIR}/tests/talespire/symbiote_test.mjs)
    endif()
endif()

# 4. INSTALL / PACKAGING
# Windows: <prefix>/DND-App.exe + <prefix>/assets. Linux: <prefix>/bin + <prefix>/share/dnd-app/assets,
# plus a desktop entry and icon (used by the AppImage). Downloaded 5etools data is never installed.
if(DND_BUILD_APP)
    if(WIN32)
        install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION .)
        install(DIRECTORY assets/ DESTINATION assets PATTERN "5etools" EXCLUDE)
        install(FILES README.md DESTINATION .)
    else()
        include(GNUInstallDirs)
        install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
        install(DIRECTORY assets/ DESTINATION ${CMAKE_INSTALL_DATADIR}/dnd-app/assets PATTERN "5etools" EXCLUDE)
        install(FILES packaging/linux/dnd-toolbox.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
        install(FILES packaging/icons/dnd-toolbox.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps)
    endif()
endif()
