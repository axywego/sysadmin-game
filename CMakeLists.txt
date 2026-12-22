cmake_minimum_required(VERSION 3.28)
project(SysAdminGame VERSION 0.9.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Prefer a locally installed raylib; otherwise build a fixed release.
find_package(raylib 5.5 QUIET CONFIG)
if(TARGET raylib::raylib AND NOT TARGET raylib)
    add_library(raylib ALIAS raylib::raylib)
endif()
if(NOT TARGET raylib)
    include(FetchContent)
    set(BUILD_EXAMPLES OFF CACHE BOOL "Build raylib examples" FORCE)
    set(BUILD_GAMES OFF CACHE BOOL "Build raylib games" FORCE)
    FetchContent_Declare(raylib
        URL https://codeload.github.com/raysan5/raylib/tar.gz/refs/tags/5.5
        URL_HASH SHA256=aea98ecf5bc5c5e0b789a76de0083a21a70457050ea4cc2aec7566935f5e258e
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        EXCLUDE_FROM_ALL
    )
    FetchContent_MakeAvailable(raylib)
endif()

# Main game and its independent simulation / presentation modules.
file(GLOB extra_sources CONFIGURE_DEPENDS
    "src/workshop*.cpp" "src/settings*.cpp" "src/*_tests.cpp")
add_executable(sao
    main.cpp src/startup.cpp src/plug_visibility.cpp src/assets3d.cpp src/flex_cable.cpp src/parcels.cpp src/servicebench.cpp src/cabling.cpp src/pc_carry.cpp
    src/server_move.cpp src/network.cpp src/cli.cpp src/config.cpp src/tickets.cpp
    src/world.cpp src/player.cpp src/app.cpp src/ui.cpp src/laptop.cpp src/selftest.cpp
    ${extra_sources}
)
if(WIN32)
    enable_language(RC)
    configure_file(resources/sao.rc.in "${CMAKE_CURRENT_BINARY_DIR}/sao.rc" @ONLY)
    target_sources(sao PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/sao.rc")
    set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/sao.rc" PROPERTIES OBJECT_DEPENDS "${PROJECT_SOURCE_DIR}/assets/branding/sao.ico")
endif()
target_include_directories(sao PRIVATE src)
target_link_libraries(sao PRIVATE raylib)
if(MSVC)
    target_compile_options(sao PRIVATE /W3 /utf-8 /permissive-)
else()
    target_compile_options(sao PRIVATE -Wall -Wextra)
endif()

add_custom_command(TARGET sao POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${PROJECT_SOURCE_DIR}/assets" "$<TARGET_FILE_DIR:sao>/assets"
    COMMENT "Copying game assets next to executable"
)
# Keep a shared, imported raylib DLL beside the game if the package provides one.
get_target_property(raylib_type raylib TYPE)
if(WIN32 AND raylib_type STREQUAL "SHARED_LIBRARY")
    add_custom_command(TARGET sao POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:raylib>" "$<TARGET_FILE_DIR:sao>"
    )
    install(FILES "$<TARGET_FILE:raylib>" DESTINATION .)
endif()
install(TARGETS sao RUNTIME DESTINATION .)
install(DIRECTORY assets DESTINATION .)
include(CTest)
if(BUILD_TESTING)
    find_package(Python3 QUIET COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_test(NAME sao.mesh-surfaces COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/check_mesh_faces.py")
        set_tests_properties(sao.mesh-surfaces PROPERTIES TIMEOUT 90)
    endif()
    add_test(NAME sao.selftest COMMAND sao --selftest)
    set_tests_properties(sao.selftest PROPERTIES WORKING_DIRECTORY "$<TARGET_FILE_DIR:sao>" TIMEOUT 90)
    option(SAO_ENABLE_UI_TEST "Include the hidden-window game input test (requires an available graphics context)" OFF)
    if(SAO_ENABLE_UI_TEST)
        add_test(NAME sao.startup COMMAND sao --hidden --noconfig --no-help
            --startup-shot "${CMAKE_CURRENT_BINARY_DIR}/startup-verification.png"
            --shot "${CMAKE_CURRENT_BINARY_DIR}/startup-first-game-frame.png" --frames 2)
        set_tests_properties(sao.startup PROPERTIES WORKING_DIRECTORY "$<TARGET_FILE_DIR:sao>" TIMEOUT 90
            PASS_REGULAR_EXPRESSION "fallbacks=0 screenshot=PASS")
        add_test(NAME sao.art-acceptance COMMAND sao --art-test)
        set_tests_properties(sao.art-acceptance PROPERTIES WORKING_DIRECTORY "$<TARGET_FILE_DIR:sao>" TIMEOUT 90)
        add_test(NAME sao.ui-acceptance COMMAND sao --ui-test)
        set_tests_properties(sao.ui-acceptance PROPERTIES WORKING_DIRECTORY "$<TARGET_FILE_DIR:sao>" TIMEOUT 90)
    endif()
endif()
