# Fairy Tapes · Doggystyle — VST3 parallel compressor
# Requires VST3 SDK at ${VST3_SDK_PATH} (defined by the suite root CMakeLists.txt)

cmake_minimum_required(VERSION 3.25)
project(Doggystyle VERSION 0.2.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)

set(VST3_SDK_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../../vendors/vst3sdk" CACHE PATH "Path to Steinberg VST3 SDK")

if(NOT EXISTS "${VST3_SDK_PATH}/base")
  message(FATAL_ERROR "VST3 SDK not found at ${VST3_SDK_PATH}. Fetch it from the repo root with:\n  git submodule update --init --recursive vendors/vst3sdk")
endif()

# Transformer and tube colour (header-only, shared with The Stripper).
if(NOT TARGET hardware_emulation)
  add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../shared/hardware_emulation ${CMAKE_CURRENT_BINARY_DIR}/hardware_emulation)
endif()

# gpu_nam (CUDA with a CPU stub) and NamDrive + NeuralAmpModelerCore, shared with The Stripper.
if(NOT TARGET gpu_nam)
  add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../shared/gpu_nam ${CMAKE_CURRENT_BINARY_DIR}/gpu_nam)
endif()
if(NOT TARGET nam_drive)
  add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../shared/nam_drive ${CMAKE_CURRENT_BINARY_DIR}/nam_drive)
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

