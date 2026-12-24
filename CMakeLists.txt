# Fairy Tapes — Suite of VST3 plugins
# Build from this directory: mkdir build && cd build && cmake .. && cmake --build .

cmake_minimum_required(VERSION 3.25)

# macOS: universal binaries (Apple Silicon and Intel) that run from macOS 11. Must stay before project(), which would
# otherwise default both to the build machine. Override with -D (e.g. -DCMAKE_OSX_ARCHITECTURES=arm64 for a faster
# local build). Ignored on the other systems.
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "macOS architectures")
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")

project(FairyTapes VERSION 1.0.0 LANGUAGES CXX)

# VSTGUI enables Objective-C++ only inside its own directory; the plugin targets
# that compile its .mm sources live elsewhere, so enable it for the whole tree.
if(APPLE)
  enable_language(OBJC OBJCXX)
endif()

# Sources are UTF-8 (char32_t literals such as U'…', UI strings with '·'):
# MSVC would otherwise read them in the local code page.
if(MSVC)
  add_compile_options(/utf-8)
  add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:/MP>)   # MSBuild: compile one project's files in parallel
endif()

# Use ccache when it is installed (before any subdirectory, so the SDK gets it too). CI sets the launcher itself.
if(NOT CMAKE_CXX_COMPILER_LAUNCHER)
  find_program(CCACHE_PROGRAM ccache)
  if(CCACHE_PROGRAM)
    set(CMAKE_C_COMPILER_LAUNCHER "${CCACHE_PROGRAM}")
    set(CMAKE_CXX_COMPILER_LAUNCHER "${CCACHE_PROGRAM}")
  endif()
endif()

# VST3 SDK: default path when building from suite root
set(VST3_SDK_PATH "${CMAKE_CURRENT_SOURCE_DIR}/vendors/vst3sdk" CACHE PATH "Path to Steinberg VST3 SDK")

# Build the VST3 SDK libraries (base, pluginterfaces, sdk_common, sdk) from source.
# Examples and hosting samples are off; VSTGUI is on for the plugin editors.
# EXCLUDE_FROM_ALL builds only what plugins link.
set(SMTG_ENABLE_VST3_PLUGIN_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SMTG_ENABLE_VST3_HOSTING_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SMTG_ENABLE_VSTGUI_SUPPORT ON CACHE BOOL "" FORCE)
add_subdirectory(${VST3_SDK_PATH} vst3sdk EXCLUDE_FROM_ALL)

# FUID::generate() in pluginterfaces calls CFUUIDCreate on macOS: test executables
# that link pluginterfaces without the plugin bundle setup need CoreFoundation too.
if(APPLE)
  target_link_libraries(pluginterfaces INTERFACE "-framework CoreFoundation")
endif()

enable_testing()

# SDK sources that many test executables compile in: built once here and reused as $<TARGET_OBJECTS:test_sdk_NAME>.
# The plug-in modules do not use these.
foreach(file
    public.sdk/source/vst/vstinitiids.cpp
    public.sdk/source/vst/hosting/hostclasses.cpp
    public.sdk/source/vst/hosting/pluginterfacesupport.cpp
    public.sdk/source/vst/utility/stringconvert.cpp
    public.sdk/source/common/commonstringconvert.cpp
    public.sdk/source/common/memorystream.cpp
    public.sdk/source/main/moduleinit.cpp
    public.sdk/source/main/pluginfactory.cpp)
  get_filename_component(name ${file} NAME_WE)
  add_library(test_sdk_${name} OBJECT EXCLUDE_FROM_ALL ${VST3_SDK_PATH}/${file})
  target_include_directories(test_sdk_${name} PRIVATE ${VST3_SDK_PATH})
endforeach()
add_subdirectory(src/the-stripper)
add_subdirectory(src/pillow-talk)
add_subdirectory(src/hotline)
add_subdirectory(src/deep-throat)
add_subdirectory(src/happy-ending)
add_subdirectory(src/doggystyle)
add_subdirectory(shared/ui)
