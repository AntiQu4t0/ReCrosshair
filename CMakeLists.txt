cmake_minimum_required(VERSION 3.25)
project(ReCrosshair VERSION 1.2.2 LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(NOT MSVC)
  message(FATAL_ERROR "ReCrosshair richiede MSVC (Visual Studio 2022 o successivo).")
endif()

option(RECROSSHAIR_WERROR "Compila con /WX: gli avvisi diventano errori (usato dalla CI)" OFF)

add_compile_definitions(UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
add_compile_options(/utf-8 /W4)
if(RECROSSHAIR_WERROR)
  add_compile_options(/WX)
endif()
set(CMAKE_RC_FLAGS "${CMAKE_RC_FLAGS} /I\"${CMAKE_CURRENT_SOURCE_DIR}/src/app\" /I\"${CMAKE_CURRENT_BINARY_DIR}\"")

# Versione dell'app: unica fonte per exe, risorse e updater.
set(RECROSSHAIR_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${RECROSSHAIR_GENERATED_DIR}")
configure_file(cmake/version.h.in "${RECROSSHAIR_GENERATED_DIR}/version.h" @ONLY)
configure_file(cmake/version.rc.in "${RECROSSHAIR_GENERATED_DIR}/version.rc" @ONLY)

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Svg)
qt_standard_project_setup(REQUIRES 6.5)

add_library(recrosshair_common STATIC
  src/common/config.cpp
  src/common/raster.cpp
  src/common/codes.cpp
)
target_include_directories(recrosshair_common PUBLIC src)
target_link_libraries(recrosshair_common PUBLIC windowscodecs ole32)

add_library(ReCrosshairHook SHARED
  src/overlay/dllmain.cpp
  src/overlay/renderer.cpp
)
target_link_libraries(ReCrosshairHook PRIVATE recrosshair_common d3d11 dxgi)

set(EMBEDDED_HOOK_RC "${CMAKE_CURRENT_BINARY_DIR}/embedded_hook.rc")
add_custom_command(
  OUTPUT "${EMBEDDED_HOOK_RC}"
  COMMAND ${CMAKE_COMMAND}
          "-DOUTPUT=${EMBEDDED_HOOK_RC}"
          "-DHOOK_DLL=$<CONFIG>/ReCrosshairHook.dll"
          -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_hook.cmake"
  DEPENDS ReCrosshairHook
  COMMENT "Incorpora ReCrosshairHook.dll in ReCrosshair.exe"
  VERBATIM
)
set_source_files_properties("${EMBEDDED_HOOK_RC}" PROPERTIES GENERATED TRUE)
set_source_files_properties("${RECROSSHAIR_GENERATED_DIR}/version.rc" PROPERTIES GENERATED TRUE)

set(RECROSSHAIR_ICONS
  assets/icons/arrow-right.svg
  assets/icons/bookmark.svg
  assets/icons/check.svg
  assets/icons/crosshair.svg
  assets/icons/external.svg
  assets/icons/gamepad.svg
  assets/icons/globe.svg
  assets/icons/image.svg
  assets/icons/info.svg
  assets/icons/library.svg
  assets/icons/minus.svg
  assets/icons/monitor.svg
  assets/icons/overlay.svg
  assets/icons/pencil.svg
  assets/icons/power.svg
  assets/icons/refresh.svg
  assets/icons/shield.svg
  assets/icons/trash.svg
  assets/icons/x.svg
)

qt_add_executable(ReCrosshair WIN32
  src/app/qt_ui.cpp
  src/app/main_window.h
  src/app/main_window_ui.cpp
  src/app/main_window_store.cpp
  src/app/main_window_core.cpp
  src/app/ui_helpers.h
  src/app/ui_theme.h
  src/app/ui_theme.cpp
  src/app/ui_widgets.h
  src/app/ui_widgets.cpp
  src/app/ui_widgets_panels.cpp
  src/app/external_overlay.cpp
  src/app/injector.cpp
  src/app/updater.cpp
  src/app/app.rc
  "${RECROSSHAIR_GENERATED_DIR}/version.rc"
  "${EMBEDDED_HOOK_RC}"
)
# I file si chiamano ui_*.h ma non sono form di Qt Designer: niente AUTOUIC.
set_target_properties(ReCrosshair PROPERTIES AUTOUIC OFF)
qt_add_resources(ReCrosshair "recrosshair_icons"
  PREFIX "/icons"
  BASE "assets/icons"
  FILES ${RECROSSHAIR_ICONS}
)
target_include_directories(ReCrosshair PRIVATE src "${RECROSSHAIR_GENERATED_DIR}")
target_link_libraries(ReCrosshair PRIVATE recrosshair_common Qt6::Widgets Qt6::Svg shell32 dwmapi winhttp)
target_link_options(ReCrosshair PRIVATE /MANIFEST:NO)

# Con Qt statico i plugin entrano nell'exe: l'app gira senza DLL accanto.
if(QT6_IS_STATIC)
  qt_import_plugins(ReCrosshair INCLUDE
    Qt::QWindowsIntegrationPlugin
    Qt::QWindowsVistaStylePlugin
  )
endif()
add_dependencies(ReCrosshair ReCrosshairHook)

add_custom_command(TARGET ReCrosshair POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:ReCrosshairHook> $<TARGET_FILE_DIR:ReCrosshair>
  COMMENT "Copia ReCrosshairHook.dll accanto a ReCrosshair.exe"
)

# Loader per i vecchi updater (1.1.x) che rifiutano i file oltre 8 MB:
# scarica ReCrosshair-win64.exe e lo installa. Pubblicato come ReCrosshair.exe.
add_executable(ReCrosshairBootstrap WIN32
  src/bootstrap/main.cpp
  src/app/updater.cpp
)
target_include_directories(ReCrosshairBootstrap PRIVATE src)
target_link_libraries(ReCrosshairBootstrap PRIVATE winhttp shell32 ole32)

add_executable(recrosshair_tests src/tests/tests.cpp)
target_link_libraries(recrosshair_tests PRIVATE recrosshair_common)

add_executable(recrosshair_hook_test src/tests/hook_test.cpp)
target_link_libraries(recrosshair_hook_test PRIVATE recrosshair_common d3d11 dxgi)

add_executable(recrosshair_safety_test src/tests/safety_test.cpp src/app/injector.cpp)
target_include_directories(recrosshair_safety_test PRIVATE src)

add_executable(recrosshair_updater_test src/tests/updater_test.cpp src/app/updater.cpp)
target_include_directories(recrosshair_updater_test PRIVATE src)
target_link_libraries(recrosshair_updater_test PRIVATE winhttp shell32 ole32)

enable_testing()
add_test(NAME recrosshair_tests COMMAND recrosshair_tests)
add_test(NAME recrosshair_hook_test COMMAND recrosshair_hook_test WORKING_DIRECTORY $<TARGET_FILE_DIR:recrosshair_hook_test>)
add_test(NAME recrosshair_safety_test COMMAND recrosshair_safety_test)
add_test(NAME recrosshair_updater_test COMMAND recrosshair_updater_test)