# MODULE (not SHARED), as the SDK's smtg_add_vst3plugin does: CMake only honours BUNDLE for MODULE libraries on macOS.
add_library(doggystyle MODULE
  ${PLUGIN_MAIN_SOURCE}
  src/plug.cpp
  src/processor.cpp
  src/controller.cpp
  src/controller_view.cpp
  src/chain.cpp
  src/model_config.cpp
  src/dsp/slap_comp.cpp
  src/dsp/thump_comp.cpp
  src/dsp/parallel_comp.cpp
  src/ui/decor.cpp
  src/ui/editor.cpp
  src/ui/model_strip.cpp
  src/ui/panel_view.cpp
  src/ui/prefs.cpp
  src/ui/tape_view.cpp
)
target_include_directories(doggystyle PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${VST3_SDK_PATH})
target_compile_definitions(doggystyle PRIVATE UNICODE _UNICODE NDEBUG)
if(WIN32)
  target_compile_definitions(doggystyle PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

# Bundle layout as the other plug-ins, written straight into dist/.
set(DOGGYSTYLE_BUNDLE "${SUITE_DIST_DIR}/Doggystyle.vst3")
set_target_properties(doggystyle PROPERTIES OUTPUT_NAME "Doggystyle" PREFIX "")
# Hidden by default: only the entry points marked SMTG_EXPORT_SYMBOL (GetPluginFactory, ModuleEntry/ModuleExit,
# bundleEntry/bundleExit, InitDll/ExitDll) leave the module. On Linux this also keeps the statics of the shared headers
# (fairy_ui/common_prefs.h and the others) private to this binary instead of merging them, as STB_GNU_UNIQUE
# objects, with those of another Fairy Tapes plug-in loaded in the same host.
set_target_properties(doggystyle PROPERTIES CXX_VISIBILITY_PRESET hidden C_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
if(APPLE)
  set_target_properties(doggystyle PROPERTIES
    BUNDLE TRUE
    BUNDLE_EXTENSION "vst3"
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/src/Info.plist"
    LIBRARY_OUTPUT_DIRECTORY "$<1:${SUITE_DIST_DIR}>"
  )
elseif(WIN32)
  set_target_properties(doggystyle PROPERTIES
    SUFFIX ".vst3"
    LIBRARY_OUTPUT_DIRECTORY "$<1:${DOGGYSTYLE_BUNDLE}/Contents/x86_64-win>"
    RUNTIME_OUTPUT_DIRECTORY "$<1:${DOGGYSTYLE_BUNDLE}/Contents/x86_64-win>"
    PDB_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/WIN_PDB64"
  )
else()
  set_target_properties(doggystyle PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "$<1:${DOGGYSTYLE_BUNDLE}/Contents/x86_64-linux>"
  )
endif()

# Bitmap resources go to Contents/Resources of the bundle, where VSTGUI looks for them: the panel grain tile shared by
# the suite (shared/ui/assets). Without it the panel is drawn in plain #161617.
set(FAIRY_UI_ASSETS "${CMAKE_CURRENT_SOURCE_DIR}/../../shared/ui/assets")
add_custom_command(TARGET doggystyle POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory "${DOGGYSTYLE_BUNDLE}/Contents/Resources"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${FAIRY_UI_ASSETS}/panel_grain.png"
          "${DOGGYSTYLE_BUNDLE}/Contents/Resources/panel_grain.png"
  VERBATIM)

# The tape fonts' outlines are separate data files under the fonts' own licences, never compiled into the module:
# copied with their licence texts into Contents/Resources (and checked by the CTests this adds).
include(${CMAKE_CURRENT_SOURCE_DIR}/../../shared/ui/cmake/FairyUiTapeFonts.cmake)
fairy_ui_add_tape_fonts(doggystyle "${DOGGYSTYLE_BUNDLE}")

nam_drive_link(doggystyle)
target_link_libraries(doggystyle PRIVATE gpu_nam hardware_emulation sdk fairy_ui fairy_ui_widgets ${CMAKE_DL_LIBS})
if(APPLE)
  target_link_libraries(doggystyle PRIVATE "-framework CoreFoundation")
  target_link_options(doggystyle PRIVATE
    "-exported_symbols_list" "${VST3_SDK_PATH}/public.sdk/source/main/macexport.exp")
endif()
if(UNIX AND NOT APPLE)
  target_link_libraries(doggystyle PRIVATE pthread stdc++fs)
endif()

# ---------------------------------------------------------------------------
# Tests (CTest)
# ---------------------------------------------------------------------------
add_executable(doggystyle_tests
  tests/test_doggystyle.cpp
  src/dsp/slap_comp.cpp
  src/dsp/thump_comp.cpp
  src/dsp/parallel_comp.cpp
  src/chain.cpp
  src/model_config.cpp
)
target_include_directories(doggystyle_tests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/src
  ${VST3_SDK_PATH}
)
target_compile_definitions(doggystyle_tests PRIVATE
  NAM_DRIVE_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/../../shared/nam_drive/tests/fixtures")
nam_drive_link(doggystyle_tests)
target_link_libraries(doggystyle_tests PRIVATE gpu_nam hardware_emulation fairy_ui ${CMAKE_DL_LIBS})
if(UNIX AND NOT APPLE)
  target_link_libraries(doggystyle_tests PRIVATE pthread)
endif()
add_test(NAME doggystyle_tests COMMAND doggystyle_tests)

# The controller's decor side on a real Controller (notify, editDecor, decor, setDirty), without the module. Without
# VSTGUI: the test stubs Controller::createView (src/controller_view.cpp, the editor's tests cover it).
add_executable(doggystyle_controller_tests tests/test_controller.cpp src/controller.cpp
  $<TARGET_OBJECTS:test_sdk_vstinitiids>
  $<TARGET_OBJECTS:test_sdk_hostclasses>
  $<TARGET_OBJECTS:test_sdk_pluginterfacesupport>
  $<TARGET_OBJECTS:test_sdk_stringconvert>
  $<TARGET_OBJECTS:test_sdk_commonstringconvert>)
target_include_directories(doggystyle_controller_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${VST3_SDK_PATH})
target_link_libraries(doggystyle_controller_tests PRIVATE sdk pluginterfaces fairy_ui)
add_test(NAME doggystyle_controller_tests COMMAND doggystyle_controller_tests)

# ---------------------------------------------------------------------------
# Editor, pure parts (no VSTGUI: they run on every CI platform)
# ---------------------------------------------------------------------------
# The layout table (boxes, controls, meters, reduction rows, dimming rules, printed values), from the approved preview.
add_executable(doggystyle_layout_tests tests/test_layout.cpp)
target_include_directories(doggystyle_layout_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${VST3_SDK_PATH})
target_link_libraries(doggystyle_layout_tests PRIVATE fairy_ui)
add_test(NAME doggystyle_layout_tests COMMAND doggystyle_layout_tests)

# Front panel decor: tapes and screws from the seed, screw rotations, writing on the tapes, wear seeds, user preferences
# file (SIZE only; the other settings are in Common.prefs). The wear marks themselves are shared (fairy_ui/wear.h). The tape font data
# files are preloaded for the ink-fit test (fairy_ui_tape_fonts_preload, from shared/ui).
add_executable(doggystyle_decor_tests
  tests/test_decor.cpp
  src/ui/decor.cpp
  src/ui/prefs.cpp
)
target_include_directories(doggystyle_decor_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${VST3_SDK_PATH})
target_link_libraries(doggystyle_decor_tests PRIVATE fairy_ui fairy_ui_tape_fonts_preload)
if(UNIX AND NOT APPLE)
  target_link_libraries(doggystyle_decor_tests PRIVATE pthread)   # two writers saving the preferences at once
endif()
add_test(NAME doggystyle_decor_tests COMMAND doggystyle_decor_tests)

# The back of the panel without a window: SETTINGS content, ROUTING diagram, CREDITS (headers over the shared kit).
add_executable(doggystyle_back_tests tests/test_back.cpp src/ui/prefs.cpp)
target_include_directories(doggystyle_back_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${VST3_SDK_PATH})
target_link_libraries(doggystyle_back_tests PRIVATE fairy_ui)
add_test(NAME doggystyle_back_tests COMMAND doggystyle_back_tests)

# ---------------------------------------------------------------------------
# Editor, VSTGUI parts
# ---------------------------------------------------------------------------
# Geometry of the big BLEND knob and of the Slap Ratio faces (VSTGUI views, no window).
add_executable(doggystyle_ui_tests tests/test_ui.cpp)
target_include_directories(doggystyle_ui_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${VST3_SDK_PATH})
target_link_libraries(doggystyle_ui_tests PRIVATE sdk fairy_ui_widgets)
add_test(NAME doggystyle_ui_tests COMMAND doggystyle_ui_tests)

# Editor behaviour without a window (tests/test_editor.cpp): a real Controller as host (and a real Processor for its
# setState / getState: the RECALL MARKS mode at a project load, which comes from Common.prefs), the views built in a
# container; built like Hotline's (SDK module init and factory, no plugin entry). Linux only (the VSTGUI factory's resource
# path, as Hotline's and Deep Throat's editor tests).
if(UNIX AND NOT APPLE)
  add_executable(doggystyle_editor_tests
    tests/test_editor.cpp
    $<TARGET_OBJECTS:test_sdk_memorystream>
    $<TARGET_OBJECTS:test_sdk_moduleinit>
    $<TARGET_OBJECTS:test_sdk_pluginfactory>
    $<TARGET_OBJECTS:test_sdk_hostclasses>
    $<TARGET_OBJECTS:test_sdk_pluginterfacesupport>
    $<TARGET_OBJECTS:test_sdk_stringconvert>
    $<TARGET_OBJECTS:test_sdk_commonstringconvert>
    src/controller.cpp
    src/controller_view.cpp
    src/processor.cpp
    src/chain.cpp
    src/model_config.cpp
    src/dsp/slap_comp.cpp
    src/dsp/thump_comp.cpp
    src/dsp/parallel_comp.cpp
    src/ui/decor.cpp
    src/ui/editor.cpp
    src/ui/model_strip.cpp
    src/ui/panel_view.cpp
    src/ui/prefs.cpp
    src/ui/tape_view.cpp
  )
  target_include_directories(doggystyle_editor_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${VST3_SDK_PATH})
  nam_drive_link(doggystyle_editor_tests)
  target_link_libraries(doggystyle_editor_tests PRIVATE sdk pluginterfaces gpu_nam hardware_emulation fairy_ui fairy_ui_widgets
                        fairy_ui_tape_fonts_preload)
  add_test(NAME doggystyle_editor_tests COMMAND doggystyle_editor_tests)
endif()

# Developer tool: draws the editor offscreen into a PNG (no host needed): the README images and a check of the look against
# the approved preview. Not built by default.
add_executable(doggystyle_render EXCLUDE_FROM_ALL
  tools/render_editor.cpp
  $<TARGET_OBJECTS:test_sdk_moduleinit>
  $<TARGET_OBJECTS:test_sdk_pluginfactory>
  $<TARGET_OBJECTS:test_sdk_hostclasses>
  $<TARGET_OBJECTS:test_sdk_pluginterfacesupport>
  $<TARGET_OBJECTS:test_sdk_stringconvert>
  $<TARGET_OBJECTS:test_sdk_commonstringconvert>
  $<TARGET_OBJECTS:test_sdk_memorystream>
  src/controller.cpp
  src/controller_view.cpp
  src/ui/decor.cpp
  src/ui/editor.cpp
  src/ui/model_strip.cpp
  src/ui/panel_view.cpp
  src/ui/prefs.cpp
  src/ui/tape_view.cpp
)
target_include_directories(doggystyle_render PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${VST3_SDK_PATH})
target_compile_definitions(doggystyle_render PRIVATE
  DOGGYSTYLE_ASSETS="${CMAKE_CURRENT_SOURCE_DIR}/../../shared/ui/assets/")
target_link_libraries(doggystyle_render PRIVATE sdk pluginterfaces fairy_ui fairy_ui_widgets fairy_ui_tape_fonts_preload)

# The real module (factory, parameters, process, state, doggystyle.json); skipped when it has not been built.
# Linux only: these load the module through its Linux entry points (ModuleEntry); macOS exports bundleEntry instead.
if(UNIX AND NOT APPLE)
  set(DOGGYSTYLE_MODULE_PATH "${SUITE_DIST_DIR}/Doggystyle.vst3/Contents/x86_64-linux/Doggystyle.so")
  add_executable(doggystyle_module_test tests/test_module.cpp
    $<TARGET_OBJECTS:test_sdk_memorystream>
    $<TARGET_OBJECTS:test_sdk_vstinitiids>
    ${VST3_SDK_PATH}/base/source/fstreamer.cpp
    $<TARGET_OBJECTS:test_sdk_hostclasses>
    $<TARGET_OBJECTS:test_sdk_pluginterfacesupport>
    $<TARGET_OBJECTS:test_sdk_stringconvert>
    $<TARGET_OBJECTS:test_sdk_commonstringconvert>)
  target_include_directories(doggystyle_module_test PRIVATE ${VST3_SDK_PATH} ${CMAKE_CURRENT_SOURCE_DIR}/src)
  target_compile_definitions(doggystyle_module_test PRIVATE
    DOGGYSTYLE_MODULE="${DOGGYSTYLE_MODULE_PATH}"
    NAM_DRIVE_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/../../shared/nam_drive/tests/fixtures")
  target_link_libraries(doggystyle_module_test PRIVATE base pluginterfaces fairy_ui ${CMAKE_DL_LIBS})
  set_target_properties(doggystyle_module_test PROPERTIES ENABLE_EXPORTS ON)
  add_dependencies(doggystyle_module_test doggystyle)   # it loads the built bundle
  add_test(NAME doggystyle_module_test COMMAND doggystyle_module_test)
  set_tests_properties(doggystyle_module_test PROPERTIES SKIP_RETURN_CODE 77)

  # Module/factory lifecycle and the editor made from the real module (as Hotline's); skipped when it is absent.
  add_executable(doggystyle_factory_test tests/test_factory.cpp)
  target_include_directories(doggystyle_factory_test PRIVATE ${VST3_SDK_PATH} ${CMAKE_CURRENT_SOURCE_DIR}/src)
  target_compile_definitions(doggystyle_factory_test PRIVATE DOGGYSTYLE_MODULE="${DOGGYSTYLE_MODULE_PATH}")
  target_link_libraries(doggystyle_factory_test PRIVATE pluginterfaces ${CMAKE_DL_LIBS})
  add_test(NAME doggystyle_factory_test COMMAND doggystyle_factory_test)
  set_tests_properties(doggystyle_factory_test PROPERTIES SKIP_RETURN_CODE 77)

  # State v2 (decor, recall marks) and the Decor messages on the real module, with the SDK's minimal host classes
  # (IHostApplication, IMessage); skipped when the module is absent.
  add_executable(doggystyle_state_module_test tests/test_state_module.cpp
    $<TARGET_OBJECTS:test_sdk_vstinitiids>
    $<TARGET_OBJECTS:test_sdk_hostclasses>
    $<TARGET_OBJECTS:test_sdk_pluginterfacesupport>
    $<TARGET_OBJECTS:test_sdk_stringconvert>
    $<TARGET_OBJECTS:test_sdk_commonstringconvert>)
  target_include_directories(doggystyle_state_module_test PRIVATE ${VST3_SDK_PATH} ${CMAKE_CURRENT_SOURCE_DIR}/src)
  target_compile_definitions(doggystyle_state_module_test PRIVATE DOGGYSTYLE_MODULE="${DOGGYSTYLE_MODULE_PATH}")
  target_link_libraries(doggystyle_state_module_test PRIVATE pluginterfaces fairy_ui ${CMAKE_DL_LIBS})
  add_dependencies(doggystyle_state_module_test doggystyle)   # it dlopens the built bundle
  add_test(NAME doggystyle_state_module_test COMMAND doggystyle_state_module_test)
  set_tests_properties(doggystyle_state_module_test PROPERTIES SKIP_RETURN_CODE 77)
endif()
