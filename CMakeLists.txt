# euro2008 - UEFA Euro 2008 (Xbox 360, Europe) on ReXGlue. SDK boilerplate lives in generated/rexglue.cmake.
# Public (offline) build. The ReGPU plugin
# (rexgpu-regpu.dll, Direct3D 12) is built from .\regpu by tools\windows\build_regpu.ps1.

cmake_minimum_required(VERSION 3.25)
project(euro2008 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(generated/rexglue.cmake)

# vpkd3d128 FLOAT16 sign fix (14 Dec 2026, UCL0607 player poses): the build re-runs codegen, so the generated
# code is fixed after every codegen run, before it compiles. Writes only files that still need it. tools/windows/fix_vpkd3d.ps1.
if(WIN32)
    add_custom_command(TARGET euro2008_codegen POST_BUILD
        COMMAND powershell -NoProfile -ExecutionPolicy Bypass -File "${CMAKE_CURRENT_SOURCE_DIR}/tools/windows/fix_vpkd3d.ps1"
        VERBATIM)
endif()

set(EURO2008_SOURCES
    src/main.cpp
    src/euro2008_fps.cpp
    src/euro2008_waits.cpp
    src/euro2008_wide.cpp
    src/euro2008_sndqueue.cpp
    src/euro2008_handles.cpp
    src/euro2008_footsteps.cpp
    src/euro2008_usbcam.cpp
    src/input_lock.cpp
    src/offline/offline_setup.cpp
)

if(WIN32)
    # The exe's icon (Explorer, the pre-game window, the game window, Steam): steam/icon.ico when it exists
    # (your own; not in the repository)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/steam/icon.ico")
        enable_language(RC)
        set(EURO2008_ICON_RC "${CMAKE_CURRENT_BINARY_DIR}/euro2008_icon.rc")
        file(WRITE "${EURO2008_ICON_RC}.tmp" "1 ICON \"${CMAKE_CURRENT_SOURCE_DIR}/steam/icon.ico\"\n")
        file(COPY_FILE "${EURO2008_ICON_RC}.tmp" "${EURO2008_ICON_RC}" ONLY_IF_DIFFERENT)
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/steam/icon.ico")
        list(APPEND EURO2008_SOURCES "${EURO2008_ICON_RC}")
    endif()
    add_executable(euro2008 WIN32 ${EURO2008_SOURCES})
else()
    add_executable(euro2008 ${EURO2008_SOURCES})
endif()

rexglue_setup_target(euro2008 GPU_PLUGINS xenos)

if(WIN32)
    target_link_libraries(euro2008 PRIVATE ole32 uuid)
endif()
