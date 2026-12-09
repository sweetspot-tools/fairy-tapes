# Fairy Tapes shared UI: the tape font data files (shared/ui/assets/fonts/tape_*.glyphs) next to each plug-in.
#
# The glyph outlines are not compiled into any module: they are separate data under the fonts' own licences (SIL OFL 1.1
# for Zeyada, Apache 2.0 for Rock Salt and Homemade Apple), copied with the three licence texts into the bundle's
# Contents/Resources, where VSTGUI finds panel_grain.png too; the editor reads them when it opens
# (FairyTapes::Ui::loadBundledTapeFonts).
#
#   include(<repo>/shared/ui/cmake/FairyUiTapeFonts.cmake)
#   fairy_ui_add_tape_fonts(<plugin target> <bundle dir>)
#       POST_BUILD copy of the files, plus two CTest checks: <target>_tape_fonts_in_bundle (the files are in Resources,
#       identical to the repo's) and <target>_no_embedded_glyphs (the module holds none of the outlines).
#   target_link_libraries(<test or tool> PRIVATE fairy_ui_tape_fonts_preload)
#       for tests and render tools, which have no bundle: loads the fonts from shared/ui/assets/fonts at start-up.

set(FAIRY_UI_FONTS_DIR "${CMAKE_CURRENT_LIST_DIR}/../assets/fonts")
cmake_path(NORMAL_PATH FAIRY_UI_FONTS_DIR)
set(FAIRY_UI_TAPE_FONT_FILES
  "${FAIRY_UI_FONTS_DIR}/tape_zeyada.glyphs"
  "${FAIRY_UI_FONTS_DIR}/tape_rocksalt.glyphs"
  "${FAIRY_UI_FONTS_DIR}/tape_homemade.glyphs"
  "${FAIRY_UI_FONTS_DIR}/LICENSE-Zeyada-OFL.txt"
  "${FAIRY_UI_FONTS_DIR}/LICENSE-RockSalt-Apache-2.0.txt"
  "${FAIRY_UI_FONTS_DIR}/LICENSE-HomemadeApple-Apache-2.0.txt")
set(FAIRY_UI_TAPE_FONTS_CHECK "${CMAKE_CURRENT_LIST_DIR}/check_tape_fonts.cmake")

if(NOT TARGET fairy_ui_tape_fonts_preload)
  add_library(fairy_ui_tape_fonts_preload OBJECT "${CMAKE_CURRENT_LIST_DIR}/../tests/tape_fonts_preload.cpp")
  target_include_directories(fairy_ui_tape_fonts_preload PUBLIC "${CMAKE_CURRENT_LIST_DIR}/../include")
  target_compile_features(fairy_ui_tape_fonts_preload PUBLIC cxx_std_20)
  target_compile_definitions(fairy_ui_tape_fonts_preload PRIVATE FAIRY_UI_FONTS_DIR="${FAIRY_UI_FONTS_DIR}/")
endif()

function(fairy_ui_add_tape_fonts target bundle)
  add_custom_command(TARGET ${target} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${bundle}/Contents/Resources"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${FAIRY_UI_TAPE_FONT_FILES} "${bundle}/Contents/Resources/"
    VERBATIM)
  add_test(NAME ${target}_tape_fonts_in_bundle
    COMMAND ${CMAKE_COMMAND} -DMODE=bundle "-DRESOURCES=${bundle}/Contents/Resources" "-DFONTS=${FAIRY_UI_FONTS_DIR}"
            -P "${FAIRY_UI_TAPE_FONTS_CHECK}")
  add_test(NAME ${target}_no_embedded_glyphs
    COMMAND ${CMAKE_COMMAND} -DMODE=module "-DMODULE=$<TARGET_FILE:${target}>" "-DFONTS=${FAIRY_UI_FONTS_DIR}"
            -P "${FAIRY_UI_TAPE_FONTS_CHECK}")
  set_tests_properties(${target}_tape_fonts_in_bundle ${target}_no_embedded_glyphs PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:")
endfunction()
