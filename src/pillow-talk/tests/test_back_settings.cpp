/**
 * Fairy Tapes · Pillow Talk — the contents of the back panel (ui/back_settings.h): SETTINGS exactly as the preview
 * (pillow_rack.html: APPEARANCE wear, notes layer, tape font, values font, look, size; BEHAVIOUR display window, display
 * peaks, tempo fallback, recall marks, mark now), the current values from the preferences and the instance behaviour, what a choice changes, and
 * that the content fits the plug-in's back geometry (ui/back_layout.h). Build target: pillow_talk_back_settings_tests.
 */
#include "ui/back_layout.h"
#include "ui/back_settings.h"
#include "ui/editor_size.h"
#include "ui/routing_diagram.h"

#include <cstdio>
#include <string>
#include <vector>

using namespace FairyTapes::PillowTalk;
using namespace FairyTapes::PillowTalk::Ui;
using FairyTapes::Ui::BackColumn;
using FairyTapes::Ui::BackItemKind;
using FairyTapes::Ui::WearLevel;

namespace {
int g_failed = 0, g_passed = 0;

#define ASSERT_TRUE(expr) do { \
  if (!(expr)) { \
    std::fprintf(stderr, "  FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #expr); \
    ++g_failed; return; \
  } \
} while(0)
#define RUN_TEST(fn) do { const int before = g_failed; fn(); if (g_failed == before) ++g_passed; } while(0)

const FairyTapes::Ui::BackItem* item(const FairyTapes::Ui::BackContent& c, int key) {
  const int i = FairyTapes::Ui::findItem(c, key);
  return i < 0 ? nullptr : &c.items[static_cast<std::size_t>(i)];
}

void test_settings_are_the_preview_ones() {
  const auto c = backContent(Prefs{}, Behaviour{});
  ASSERT_TRUE(FairyTapes::Ui::backContentProblems(c, kBackLayout).empty());   // the 1000 x 470 back of this plug-in
  ASSERT_TRUE(c.headerLine == "PILLOW TALK  \xC2\xB7  TAPE ECHO VST3");
  ASSERT_TRUE(c.tabs.size() == 3 && c.tabs[0].label == "SETTINGS" && c.tabs[1].label == "ROUTING" && c.tabs[2].label == "CREDITS");
  ASSERT_TRUE(c.tabs[1].kind == FairyTapes::Ui::BackTabKind::Routing && !c.routing.flow.empty());   // the preview's diagram
  struct Row { int key; BackColumn col; BackItemKind kind; const char* label; std::vector<std::string> options; };
  const std::vector<Row> rows = {
      {kSetWear, BackColumn::Appearance, BackItemKind::Choice, "WEAR", {"OFF", "LIGHT", "HEAVY"}},
      {kSetNotes, BackColumn::Appearance, BackItemKind::Choice, "NOTES LAYER", {"HIDE", "SHOW"}},
      {kSetTapeFont, BackColumn::Appearance, BackItemKind::Stepper, "TAPE FONT", {"Zeyada", "Rock Salt", "Homemade Apple"}},
      {kSetValuesFont, BackColumn::Appearance, BackItemKind::Choice, "VALUES FONT", {"STANDARD", "TAPE FONT"}},
      {kSetLook, BackColumn::Appearance, BackItemKind::Button, "LOOK", {"RE-ROLL"}},
      {kSetSize, BackColumn::Appearance, BackItemKind::Choice, "SIZE", {"75 %", "90 %", "100 %", "125 %"}},
      {kSetDisplayWindow, BackColumn::Behaviour, BackItemKind::Choice, "DISPLAY WINDOW", {"3 S", "6 S", "12 S"}},
      {kSetDisplayPeaks, BackColumn::Behaviour, BackItemKind::Choice, "DISPLAY PEAKS", {"OFF", "1.5 S", "3 S"}},
      {kSetTempoFallback, BackColumn::Behaviour, BackItemKind::Choice, "TEMPO FALLBACK", {"90", "100", "120", "140"}},
      {kSetRecallMode, BackColumn::Behaviour, BackItemKind::Choice, "RECALL MARKS", {"AUTO", "MANUAL"}},   // The Stripper's
      {kSetMarkNow, BackColumn::Behaviour, BackItemKind::Button, "MARK NOW", {"MARK NOW"}},
  };
  ASSERT_TRUE(c.items.size() == rows.size());
  for (std::size_t i = 0; i < rows.size(); ++i) {
    const auto& it = c.items[i];   // in the preview's order
    ASSERT_TRUE(it.key == rows[i].key && it.column == rows[i].col && it.kind == rows[i].kind);
    ASSERT_TRUE(it.label == rows[i].label && it.options == rows[i].options);
  }
  ASSERT_TRUE(item(c, kSetTapeFont)->tapeFontOptions);
  ASSERT_TRUE(item(c, kSetValuesFont)->cellWidth == 118 && item(c, kSetTempoFallback)->cellWidth == 63);
  ASSERT_TRUE(item(c, kSetLook)->note == "new wear, dirt and screws");
  ASSERT_TRUE(item(c, kSetRecallMode)->hint == "auto: set at every load");
  // hints short enough for the label column (measured in tests/test_editor.cpp)
  ASSERT_TRUE(item(c, kSetNotes)->hint == "pen marks on the knobs" && item(c, kSetDisplayWindow)->hint == "time on the ducking display");
  ASSERT_TRUE(item(c, kSetTempoFallback)->hint == "BPM if the host sends none" && item(c, kSetMarkNow)->hint == "marks at the current values");
  ASSERT_TRUE(item(c, kSetRecallMode)->cellWidth == 84 && item(c, kSetMarkNow)->cellWidth == 120);
  ASSERT_TRUE(c.notes.size() == 4);
  ASSERT_TRUE(c.notes[3].find("Alt + double-click returns it to the recalled value") != std::string::npos);
  ASSERT_TRUE(c.credits.title == "PILLOW TALK");
}

void test_current_values_are_selected() {
  Prefs p;
  p.wear = WearLevel::Heavy;
  p.notes = false;
  p.tapeFont = TapeFont::HomemadeApple;
  p.handwrittenValues = false;
  Behaviour b;
  b.displayWindow = 2;
  b.displayPeaks = 0;
  const auto c = backContent(p, b);
  ASSERT_TRUE(item(c, kSetWear)->selected == 2 && item(c, kSetNotes)->selected == 0);
  ASSERT_TRUE(item(c, kSetTapeFont)->selected == 2 && item(c, kSetValuesFont)->selected == 0);
  ASSERT_TRUE(item(c, kSetDisplayWindow)->selected == 2 && item(c, kSetDisplayPeaks)->selected == 0);
  ASSERT_TRUE(item(c, kSetTempoFallback)->selected == 2 && item(c, kSetRecallMode)->selected == 0);   // Auto by default
  b.recallMode = 1;
  ASSERT_TRUE(item(backContent(p, b), kSetRecallMode)->selected == 1 && selectedFor(kSetRecallMode, p, b) == 1);
  b.recallMode = 7;   // unknown: shown as Auto
  ASSERT_TRUE(selectedFor(kSetRecallMode, p, b) == 0);
  b.recallMode = 0;
  const auto d = backContent(Prefs{}, Behaviour{});   // defaults: Light, show, Zeyada, tape font, 6 s, 1.5 s
  ASSERT_TRUE(item(d, kSetWear)->selected == 1 && item(d, kSetNotes)->selected == 1 && item(d, kSetValuesFont)->selected == 1);
  ASSERT_TRUE(item(d, kSetDisplayWindow)->selected == 1 && item(d, kSetDisplayPeaks)->selected == 1);
  for (int key : {kSetWear, kSetNotes, kSetTapeFont, kSetValuesFont, kSetDisplayWindow, kSetDisplayPeaks, kSetTempoFallback})
    ASSERT_TRUE(selectedFor(key, p, b) == item(c, key)->selected);
}

void test_applying_a_choice() {
  Prefs p;
  Behaviour b;
  ASSERT_TRUE(applySetting(kSetWear, 0, p, b) == SettingTarget::Prefs && p.wear == WearLevel::Off);
  ASSERT_TRUE(applySetting(kSetNotes, 0, p, b) == SettingTarget::Prefs && !p.notes);
  ASSERT_TRUE(applySetting(kSetTapeFont, 1, p, b) == SettingTarget::Prefs && p.tapeFont == TapeFont::RockSalt);
  ASSERT_TRUE(applySetting(kSetValuesFont, 0, p, b) == SettingTarget::Prefs && !p.handwrittenValues);
  ASSERT_TRUE(applySetting(kSetDisplayWindow, 0, p, b) == SettingTarget::Behaviour && b.displayWindow == 0);
  ASSERT_TRUE(applySetting(kSetDisplayPeaks, 2, p, b) == SettingTarget::Behaviour && b.displayPeaks == 2);
  ASSERT_TRUE(applySetting(kSetTempoFallback, 0, p, b) == SettingTarget::Behaviour && b.tempoFallbackBpm == 90.f);
  ASSERT_TRUE(applySetting(kSetTempoFallback, 3, p, b) == SettingTarget::Behaviour && b.tempoFallbackBpm == 140.f);
  ASSERT_TRUE(selectedFor(kSetTempoFallback, p, b) == 3);
  ASSERT_TRUE(applySetting(kSetTempoFallback, 2, p, b) == SettingTarget::Behaviour && b.tempoFallbackBpm == 120.f);
  ASSERT_TRUE(applySetting(kSetRecallMode, 1, p, b) == SettingTarget::Behaviour && b.recallMode == 1);
  ASSERT_TRUE(applySetting(kSetRecallMode, 2, p, b) == SettingTarget::None && b.recallMode == 1);
  ASSERT_TRUE(applySetting(kSetMarkNow, 0, p, b) == SettingTarget::None);   // a button: the editor marks
  // out of range or unknown: nothing changes
  const Prefs before = p;
  const Behaviour beforeB = b;
  ASSERT_TRUE(applySetting(kSetWear, 3, p, b) == SettingTarget::None && p.wear == before.wear);
  ASSERT_TRUE(applySetting(kSetDisplayWindow, -1, p, b) == SettingTarget::None && b.displayWindow == beforeB.displayWindow);
  ASSERT_TRUE(applySetting(kSetLook, 0, p, b) == SettingTarget::None);   // a button, not a choice
  ASSERT_TRUE(applySetting(12345, 0, p, b) == SettingTarget::None);
}
// SIZE (DESIGN_SYSTEM, every plug-in its own): the sixth APPEARANCE row, 75 / 90 / 100 / 125 %, the preference of this
// plug-in (Prefs::size, key size= in PillowTalk.prefs, default 100); a click changes only that field, never the behaviour.
void test_size_row() {
  using FairyTapes::Ui::EditorSize;
  const EditorSize sizes[] = {EditorSize::S75, EditorSize::S90, EditorSize::S100, EditorSize::S125};
  ASSERT_TRUE(Prefs{}.size == EditorSize::S100);
  ASSERT_TRUE(item(backContent(Prefs{}, Behaviour{}), kSetSize)->selected == 2);
  for (int i = 0; i < 4; ++i) {
    Prefs p;
    p.size = sizes[i];
    const auto c = backContent(p, Behaviour{});
    const auto* it = item(c, kSetSize);
    ASSERT_TRUE(it != nullptr && c.items[5].key == kSetSize);   // right after LOOK
    ASSERT_TRUE(it->label == "SIZE" && it->kind == BackItemKind::Choice && it->column == BackColumn::Appearance);
    ASSERT_TRUE(it->hint == "editor size of this plugin" && it->cellWidth == 63);
    ASSERT_TRUE(it->selected == i && selectedFor(kSetSize, p, Behaviour{}) == i);
    const auto problems = FairyTapes::Ui::backContentProblems(c, kBackLayout);
    for (const std::string& problem : problems) std::fprintf(stderr, "  back content: %s\n", problem.c_str());
    ASSERT_TRUE(problems.empty());
    Prefs q;
    q.wear = WearLevel::Heavy;
    q.notes = false;
    Behaviour b;
    b.displayWindow = 2;
    ASSERT_TRUE(applySetting(kSetSize, i, q, b) == SettingTarget::Prefs);
    ASSERT_TRUE(q.size == sizes[i] && q.wear == WearLevel::Heavy && !q.notes && b.displayWindow == 2);
  }
  Prefs p;
  Behaviour b;
  for (int bad : {-1, 4, 99}) ASSERT_TRUE(applySetting(kSetSize, bad, p, b) == SettingTarget::None && p.size == EditorSize::S100);
  // the window: logical 1000 x 470 x host factor x SIZE (470 x 0.75 = 352.5 and 470 x 1.25 = 587.5 round up)
  ASSERT_TRUE(scaledEditorSize(1.0).width == 1000 && scaledEditorSize(1.0).height == 470);
  ASSERT_TRUE(scaledEditorSize(1.0, EditorSize::S90).width == 900 && scaledEditorSize(1.0, EditorSize::S90).height == 423);
  ASSERT_TRUE(scaledEditorSize(1.0, EditorSize::S75).width == 750 && scaledEditorSize(1.0, EditorSize::S75).height == 353);
  ASSERT_TRUE(scaledEditorSize(1.0, EditorSize::S125).width == 1250 && scaledEditorSize(1.0, EditorSize::S125).height == 588);
  ASSERT_TRUE(scaledEditorSize(2.0, EditorSize::S90).width == 1800 && scaledEditorSize(2.0, EditorSize::S90).height == 846);
  ASSERT_TRUE(scaledEditorSize(0.0, EditorSize::S125).width == 1250);   // a bad host factor counts as 1
}

// The back geometry of Pillow Talk (ui/back_layout.h): the short template (Back::kShort) with room for six APPEARANCE rows
// (SIZE is the sixth): taller SETTINGS columns, a row every 34 px, NOTES lower; CREDITS and ROUTING as kShort.
void test_back_layout_fits_six_rows() {
  using namespace FairyTapes::Ui;
  const BackLayout& L = kBackLayout;
  const BackLayout& S = Back::kShort;
  ASSERT_TRUE(L.height == kEditorHeight && L.width == kEditorWidth && L.maxRows >= 6);
  ASSERT_TRUE(L.rowStep >= Back::kRowHeight + 12);  // rows never touch, a hint (baseline 32 px under its row top, 10 px
  ASSERT_TRUE(L.rowStep - 32 >= 4);                  // text) clears the next row's control and label
  ASSERT_TRUE(L.firstRowY >= L.subtitleBaseline + 8);
  // every APPEARANCE row, its control and its hint (baseline 32 px under the row top) inside the box, with a margin
  for (int row = 0; row < 6; ++row) {
    const double y = itemRowY(row, L);
    ASSERT_TRUE(y >= L.subtitleBaseline + 8);
    ASSERT_TRUE(y + 32 + 6 <= L.appearance.y + L.appearance.h);   // the hint's descenders stay off the bottom border
  }
  // the boxes do not overlap and stay inside the panel
  ASSERT_TRUE(L.appearance.y + L.appearance.h + 8 <= L.notes.y && L.behaviour.h == L.appearance.h);
  ASSERT_TRUE(L.notes.y + L.notes.h <= L.height - 16);
  ASSERT_TRUE(L.notesFirstBaseline > L.notes.y + 16 && L.notesFirstBaseline + 3 * L.notesStep + 6 <= L.notes.y + L.notes.h);
  // the other tabs are kShort's
  ASSERT_TRUE(L.creditsTitle.y == S.creditsTitle.y && L.components.h == S.components.h && L.notices.y == S.notices.y);
  ASSERT_TRUE(L.flow.h == S.flow.h && L.legend.y == S.legend.y && L.custom.h == S.custom.h && L.headerRight == S.headerRight);
}

void test_reroll_gives_a_new_look_and_keeps_the_behaviour() {
  Decor d;
  d.seed = 1234;
  d.screwAngles[0] = 45.f;
  d.screwAngles[3] = 300.f;
  d.tapeTexts = {"VOX", "", "take 3"};
  d.behaviour.displayWindow = 2;
  d.behaviour.tempoFallbackBpm = 90.f;
  const Decor r = rerolledDecor(d, 777);
  ASSERT_TRUE(r.seed == 777);
  for (float a : r.screwAngles) ASSERT_TRUE(a == 0.f);        // the screws as the new seed makes them
  ASSERT_TRUE(r.tapeTexts.empty());                           // blank tapes
  ASSERT_TRUE(r.behaviour.displayWindow == 2 && r.behaviour.tempoFallbackBpm == 90.f);   // not part of the look
  ASSERT_TRUE(rerolledDecor(d, 1234).seed != 1234 && rerolledDecor(d, 1234).seed != 0);   // always another seed
  ASSERT_TRUE(rerolledDecor(d, 0).seed != 0 && rerolledDecor(d, 0).seed != 1234);
}
// The VOICE display point is the envelope after the detector's vocal band-pass (engine.cpp): in the diagram the BAND block
// comes before the VOICE tap, and the tap before the AUTO DUCK detector.
void test_routing_voice_point_after_the_band_pass() {
  const auto r = pillowRouting();
  const FairyTapes::Ui::RoutingPrim *band = nullptr, *voice = nullptr, *duck = nullptr;
  for (const auto& p : r.flow) {
    if (p.kind != FairyTapes::Ui::RoutingPrim::Kind::Text) continue;
    if (p.text == "BAND") band = &p;
    if (p.text == "VOICE") voice = &p;
    if (p.text == "AUTO DUCK") duck = &p;
  }
  ASSERT_TRUE(band != nullptr && voice != nullptr && duck != nullptr);
  ASSERT_TRUE(band->x < voice->x && voice->x < duck->x);
}

} // namespace

int main() {
  RUN_TEST(test_settings_are_the_preview_ones);
  RUN_TEST(test_current_values_are_selected);
  RUN_TEST(test_applying_a_choice);
  RUN_TEST(test_size_row);
  RUN_TEST(test_back_layout_fits_six_rows);
  RUN_TEST(test_reroll_gives_a_new_look_and_keeps_the_behaviour);
  RUN_TEST(test_routing_voice_point_after_the_band_pass);
  std::printf("%d passed, %d failed\n", g_passed, g_failed);
  return g_failed ? 1 : 0;
}
