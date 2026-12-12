# Fairy Tapes · Doggystyle — VST3 parallel compressor
# Requires VST3 SDK at ${VST3_SDK_PATH} (defined by the suite root CMakeLists.txt)

cmake_minimum_required(VERSION 3.25)
project(Doggystyle VERSION 0.1.0 LANGUAGES CXX)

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
  src/chain.cpp
  src/model_config.cpp
  src/dsp/slap_comp.cpp
  src/dsp/thump_comp.cpp
  src/dsp/parallel_comp.cpp
)
target_include_directories(doggystyle PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${VST3_SDK_PATH})
target_compile_definitions(doggystyle PRIVATE UNICODE _UNICODE NDEBUG)
if(WIN32)
  target_compile_definitions(doggystyle PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

# Bundle layout as the other plug-ins, written straight into dist/. No Contents/Resources: there is no editor.
set(DOGGYSTYLE_BUNDLE "${SUITE_DIST_DIR}/Doggystyle.vst3")
set_target_properties(doggystyle PROPERTIES OUTPUT_NAME "Doggystyle" PREFIX "")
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

nam_drive_link(doggystyle)
target_link_libraries(doggystyle PRIVATE gpu_nam hardware_emulation sdk fairy_ui ${CMAKE_DL_LIBS})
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

# The controller's decor side on a real Controller (notify, editDecor, decor, setDirty), without the module.
add_executable(doggystyle_controller_tests tests/test_controller.cpp src/controller.cpp
  ${VST3_SDK_PATH}/public.sdk/source/vst/vstinitiids.cpp
  ${VST3_SDK_PATH}/public.sdk/source/vst/hosting/hostclasses.cpp
  ${VST3_SDK_PATH}/public.sdk/source/vst/hosting/pluginterfacesupport.cpp
  ${VST3_SDK_PATH}/public.sdk/source/vst/utility/stringconvert.cpp
  ${VST3_SDK_PATH}/public.sdk/source/common/commonstringconvert.cpp)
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
# file (SIZE, wear, fonts, NAM model folders). The wear marks themselves are shared (fairy_ui/wear.h). The tape font data
# files are preloaded for the ink-fit test (fairy_ui_tape_fonts_preload, from shared/ui).
add_executable(doggystyle_decor_tests
  tests/test_decor.cpp
  src/ui/decor.cpp
  src/ui/prefs.cpp
)
target_include_directories(doggystyle_decor_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${VST3_SDK_PATH})
target_link_libraries(doggystyle_decor_tests PRIVATE fairy_ui fairy_ui_tape_fonts_preload)
add_test(NAME doggystyle_decor_tests COMMAND doggystyle_decor_tests)

# The back of the panel without a window: SETTINGS content, ROUTING diagram, CREDITS (headers over the shared kit).
add_executable(doggystyle_back_tests tests/test_back.cpp src/ui/prefs.cpp)
target_include_directories(doggystyle_back_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${VST3_SDK_PATH})
target_link_libraries(doggystyle_back_tests PRIVATE fairy_ui)
add_test(NAME doggystyle_back_tests COMMAND doggystyle_back_tests)

# The real module (factory, parameters, process, state, doggystyle.json); skipped when it has not been built.
if(NOT WIN32)
  if(APPLE)
    set(DOGGYSTYLE_MODULE_PATH "${SUITE_DIST_DIR}/Doggystyle.vst3/Contents/MacOS/Doggystyle")
  else()
    set(DOGGYSTYLE_MODULE_PATH "${SUITE_DIST_DIR}/Doggystyle.vst3/Contents/x86_64-linux/Doggystyle.so")
  endif()
  add_executable(doggystyle_module_test tests/test_module.cpp
    ${VST3_SDK_PATH}/public.sdk/source/common/memorystream.cpp
    ${VST3_SDK_PATH}/public.sdk/source/vst/vstinitiids.cpp
    ${VST3_SDK_PATH}/base/source/fstreamer.cpp
    ${VST3_SDK_PATH}/public.sdk/source/vst/hosting/hostclasses.cpp
    ${VST3_SDK_PATH}/public.sdk/source/vst/hosting/pluginterfacesupport.cpp
    ${VST3_SDK_PATH}/public.sdk/source/vst/utility/stringconvert.cpp
    ${VST3_SDK_PATH}/public.sdk/source/common/commonstringconvert.cpp)
  target_include_directories(doggystyle_module_test PRIVATE ${VST3_SDK_PATH} ${CMAKE_CURRENT_SOURCE_DIR}/src)
  target_compile_definitions(doggystyle_module_test PRIVATE
    DOGGYSTYLE_MODULE="${DOGGYSTYLE_MODULE_PATH}"
    NAM_DRIVE_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/../../shared/nam_drive/tests/fixtures")
  target_link_libraries(doggystyle_module_test PRIVATE base pluginterfaces fairy_ui ${CMAKE_DL_LIBS})
  set_target_properties(doggystyle_module_test PROPERTIES ENABLE_EXPORTS ON)
  add_dependencies(doggystyle_module_test doggystyle)   # it loads the built bundle
  add_test(NAME doggystyle_module_test COMMAND doggystyle_module_test)
  set_tests_properties(doggystyle_module_test PROPERTIES SKIP_RETURN_CODE 77)

  # State v2 (decor, recall marks) and the Decor messages on the real module, with the SDK's minimal host classes
  # (IHostApplication, IMessage); skipped when the module is absent.
  add_executable(doggystyle_state_module_test tests/test_state_module.cpp
    ${VST3_SDK_PATH}/public.sdk/source/vst/vstinitiids.cpp
    ${VST3_SDK_PATH}/public.sdk/source/vst/hosting/hostclasses.cpp
    ${VST3_SDK_PATH}/public.sdk/source/vst/hosting/pluginterfacesupport.cpp
    ${VST3_SDK_PATH}/public.sdk/source/vst/utility/stringconvert.cpp
    ${VST3_SDK_PATH}/public.sdk/source/common/commonstringconvert.cpp)
  target_include_directories(doggystyle_state_module_test PRIVATE ${VST3_SDK_PATH} ${CMAKE_CURRENT_SOURCE_DIR}/src)
  target_compile_definitions(doggystyle_state_module_test PRIVATE DOGGYSTYLE_MODULE="${DOGGYSTYLE_MODULE_PATH}")
  target_link_libraries(doggystyle_state_module_test PRIVATE pluginterfaces fairy_ui ${CMAKE_DL_LIBS})
  add_dependencies(doggystyle_state_module_test doggystyle)   # it dlopens the built bundle
  add_test(NAME doggystyle_state_module_test COMMAND doggystyle_state_module_test)
  set_tests_properties(doggystyle_state_module_test PROPERTIES SKIP_RETURN_CODE 77)
endif()
