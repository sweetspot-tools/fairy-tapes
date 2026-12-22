# Fairy Tapes · hardware_emulation — transformer and tube colour stages shared by plugins (header-only).
# Ported from Dusk Audio Multi-Comp (GPL-3.0), see THIRD_PARTY.md.
#
# Usage from a plugin CMakeLists.txt:
#   if(NOT TARGET hardware_emulation)
#     add_subdirectory(../../shared/hardware_emulation hardware_emulation)
#   endif()
#   target_link_libraries(my_plugin PRIVATE hardware_emulation)

add_library(hardware_emulation INTERFACE)
target_compile_features(hardware_emulation INTERFACE cxx_std_20)
target_include_directories(hardware_emulation INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)

add_executable(hardware_emulation_tests tests/test_transformer.cpp)
target_link_libraries(hardware_emulation_tests PRIVATE hardware_emulation)
add_test(NAME hardware_emulation_tests COMMAND hardware_emulation_tests)
