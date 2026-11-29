# SPDX-License-Identifier: GPL-3.0-or-later
qt_add_executable(music-md-manager main.cpp)
set_target_properties(music-md-manager PROPERTIES OUTPUT_NAME maxidisc)

# Embed multi-resolution PNG icons so the window and taskbar show the app icon even
# when launched standalone (and without requiring the QtSvg imageformat plugin).
qt_add_resources(music-md-manager "mmm_app_icons"
    PREFIX "/mmm/icons"
    BASE "${CMAKE_SOURCE_DIR}/assets/icons"
    FILES
        "${CMAKE_SOURCE_DIR}/assets/icons/music-md-manager-16.png"
        "${CMAKE_SOURCE_DIR}/assets/icons/music-md-manager-32.png"
        "${CMAKE_SOURCE_DIR}/assets/icons/music-md-manager-48.png"
        "${CMAKE_SOURCE_DIR}/assets/icons/music-md-manager-64.png"
        "${CMAKE_SOURCE_DIR}/assets/icons/music-md-manager-128.png"
        "${CMAKE_SOURCE_DIR}/assets/icons/music-md-manager-256.png")

target_link_libraries(music-md-manager PRIVATE
    mmm_ui mmm_uiplugin mmm_core Qt6::QuickControls2 Qt6::Widgets mmm_build_flags)
mmm_add_sanitizer_defaults(music-md-manager)

# Lets the QML Profiler attach (qmlprofiler / -qmljsdebugger=...). Disabled by default
# for release builds; enabled in the debug preset.
option(MMM_QML_DEBUG "Enable the QML debugging/profiling server" OFF)
if(MMM_QML_DEBUG)
    target_compile_definitions(music-md-manager PRIVATE QT_QML_DEBUG)
endif()

install(TARGETS music-md-manager
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
