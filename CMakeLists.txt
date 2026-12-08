cmake_minimum_required(VERSION 3.25)
project(ReCrosshair LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(NOT MSVC)
  message(FATAL_ERROR "ReCrosshair richiede MSVC (Visual Studio 2022 o successivo).")
endif()

add_compile_definitions(UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
add_compile_options(/utf-8 /W4)
set(CMAKE_RC_FLAGS "${CMAKE_RC_FLAGS} /I\"${CMAKE_CURRENT_SOURCE_DIR}/src/app\" /I\"${CMAKE_CURRENT_BINARY_DIR}\"")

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

add_executable(ReCrosshair WIN32
  src/app/main.cpp
  src/app/external_overlay.cpp
  src/app/injector.cpp
  src/app/app.rc
  "${EMBEDDED_HOOK_RC}"
)
target_link_libraries(ReCrosshair PRIVATE recrosshair_common comctl32 comdlg32 msimg32 dwmapi shell32 uxtheme)
target_link_options(ReCrosshair PRIVATE /MANIFEST:NO)
add_dependencies(ReCrosshair ReCrosshairHook)

add_custom_command(TARGET ReCrosshair POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:ReCrosshairHook> $<TARGET_FILE_DIR:ReCrosshair>
  COMMENT "Copia ReCrosshairHook.dll accanto a ReCrosshair.exe"
)

add_executable(recrosshair_tests src/tests/tests.cpp)
target_link_libraries(recrosshair_tests PRIVATE recrosshair_common)

add_executable(recrosshair_hook_test src/tests/hook_test.cpp)
target_link_libraries(recrosshair_hook_test PRIVATE recrosshair_common d3d11 dxgi)

add_executable(recrosshair_safety_test src/tests/safety_test.cpp src/app/injector.cpp)
target_include_directories(recrosshair_safety_test PRIVATE src)

enable_testing()
add_test(NAME recrosshair_tests COMMAND recrosshair_tests)
add_test(NAME recrosshair_hook_test COMMAND recrosshair_hook_test WORKING_DIRECTORY $<TARGET_FILE_DIR:recrosshair_hook_test>)
add_test(NAME recrosshair_safety_test COMMAND recrosshair_safety_test)
