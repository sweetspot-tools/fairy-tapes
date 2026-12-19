# Fairy Tapes · Pillow Talk — VST3 tape echo with ducking
# Requires VST3 SDK at ${VST3_SDK_PATH} (defined by the suite root CMakeLists.txt)

cmake_minimum_required(VERSION 3.25)
project(PillowTalk VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)

set(VST3_SDK_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../../vendors/vst3sdk" CACHE PATH "Path to Steinberg VST3 SDK")

if(NOT EXISTS "${VST3_SDK_PATH}/base")
  message(FATAL_ERROR "VST3 SDK not found at ${VST3_SDK_PATH}. Clone it with:\n  git clone https://github.com/steinbergmedia/vst3sdk ${VST3_SDK_PATH}")
endif()

# Distribution folder: built .vst3 bundles go here (gitignored). Suite root = CMAKE_SOURCE_DIR.
set(SUITE_DIST_DIR "${CMAKE_SOURCE_DIR}/dist")

# Platform module entry point from the VST3 SDK (ModuleEntry / bundleEntry / InitDll).
if(WIN32)
  set(PLUGIN_MAIN_SOURCE ${VST3_SDK_PATH}/public.sdk/source/main/dllmain.cpp)
elseif(APPLE)
  set(PLUGIN_MAIN_SOURCE ${VST3_SDK_PATH}/public.sdk/source/main/macmain.cpp)
else()
  set(PLUGIN_MAIN_SOURCE ${VST3_SDK_PATH}/public.sdk/source/main/linuxmain.cpp)
endif()

# ---------------------------------------------------------------------------
# Plugin
# ---------------------------------------------------------------------------
# MODULE (not SHARED), as the SDK's smtg_add_vst3plugin does: CMake only honours BUNDLE
# for MODULE libraries on macOS, and on Windows a MODULE .dll is a LIBRARY output.
add_library(pillow_talk MODULE
  ${PLUGIN_MAIN_SOURCE}
  src/plug.cpp
  src/processor.cpp
  src/controller.cpp
  src/engine.cpp
  src/dsp/ducker.cpp
  src/dsp/tape_echo.cpp
  src/ui/duck_scope.cpp
  src/ui/editor.cpp
  src/ui/panel_view.cpp
  src/ui/decor.cpp
  src/ui/prefs.cpp
  src/ui/tape_view.cpp
)

target_include_directories(pillow_talk PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/src
  ${VST3_SDK_PATH}
  ${VST3_SDK_PATH}/pluginterfaces/base
  ${VST3_SDK_PATH}/pluginterfaces/vst
)

target_compile_definitions(pillow_talk PRIVATE UNICODE _UNICODE NDEBUG)
if(WIN32)
  target_compile_definitions(pillow_talk PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

# Bundle layout mirrors vendors/vst3sdk/cmake/modules/SMTG_AddSMTGLibrary.cmake
# (smtg_target_make_plugin_package), written straight into dist/ (suite root).
# Output directories use a generator expression so multi-config generators
# (Visual Studio, Xcode, Ninja Multi-Config) do not append a /<Config> subfolder.
set(PILLOW_TALK_BUNDLE "${SUITE_DIST_DIR}/PillowTalk.vst3")
set_target_properties(pillow_talk PROPERTIES OUTPUT_NAME "PillowTalk" PREFIX "")
# Hidden by default: only the entry points marked SMTG_EXPORT_SYMBOL (GetPluginFactory, ModuleEntry/ModuleExit,
# bundleEntry/bundleExit, InitDll/ExitDll) leave the module. On Linux this also keeps the statics of the shared headers
# (fairy_ui/common_prefs.h and the others) private to this binary instead of merging them, as STB_GNU_UNIQUE
# objects, with those of another Fairy Tapes plug-in loaded in the same host.
set_target_properties(pillow_talk PROPERTIES CXX_VISIBILITY_PRESET hidden C_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
if(APPLE)
  # CMake creates "<OUTPUT_NAME>.<BUNDLE_EXTENSION>" INSIDE LIBRARY_OUTPUT_DIRECTORY:
  # dist/PillowTalk.vst3/Contents/{MacOS/PillowTalk, Info.plist}.
  set_target_properties(pillow_talk PROPERTIES
    BUNDLE TRUE
    BUNDLE_EXTENSION "vst3"
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/src/Info.plist"
    LIBRARY_OUTPUT_DIRECTORY "$<1:${SUITE_DIST_DIR}>"
  )
elseif(WIN32)
  # dist/PillowTalk.vst3/Contents/x86_64-win/PillowTalk.vst3 (the DLL renamed .vst3).
  set_target_properties(pillow_talk PROPERTIES
    SUFFIX ".vst3"
    LIBRARY_OUTPUT_DIRECTORY "$<1:${PILLOW_TALK_BUNDLE}/Contents/x86_64-win>"
    PDB_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/WIN_PDB64"
  )
else()
  # dist/PillowTalk.vst3/Contents/x86_64-linux/PillowTalk.so
  set_target_properties(pillow_talk PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "$<1:${PILLOW_TALK_BUNDLE}/Contents/x86_64-linux>"
  )
endif()

# Bitmap resources go to Contents/Resources of the bundle, where VSTGUI looks for them: the panel grain tile shared by
# the suite (shared/ui/assets). Without it the panel is drawn in plain #161617.
set(FAIRY_UI_ASSETS "${CMAKE_CURRENT_SOURCE_DIR}/../../shared/ui/assets")
add_custom_command(TARGET pillow_talk POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory "${PILLOW_TALK_BUNDLE}/Contents/Resources"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${FAIRY_UI_ASSETS}/panel_grain.png"
          "${PILLOW_TALK_BUNDLE}/Contents/Resources/panel_grain.png"
  VERBATIM)

# The tape fonts' outlines are separate data files under the fonts' own licences, never compiled into the module:
# copied with their licence texts into Contents/Resources (and checked by the CTests this adds).
include(${CMAKE_CURRENT_SOURCE_DIR}/../../shared/ui/cmake/FairyUiTapeFonts.cmake)
fairy_ui_add_tape_fonts(pillow_talk "${PILLOW_TALK_BUNDLE}")

target_link_libraries(pillow_talk PRIVATE sdk fairy_ui fairy_ui_widgets)
if(APPLE)
  target_link_libraries(pillow_talk PRIVATE "-framework CoreFoundation")
  target_link_options(pillow_talk PRIVATE
    "-exported_symbols_list" "${VST3_SDK_PATH}/public.sdk/source/main/macexport.exp")
endif()
if(UNIX AND NOT APPLE)
  target_link_libraries(pillow_talk PRIVATE pthread)
endif()

# ---------------------------------------------------------------------------
# Tests (CTest) — header-only dependency on the VST3 SDK (no SDK libs linked)
# ---------------------------------------------------------------------------
add_executable(pillow_talk_tests
  tests/test_pillow_talk.cpp
  src/engine.cpp
  src/dsp/ducker.cpp
  src/dsp/tape_echo.cpp
)
target_include_directories(pillow_talk_tests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/src
  ${VST3_SDK_PATH}
  ${VST3_SDK_PATH}/pluginterfaces/base
  ${VST3_SDK_PATH}/pluginterfaces/vst
)
target_link_libraries(pillow_talk_tests PRIVATE fairy_ui)
add_test(NAME pillow_talk_tests COMMAND pillow_talk_tests)

# Tape and screw placement from the seed (pure C++, no VSTGUI). The wear marks are shared (fairy_ui/wear.h).
add_executable(pillow_talk_decor_tests
  tests/test_decor.cpp
  src/ui/decor.cpp
)
target_include_directories(pillow_talk_decor_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${VST3_SDK_PATH})
target_link_libraries(pillow_talk_decor_tests PRIVATE fairy_ui)
add_test(NAME pillow_talk_decor_tests COMMAND pillow_talk_decor_tests)

# Corner screws in the instance decor (pure, no VSTGUI): seeded angle + the user's rotation, specs for the views.
add_executable(pillow_talk_screw_math_tests tests/test_screw_math.cpp)
target_include_directories(pillow_talk_screw_math_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${VST3_SDK_PATH})
target_link_libraries(pillow_talk_screw_math_tests PRIVATE fairy_ui)
add_test(NAME pillow_talk_screw_math_tests COMMAND pillow_talk_screw_math_tests)

# Writing on the paper tapes (pure, no VSTGUI): font preference, text per slot, ink kept inside the tape.
add_executable(pillow_talk_tapes_tests tests/test_tapes.cpp)
target_include_directories(pillow_talk_tapes_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${VST3_SDK_PATH})
target_link_libraries(pillow_talk_tapes_tests PRIVATE fairy_ui fairy_ui_tape_fonts_preload)
add_test(NAME pillow_talk_tapes_tests COMMAND pillow_talk_tapes_tests)

# User preferences file (pure C++, no SDK): defaults on missing or corrupt files, per-OS location.
add_executable(pillow_talk_prefs_tests
  tests/test_prefs.cpp
  src/ui/prefs.cpp
)
target_include_directories(pillow_talk_prefs_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(pillow_talk_prefs_tests PRIVATE fairy_ui)
add_test(NAME pillow_talk_prefs_tests COMMAND pillow_talk_prefs_tests)

# Back panel contents (pure, no VSTGUI): CREDITS (components, licenses, version) and SETTINGS (the preview's items, the
# current values from the preferences and the instance behaviour, what a choice changes).
add_executable(pillow_talk_credits_tests tests/test_credits.cpp)
target_include_directories(pillow_talk_credits_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(pillow_talk_credits_tests PRIVATE fairy_ui)
add_test(NAME pillow_talk_credits_tests COMMAND pillow_talk_credits_tests)

add_executable(pillow_talk_back_settings_tests tests/test_back_settings.cpp)
target_include_directories(pillow_talk_back_settings_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${VST3_SDK_PATH})
target_link_libraries(pillow_talk_back_settings_tests PRIVATE fairy_ui)
add_test(NAME pillow_talk_back_settings_tests COMMAND pillow_talk_back_settings_tests)

# Editor layout table (pure data, no VSTGUI): one control per parameter, no overlaps, LED colours.
add_executable(pillow_talk_layout_tests tests/test_layout.cpp)
target_include_directories(pillow_talk_layout_tests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/src
  ${VST3_SDK_PATH}
)
target_link_libraries(pillow_talk_layout_tests PRIVATE fairy_ui)
add_test(NAME pillow_talk_layout_tests COMMAND pillow_talk_layout_tests)

# Editor behaviour without a window (tests/test_editor.cpp): SIZE of the window, the SIZE row on the back, the resize
# request to the host, the common preferences (Common.prefs) and the RECALL MARKS mode at a project load. A real
# Controller as host (and a real Processor for its setState / getState), the views built in a container; built like the
# render tool (SDK module init and factory, no plugin entry). Linux only (the VSTGUI factory's resource path, as Deep
# Throat's editor tests).
if(UNIX AND NOT APPLE)
  add_executable(pillow_talk_editor_tests
    tests/test_editor.cpp
    $<TARGET_OBJECTS:test_sdk_memorystream>
    $<TARGET_OBJECTS:test_sdk_moduleinit>
    $<TARGET_OBJECTS:test_sdk_pluginfactory>
    src/controller.cpp
    src/processor.cpp
    src/engine.cpp
    src/dsp/ducker.cpp
    src/dsp/tape_echo.cpp
    src/ui/duck_scope.cpp
    src/ui/editor.cpp
    src/ui/panel_view.cpp
    src/ui/prefs.cpp
    src/ui/decor.cpp
    src/ui/tape_view.cpp
  )
  target_include_directories(pillow_talk_editor_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${VST3_SDK_PATH})
  target_link_libraries(pillow_talk_editor_tests PRIVATE sdk pluginterfaces fairy_ui fairy_ui_widgets fairy_ui_tape_fonts_preload)
  add_test(NAME pillow_talk_editor_tests COMMAND pillow_talk_editor_tests)
endif()

# Developer tool: draws the editor offscreen into a PNG (no host needed). Not built by default.
add_executable(pillow_talk_render EXCLUDE_FROM_ALL
  tools/render_editor.cpp
  $<TARGET_OBJECTS:test_sdk_moduleinit>
  $<TARGET_OBJECTS:test_sdk_pluginfactory>
  src/controller.cpp
  src/engine.cpp
  src/dsp/ducker.cpp
  src/dsp/tape_echo.cpp
  src/ui/duck_scope.cpp
  src/ui/editor.cpp
  src/ui/panel_view.cpp
  src/ui/prefs.cpp
  src/ui/decor.cpp
  src/ui/tape_view.cpp
)
target_include_directories(pillow_talk_render PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${VST3_SDK_PATH})
target_compile_definitions(pillow_talk_render PRIVATE
  PILLOW_TALK_ASSETS="${CMAKE_CURRENT_SOURCE_DIR}/../../shared/ui/assets/")
target_link_libraries(pillow_talk_render PRIVATE sdk pluginterfaces fairy_ui fairy_ui_widgets fairy_ui_tape_fonts_preload)

# Module/factory lifecycle smoke test: dlopens the built bundle from dist/ (exit 77 = skipped
# when the plugin has not been built). Links only the pluginterfaces IIDs, not the plugin.
# Linux only: these load the module through its Linux entry points (ModuleEntry); macOS exports bundleEntry instead.
if(UNIX AND NOT APPLE)
  set(PILLOW_TALK_MODULE_PATH "${SUITE_DIST_DIR}/PillowTalk.vst3/Contents/x86_64-linux/PillowTalk.so")
  add_executable(pillow_talk_factory_test tests/test_factory.cpp)
  target_include_directories(pillow_talk_factory_test PRIVATE ${VST3_SDK_PATH})
  target_compile_definitions(pillow_talk_factory_test PRIVATE
    PILLOW_TALK_MODULE="${PILLOW_TALK_MODULE_PATH}")
  target_link_libraries(pillow_talk_factory_test PRIVATE pluginterfaces ${CMAKE_DL_LIBS})
  add_test(NAME pillow_talk_factory_test COMMAND pillow_talk_factory_test)
  set_tests_properties(pillow_talk_factory_test PROPERTIES SKIP_RETURN_CODE 77)

  # LEVEL display parameters and the clip clear request on the real module (mock host queues); skipped when absent.
  add_executable(pillow_talk_processor_level_test tests/test_processor_levels.cpp
    $<TARGET_OBJECTS:test_sdk_vstinitiids>)
  target_include_directories(pillow_talk_processor_level_test PRIVATE ${VST3_SDK_PATH} ${CMAKE_CURRENT_SOURCE_DIR}/src)
  target_compile_definitions(pillow_talk_processor_level_test PRIVATE
    PILLOW_TALK_MODULE="${PILLOW_TALK_MODULE_PATH}")
  target_link_libraries(pillow_talk_processor_level_test PRIVATE pluginterfaces ${CMAKE_DL_LIBS})
  add_test(NAME pillow_talk_processor_level_test COMMAND pillow_talk_processor_level_test)
  set_tests_properties(pillow_talk_processor_level_test PROPERTIES SKIP_RETURN_CODE 77)

  # State v2 (seed, screw angles, tape texts) and the Decor messages on the real module, with the SDK's minimal host
  # classes (IHostApplication, IMessage); skipped when the module is absent.
  add_executable(pillow_talk_state_module_test tests/test_state_module.cpp
    $<TARGET_OBJECTS:test_sdk_vstinitiids>
    $<TARGET_OBJECTS:test_sdk_hostclasses>
    $<TARGET_OBJECTS:test_sdk_pluginterfacesupport>
    $<TARGET_OBJECTS:test_sdk_stringconvert>
    $<TARGET_OBJECTS:test_sdk_commonstringconvert>
    src/engine.cpp src/dsp/ducker.cpp src/dsp/tape_echo.cpp)
  target_include_directories(pillow_talk_state_module_test PRIVATE ${VST3_SDK_PATH} ${CMAKE_CURRENT_SOURCE_DIR}/src)
  target_compile_definitions(pillow_talk_state_module_test PRIVATE
    PILLOW_TALK_MODULE="${PILLOW_TALK_MODULE_PATH}")
  target_link_libraries(pillow_talk_state_module_test PRIVATE pluginterfaces fairy_ui ${CMAKE_DL_LIBS})
  add_test(NAME pillow_talk_state_module_test COMMAND pillow_talk_state_module_test)
  set_tests_properties(pillow_talk_state_module_test PROPERTIES SKIP_RETURN_CODE 77)
endif()
