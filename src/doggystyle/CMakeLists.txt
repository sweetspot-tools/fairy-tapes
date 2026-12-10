# Fairy Tapes · Doggystyle — VST3 parallel compressor
# Requires VST3 SDK at ${VST3_SDK_PATH} (defined by the suite root CMakeLists.txt)

cmake_minimum_required(VERSION 3.25)
project(Doggystyle VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)

set(VST3_SDK_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../../vendors/vst3sdk" CACHE PATH "Path to Steinberg VST3 SDK")

if(NOT EXISTS "${VST3_SDK_PATH}/base")
  message(FATAL_ERROR "VST3 SDK not found at ${VST3_SDK_PATH}. Fetch it from the repo root with:\n  git submodule update --init --recursive vendors/vst3sdk")
endif()

# Transformer and tube colour (header-only, shared with The Stripper).
if(NOT TARGET hardware_emulation)
  add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../shared/hardware_emulation ${CMAKE_CURRENT_BINARY_DIR}/hardware_emulation)
endif()

# ---------------------------------------------------------------------------
# Tests (CTest)
# ---------------------------------------------------------------------------
add_executable(doggystyle_tests
  tests/test_doggystyle.cpp
  src/dsp/slap_comp.cpp
  src/dsp/thump_comp.cpp
  src/dsp/parallel_comp.cpp
)
target_include_directories(doggystyle_tests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/src
  ${VST3_SDK_PATH}
)
target_link_libraries(doggystyle_tests PRIVATE hardware_emulation)
add_test(NAME doggystyle_tests COMMAND doggystyle_tests)
