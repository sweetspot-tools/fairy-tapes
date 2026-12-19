# Fairy Tapes shared UI: header-only control math (no VSTGUI dependency) and
# the code-drawn VSTGUI controls (fairy_ui_widgets).
cmake_minimum_required(VERSION 3.25)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The tape font data files: fairy_ui_add_tape_fonts() and fairy_ui_tape_fonts_preload (also included by each plug-in).
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/FairyUiTapeFonts.cmake)

add_library(fairy_ui INTERFACE)
target_include_directories(fairy_ui INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(fairy_ui INTERFACE cxx_std_20)

add_executable(fairy_ui_tests tests/test_knob_math.cpp)
target_link_libraries(fairy_ui_tests PRIVATE fairy_ui)
add_test(NAME fairy_ui_tests COMMAND fairy_ui_tests)

add_executable(fairy_ui_meter_math_tests tests/test_meter_math.cpp)
target_link_libraries(fairy_ui_meter_math_tests PRIVATE fairy_ui)
add_test(NAME fairy_ui_meter_math_tests COMMAND fairy_ui_meter_math_tests)

add_executable(fairy_ui_editor_size_tests tests/test_editor_size.cpp)
target_link_libraries(fairy_ui_editor_size_tests PRIVATE fairy_ui)
add_test(NAME fairy_ui_editor_size_tests COMMAND fairy_ui_editor_size_tests)

add_executable(fairy_ui_rack_geometry_tests tests/test_rack_geometry.cpp)
target_link_libraries(fairy_ui_rack_geometry_tests PRIVATE fairy_ui)
add_test(NAME fairy_ui_rack_geometry_tests COMMAND fairy_ui_rack_geometry_tests)

add_executable(fairy_ui_control_wear_tests tests/test_control_wear.cpp)
target_link_libraries(fairy_ui_control_wear_tests PRIVATE fairy_ui)
add_test(NAME fairy_ui_control_wear_tests COMMAND fairy_ui_control_wear_tests)

add_executable(fairy_ui_sanitize_tests tests/test_sanitize.cpp)
target_link_libraries(fairy_ui_sanitize_tests PRIVATE fairy_ui)
add_test(NAME fairy_ui_sanitize_tests COMMAND fairy_ui_sanitize_tests)

add_executable(fairy_ui_wear_tests tests/test_wear.cpp)
target_link_libraries(fairy_ui_wear_tests PRIVATE fairy_ui)
add_test(NAME fairy_ui_wear_tests COMMAND fairy_ui_wear_tests)

# Common preferences file (Common.prefs): parsing and limits, update that keeps other plug-ins' lines, atomic write, path.
add_executable(fairy_ui_common_prefs_tests tests/test_common_prefs.cpp)
target_link_libraries(fairy_ui_common_prefs_tests PRIVATE fairy_ui)
add_test(NAME fairy_ui_common_prefs_tests COMMAND fairy_ui_common_prefs_tests)

add_executable(fairy_ui_silkscreen_tests tests/test_silkscreen.cpp)
target_link_libraries(fairy_ui_silkscreen_tests PRIVATE fairy_ui)
add_test(NAME fairy_ui_silkscreen_tests COMMAND fairy_ui_silkscreen_tests)

# Tape fonts as vector paths (read from shared/ui/assets/fonts/tape_*.glyphs): measuring, layout with variation, fitting.
add_executable(fairy_ui_tape_font_tests tests/test_tape_font.cpp)
target_link_libraries(fairy_ui_tape_font_tests PRIVATE fairy_ui)
target_compile_definitions(fairy_ui_tape_font_tests PRIVATE FAIRY_UI_FONTS_DIR="${FAIRY_UI_FONTS_DIR}/")
add_test(NAME fairy_ui_tape_font_tests COMMAND fairy_ui_tape_font_tests)

# The same without the data files: fallback metrics, loading once from several threads.
add_executable(fairy_ui_tape_font_fallback_tests tests/test_tape_font_fallback.cpp)
target_link_libraries(fairy_ui_tape_font_fallback_tests PRIVATE fairy_ui)
find_package(Threads REQUIRED)
target_link_libraries(fairy_ui_tape_font_fallback_tests PRIVATE Threads::Threads)
add_test(NAME fairy_ui_tape_font_fallback_tests COMMAND fairy_ui_tape_font_fallback_tests)

# The data files of the tape fonts (shared/ui/assets/fonts/tape_*.glyphs): the outlines, bounded parsing, corrupt files.
add_executable(fairy_ui_tape_glyph_file_tests tests/test_tape_glyph_file.cpp)
target_link_libraries(fairy_ui_tape_glyph_file_tests PRIVATE fairy_ui)
target_compile_definitions(fairy_ui_tape_glyph_file_tests PRIVATE FAIRY_UI_FONTS_DIR="${FAIRY_UI_FONTS_DIR}/")
add_test(NAME fairy_ui_tape_glyph_file_tests COMMAND fairy_ui_tape_glyph_file_tests)

# Writable paper tape: text rules and the seeded paper body.
add_executable(fairy_ui_tape_tests tests/test_tape.cpp)
target_link_libraries(fairy_ui_tape_tests PRIVATE fairy_ui)
add_test(NAME fairy_ui_tape_tests COMMAND fairy_ui_tape_tests)

# The four panel screws: seeded look (the same as The Stripper's), missing screw, turning by dragging.
add_executable(fairy_ui_screw_tests tests/test_screws.cpp)
target_link_libraries(fairy_ui_screw_tests PRIVATE fairy_ui)
add_test(NAME fairy_ui_screw_tests COMMAND fairy_ui_screw_tests)

# Recall marks (pen marks on the knob scales, mandatory for every plug-in): visibility, stroke, load / Mark now rules.
add_executable(fairy_ui_recall_marks_tests tests/test_recall_marks.cpp)
target_link_libraries(fairy_ui_recall_marks_tests PRIVATE fairy_ui)
add_test(NAME fairy_ui_recall_marks_tests COMMAND fairy_ui_recall_marks_tests)

# The back of the panel (SETTINGS, CREDITS, ...): the fixed template, the plug-in's items and credits, hit tests, wrapping.
add_executable(fairy_ui_routing_tests tests/test_routing.cpp)
target_link_libraries(fairy_ui_routing_tests PRIVATE fairy_ui)
add_test(NAME fairy_ui_routing_tests COMMAND fairy_ui_routing_tests)

add_executable(fairy_ui_back_panel_tests tests/test_back_panel.cpp)
target_link_libraries(fairy_ui_back_panel_tests PRIVATE fairy_ui)
add_test(NAME fairy_ui_back_panel_tests COMMAND fairy_ui_back_panel_tests)

# The turn of the panel (front <-> back): pose and progress, about 0.8 s.
add_executable(fairy_ui_flip_tests tests/test_flip.cpp)
target_link_libraries(fairy_ui_flip_tests PRIVATE fairy_ui)
add_test(NAME fairy_ui_flip_tests COMMAND fairy_ui_flip_tests)

# NAM model source: folder scan (limits, symlink loops, cancel), the scan thread's lifetime, filtering, name display.
add_executable(fairy_ui_model_source_tests tests/test_model_source.cpp)
target_link_libraries(fairy_ui_model_source_tests PRIVATE fairy_ui fairy_ui_tape_fonts_preload Threads::Threads)   # truncateToWidth comes from the common tape kit
add_test(NAME fairy_ui_model_source_tests COMMAND fairy_ui_model_source_tests)

# Code-drawn VSTGUI controls and optional bitmap skin.
add_library(fairy_ui_widgets STATIC src/controls.cpp src/skin.cpp src/meters.cpp src/rack_controls.cpp
  src/draw_util.cpp src/wear_view.cpp src/silkscreen_view.cpp src/tape_draw.cpp src/screw_view.cpp
  src/back_widgets.cpp src/back_view.cpp src/flip_view.cpp src/recall_marks_view.cpp src/limited_text_edit.cpp
  src/browser_widgets.cpp src/model_browser.cpp)
target_include_directories(fairy_ui_widgets PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(fairy_ui_widgets PUBLIC fairy_ui vstgui_support)
# Linked into plugin modules (shared objects). Hidden like the modules themselves, so its symbols and statics stay private
# to each plug-in binary (no STB_GNU_UNIQUE objects shared with another Fairy Tapes plug-in in the same Linux host).
set_target_properties(fairy_ui_widgets PROPERTIES POSITION_INDEPENDENT_CODE ON
  CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
# VSTGUI headers use multi-character constants; the SDK silences this only in its own directories.
target_compile_options(fairy_ui_widgets PUBLIC $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wno-multichar>)

# Meter control behaviour that does not need a window (links the VSTGUI-based widgets library).
add_executable(fairy_ui_meter_control_tests tests/test_meter_controls.cpp)
target_link_libraries(fairy_ui_meter_control_tests PRIVATE fairy_ui_widgets)
add_test(NAME fairy_ui_meter_control_tests COMMAND fairy_ui_meter_control_tests)

# Knob double-click gestures (default value, Alt + double click recall).
add_executable(fairy_ui_knob_gesture_tests tests/test_knob_gestures.cpp)
target_link_libraries(fairy_ui_knob_gesture_tests PRIVATE fairy_ui_widgets)
add_test(NAME fairy_ui_knob_gesture_tests COMMAND fairy_ui_knob_gesture_tests)

# Panel layers (wear, silkscreen) that do not need a window: construction, state, click-through.
add_executable(fairy_ui_layer_view_tests tests/test_layer_views.cpp)
target_link_libraries(fairy_ui_layer_view_tests PRIVATE fairy_ui_widgets)
add_test(NAME fairy_ui_layer_view_tests COMMAND fairy_ui_layer_view_tests)

# Panel screw view without a window: hit area, dragging, end of the gesture, cancel.
add_executable(fairy_ui_screw_view_tests tests/test_screw_view.cpp)
target_link_libraries(fairy_ui_screw_view_tests PRIVATE fairy_ui_widgets)
add_test(NAME fairy_ui_screw_view_tests COMMAND fairy_ui_screw_view_tests)

# Back of the panel and its widgets without a window: clicks, callbacks, tabs, refreshes; the flip helper's refusals.
add_executable(fairy_ui_back_view_tests tests/test_back_view.cpp)
target_link_libraries(fairy_ui_back_view_tests PRIVATE fairy_ui_widgets)
add_test(NAME fairy_ui_back_view_tests COMMAND fairy_ui_back_view_tests)

# Recall marks view without a window: which knobs show a mark, hidden knobs, click-through.
add_executable(fairy_ui_recall_marks_view_tests tests/test_recall_marks_view.cpp)
target_link_libraries(fairy_ui_recall_marks_view_tests PRIVATE fairy_ui_widgets)
add_test(NAME fairy_ui_recall_marks_view_tests COMMAND fairy_ui_recall_marks_view_tests)

# Writing with VSTGUI: the font files found in the bundle resources (as panel_grain.png), or missing (system font).
if(UNIX AND NOT APPLE)
  add_executable(fairy_ui_tape_draw_tests tests/test_tape_draw.cpp)
  target_link_libraries(fairy_ui_tape_draw_tests PRIVATE fairy_ui_widgets)
  target_compile_definitions(fairy_ui_tape_draw_tests PRIVATE FAIRY_UI_FONTS_DIR="${FAIRY_UI_FONTS_DIR}/")
  add_test(NAME fairy_ui_tape_draw_bundled_tests COMMAND fairy_ui_tape_draw_tests bundled)
  add_test(NAME fairy_ui_tape_draw_missing_tests COMMAND fairy_ui_tape_draw_tests missing)
endif()

# Text field with a character limit (the tape labels), typed into through a real frame on an X11 window. The window
# part runs only under Xvfb (never on the user's display); without xvfb-run the test is reported as skipped.
if(UNIX AND NOT APPLE)
  add_executable(fairy_ui_limited_text_edit_tests tests/test_limited_text_edit.cpp)
  target_link_libraries(fairy_ui_limited_text_edit_tests PRIVATE fairy_ui_widgets xcb)
  find_program(FAIRY_UI_XVFB_RUN xvfb-run)
  if(FAIRY_UI_XVFB_RUN)
    add_test(NAME fairy_ui_limited_text_edit_tests
      COMMAND ${FAIRY_UI_XVFB_RUN} -a -s "-screen 0 640x480x24" $<TARGET_FILE:fairy_ui_limited_text_edit_tests> --xvfb)
  else()
    add_test(NAME fairy_ui_limited_text_edit_tests COMMAND fairy_ui_limited_text_edit_tests)
  endif()
  set_tests_properties(fairy_ui_limited_text_edit_tests PROPERTIES SKIP_RETURN_CODE 77)
endif()
