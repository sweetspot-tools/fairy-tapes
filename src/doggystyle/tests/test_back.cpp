/**
 * Fairy Tapes · Doggystyle — the back of the panel without a window: the content for the shared template (ui/back_settings.h),
 * the ROUTING diagram of the spec §7 (ui/routing_diagram.h) and the CREDITS (ui/credits.h). Build target:
 * doggystyle_back_tests.
 */
#include "ui/back_layout.h"
#include "ui/back_settings.h"
#include "ui/credits.h"
#include "ui/editor_size.h"
#include "ui/routing_diagram.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

using namespace FairyTapes::Doggystyle;
using namespace FairyTapes::Doggystyle::Ui;
using FairyTapes::Ui::BackBox;
using FairyTapes::Ui::BackColumn;
using FairyTapes::Ui::BackItemKind;
using FairyTapes::Ui::BackTabKind;
using FairyTapes::Ui::CommonPrefs;
using FairyTapes::Ui::RecallMode;
using FairyTapes::Ui::RoutingPrim;
using FairyTapes::Ui::RoutingPt;
using FairyTapes::Ui::TapeFontId;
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
bool contains(const std::string& hay, const std::string& needle) { return hay.find(needle) != std::string::npos; }

// ---- the diagram's text primitives -------------------------------------------------------------------------------------
std::vector<const RoutingPrim*> texts(const FairyTapes::Ui::RoutingDiagram& d, const std::string& s, double size = -1) {
  std::vector<const RoutingPrim*> out;
  for (const RoutingPrim& p : d)
    if (p.kind == RoutingPrim::Kind::Text && p.text == s && (size < 0 || p.size == size)) out.push_back(&p);
  return out;
}
const RoutingPrim* blockName(const FairyTapes::Ui::RoutingDiagram& d, const std::string& s) {
  const auto v = texts(d, s, 11);   // the module names are the 11 px texts
  return v.size() == 1 ? v[0] : nullptr;
}
// The rectangle of the block whose 11 px name is `t` (the name is inside it), or null.
const RoutingPrim* blockRect(const FairyTapes::Ui::RoutingDiagram& d, const RoutingPrim& t) {
  for (const RoutingPrim& p : d)
    if (p.kind == RoutingPrim::Kind::Rect && t.x > p.x && t.x < p.x + p.w && t.y > p.y && t.y < p.y + p.h) return &p;
  return nullptr;
}
constexpr double kRowY = 204;   // the one row of the diagram (the preview's Y)


// ROUTING (spec §7): IN -> meter IN -> INPUT gain -> detector HP (control only) -> SLAP and THUMP in parallel -> BLEND -> MIX
// with the dry -> NAM -> OUTPUT gain -> meter OUT -> OUT, in the order of the engine (chain.cpp), left to right.
void test_routing_diagram_blocks_in_engine_order() {
  const auto r = doggystyleRouting();
  ASSERT_TRUE(!r.flow.empty());
  const RoutingPrim *slap = blockName(r.flow, "SLAP"), *thump = blockName(r.flow, "THUMP"), *det = blockName(r.flow, "DETECTOR HP"),
                    *blend = blockName(r.flow, "BLEND"), *mix = blockName(r.flow, "MIX"), *nam = blockName(r.flow, "NAM");
  ASSERT_TRUE(slap && thump && det && blend && mix && nam);
  const auto inJack = texts(r.flow, "IN L \xC2\xB7 R"), outJack = texts(r.flow, "OUT L \xC2\xB7 R"), inputGain = texts(r.flow, "INPUT"),
             outputGain = texts(r.flow, "OUTPUT"), inMeter = texts(r.flow, "IN METER"), outMeter = texts(r.flow, "OUT METER"),
             clipIn = texts(r.flow, "CLIP IN"), clipOut = texts(r.flow, "CLIP OUT");
  ASSERT_TRUE(inJack.size() == 1 && outJack.size() == 1 && inputGain.size() == 1 && outputGain.size() == 1);
  ASSERT_TRUE(inMeter.size() == 1 && outMeter.size() == 1 && clipIn.size() == 1 && clipOut.size() == 1);
  // left to right: IN, INPUT gain, its meter, then the detector and the two branches (one column), BLEND, MIX, NAM, OUTPUT gain,
  // OUT meter, OUT
  ASSERT_TRUE(inJack[0]->x < inputGain[0]->x && inputGain[0]->x < inMeter[0]->x && inMeter[0]->x < det->x);
  ASSERT_TRUE(std::fabs(slap->x - thump->x) < 0.5 && std::fabs(slap->x - det->x) < 0.5);   // in parallel, same column
  ASSERT_TRUE(det->x < blend->x && blend->x < mix->x && mix->x < nam->x && nam->x < outputGain[0]->x);
  ASSERT_TRUE(outputGain[0]->x < outMeter[0]->x && outMeter[0]->x < outJack[0]->x);
  ASSERT_TRUE(texts(r.flow, "CLIP IN")[0]->x == inMeter[0]->x && texts(r.flow, "CLIP OUT")[0]->x == outMeter[0]->x);
  // SLAP above, THUMP below, the detector between them (the baselines of the names: 11 px, tags under them)
  ASSERT_TRUE(slap->y < det->y && det->y < thump->y);
  // the module names are on the rectangles of their blocks
  for (const RoutingPrim* t : {slap, thump, det, blend, mix, nam}) ASSERT_TRUE(blockRect(r.flow, *t) != nullptr);
  // the amber tags of the blocks, as in the preview
  ASSERT_TRUE(!texts(r.flow, "FET-style", 9).empty() && !texts(r.flow, "transformer", 9).empty() && !texts(r.flow, "VCA-style", 9).empty() &&
              !texts(r.flow, "tube", 9).empty() && !texts(r.flow, "sidechain only", 9).empty() && !texts(r.flow, "slap / thump", 9).empty() &&
              !texts(r.flow, "dry / comp", 9).empty());
  // BLEND has no arrow in of its own (both branches come in with their arrows at x 450): it is the only block without one
  const RoutingPrim* blendBox = blockRect(r.flow, *blend);
  ASSERT_TRUE(std::fabs(blendBox->x - 450) < 0.5 && std::fabs(blendBox->w - 90) < 0.5);
}

void test_routing_dry_bypass_and_nam_switch() {
  const auto r = doggystyleRouting();
  // the dry comes off the line after the INPUT gain and its meter, runs under the branches and enters MIX from below
  ASSERT_TRUE(texts(r.flow, "DRY", 9).size() == 1);
  const RoutingPrim* mix = blockName(r.flow, "MIX");
  const RoutingPrim* mixBox = blockRect(r.flow, *mix);
  bool dry = false;
  for (const RoutingPrim& p : r.flow)
    if (p.kind == RoutingPrim::Kind::Line && !p.dashed && p.pts.size() >= 4 && p.pts.front().x == 182 && p.pts.front().y == kRowY) {
      dry = p.pts.back().x > mixBox->x && p.pts.back().x < mixBox->x + mixBox->w && p.pts.back().y > mixBox->y + mixBox->h;
      for (const RoutingPt& q : p.pts) dry = dry && q.y <= 316.0 + 1e-9;
    }
  ASSERT_TRUE(dry);
  // the global BYPASS starts at the input (the dot after the IN jack) and ends at the output switch
  ASSERT_TRUE(texts(r.flow, "BYPASS", 9).size() == 1 && !texts(r.flow, "output = input, bit for bit").empty());
  bool bypass = false;
  for (const RoutingPrim& p : r.flow)
    if (p.kind == RoutingPrim::Kind::Line && !p.dashed && p.pts.size() >= 4 && p.pts.front().x == 80 && p.pts.front().y == kRowY &&
        p.pts[1].y < 120 && p.pts.back().x == 880)
      bypass = true;
  ASSERT_TRUE(bypass);
  // the NAM IN switch is drawn in its default position (off): the lever is thrown on the line that jumps the NAM block
  const RoutingPrim* nam = blockName(r.flow, "NAM");
  const RoutingPrim* namBox = blockRect(r.flow, *nam);
  bool thrown = false, jump = false;
  for (const RoutingPrim& p : r.flow) {
    if (p.kind != RoutingPrim::Kind::Line || p.dashed) continue;
    if (p.pts.size() == 2 && p.width < 2 && p.pts[0].x == 690 && p.pts[0].y == kRowY && p.pts[1].y < kRowY - 8 && p.pts[1].x > p.pts[0].x) thrown = true;
    if (p.pts.size() >= 4 && p.pts.front().x == 702 && p.pts.back().x == 818 && p.pts.back().y == kRowY) jump = true;
  }
  ASSERT_TRUE(thrown && jump);
  ASSERT_TRUE(namBox->x > 702 && namBox->x + namBox->w < 818);   // the jump line goes over the whole block
  ASSERT_TRUE(texts(r.flow, "IN", 9).size() == 1);                // the label of the switch
}

void test_routing_detector_is_a_dashed_control_line_that_never_carries_audio() {
  const auto r = doggystyleRouting();
  const RoutingPrim* det = blockName(r.flow, "DETECTOR HP");
  const RoutingPrim* box = blockRect(r.flow, *det);
  int dashed = 0, vertical = 0, horizontalIntoDetector = 0;
  for (const RoutingPrim& p : r.flow)
    if (p.kind == RoutingPrim::Kind::Line && p.dashed) {
      ++dashed;
      if (p.pts.size() == 2 && p.pts[0].x == p.pts[1].x) ++vertical;
      if (p.pts.size() == 2 && p.pts[0].y == p.pts[1].y && p.pts[1].x == box->x) ++horizontalIntoDetector;
    }
  ASSERT_TRUE(dashed == 3 && vertical == 2 && horizontalIntoDetector == 1);   // the feed from the input, and one drop to each branch
  // the two drops are inside the width of the detector block, one up to SLAP and one down to THUMP
  const RoutingPrim *slap = blockName(r.flow, "SLAP"), *thump = blockName(r.flow, "THUMP");
  bool up = false, down = false;
  for (const RoutingPrim& p : r.flow)
    if (p.kind == RoutingPrim::Kind::Line && p.dashed && p.pts.size() == 2 && p.pts[0].x == p.pts[1].x) {
      ASSERT_TRUE(p.pts[0].x > box->x && p.pts[0].x < box->x + box->w);
      up = up || (p.pts[0].y < det->y && p.pts[1].y < p.pts[0].y && p.pts[1].y > slap->y);
      down = down || (p.pts[0].y > det->y && p.pts[1].y > p.pts[0].y && p.pts[1].y < thump->y + 30);
    }
  ASSERT_TRUE(up && down);
}

void test_routing_legend_explains_detector_and_nam_in() {
  const auto r = doggystyleRouting();
  using FairyTapes::Ui::LegendSymbol;
  ASSERT_TRUE((r.legend.symbols == std::vector<LegendSymbol>{LegendSymbol::Module, LegendSymbol::GainStage, LegendSymbol::Switch,
                                                              LegendSymbol::Jack, LegendSymbol::Control, LegendSymbol::MeterPoint}));
  ASSERT_TRUE(r.legend.notes.size() == 2);   // the template takes two
  const std::string all = r.legend.notes[0] + "\n" + r.legend.notes[1];
  ASSERT_TRUE(contains(all, "DETECTOR HP") && contains(all, "never the audio") && contains(all, "BLEND is constant power"));
  ASSERT_TRUE(contains(all, "NAM IN") && contains(all, "off by default") && contains(all, "passes the signal through"));
  for (const std::string& n : r.legend.notes) ASSERT_TRUE(n.size() <= 160);   // one line of 11 px text across the box
}

void test_back_content_valid() {
  const auto c = backContent(CommonPrefs{}, Prefs{});
  const auto problems = FairyTapes::Ui::backContentProblems(c, kBackLayout);
  for (const std::string& p : problems) std::fprintf(stderr, "  problem: %s\n", p.c_str());
  ASSERT_TRUE(problems.empty());
  ASSERT_TRUE(c.headerLine == "DOGGYSTYLE  \xC2\xB7  PARALLEL COMPRESSOR VST3");
  // the same content stays valid with every preference value
  for (WearLevel w : {WearLevel::Off, WearLevel::Light, WearLevel::Heavy})
    for (RecallMode mode : {RecallMode::Auto, RecallMode::Manual}) {
      CommonPrefs cp;
      cp.wear = w;
      cp.recallMarks = mode;
      ASSERT_TRUE(FairyTapes::Ui::backContentProblems(backContent(cp, Prefs{}), kBackLayout).empty());
    }
}

void test_back_layout_matches_the_editor_height() {
  ASSERT_TRUE(&FairyTapes::Ui::backLayoutFor(kEditorHeight) == &FairyTapes::Ui::Back::kShort);
  ASSERT_TRUE(FairyTapes::Ui::Back::kShort.height == kEditorHeight);
  ASSERT_TRUE(kBackLayout.height == kEditorHeight && kBackLayout.width == kEditorWidth);
}

// Doggystyle's back geometry (ui/back_layout.h, the numbers of the preview): APPEARANCE has six rows (the last two RECALL
// MARKS and NAM MODELS), the right column three (MARK NOW, the THIS PLUGIN title, SIZE), a row every 36 px, every row and hint inside its box, the boxes apart, ROUTING as kShort,
// CREDITS with nine component rows.
void test_back_layout_fits_the_settings() {
  using FairyTapes::Ui::Back::kShort;
  const auto& L = kBackLayout;
  ASSERT_TRUE(L.rowStep >= FairyTapes::Ui::Back::kRowHeight + 12 && L.rowStep - 32 >= 4);
  ASSERT_TRUE(L.firstRowY >= L.subtitleBaseline + 8);
  const auto c = backContent(CommonPrefs{}, Prefs{});
  int rows[2] = {0, 0};
  for (std::size_t i = 0; i < c.items.size(); ++i) {
    const int col = c.items[i].column == BackColumn::Appearance ? 0 : 1;
    const int row = FairyTapes::Ui::itemRow(c.items, i);
    rows[col] = std::max(rows[col], row + 1);
    const auto& box = col == 0 ? L.appearance : L.behaviour;
    const double y = FairyTapes::Ui::itemRowY(row, L);
    ASSERT_TRUE(y >= L.subtitleBaseline + 8 && y + 32 + 6 <= box.y + box.h);   // the hint's descenders off the border
  }
  // left: the five common rows and NAM MODELS; right: MARK NOW, the THIS PLUGIN title, SIZE (2026-12-19)
  ASSERT_TRUE(rows[0] == 6 && rows[1] == 3 && L.maxRows >= 6 && FairyTapes::Ui::thisPluginTitleRow(c.items) == 1);
  // the numbers of the preview
  ASSERT_TRUE(L.appearance.x == 24 && L.appearance.y == 102 && L.appearance.w == 462 && L.appearance.h == 254);
  ASSERT_TRUE(L.behaviour.x == 514 && L.behaviour.y == 102 && L.behaviour.w == 462 && L.behaviour.h == 254);
  ASSERT_TRUE(L.notes.x == 24 && L.notes.y == 364 && L.notes.w == 952 && L.notes.h == 88 && L.notesFirstBaseline == 390);
  ASSERT_TRUE(L.firstRowY == 138 && L.rowStep == 36);
  ASSERT_TRUE(L.appearance.y + L.appearance.h + 8 <= L.notes.y && L.behaviour.h == L.appearance.h);
  ASSERT_TRUE(L.notes.y + L.notes.h <= L.height - 12);
  ASSERT_TRUE(L.notesFirstBaseline + L.notesStep * (static_cast<double>(c.notes.size()) - 1) + 6 <= L.notes.y + L.notes.h);
  ASSERT_TRUE(L.notesStep == 18 && c.notes.size() == 4);
  // ROUTING: SIGNAL FLOW as kShort, the LEGEND 4 px taller than kShort's (two note lines inside the box, as the preview: box
  // [24,366,952,86], symbols at y 392, notes from baseline 422 every 16 px)
  ASSERT_TRUE(L.flow.y == kShort.flow.y && L.flow.h == kShort.flow.h && L.legend.y == kShort.legend.y);
  ASSERT_TRUE(L.legend.x == 24 && L.legend.w == 952 && L.legend.h == 86 && L.legendSymbolY == 392 && L.legendNoteBaseline == 422);
  const double lastNote = L.legendNoteBaseline + 16 * (static_cast<double>(doggystyleRouting().legend.notes.size()) - 1);
  ASSERT_TRUE(lastNote + 6 <= L.legend.y + L.legend.h);                 // the descenders of the last note line off the border
  ASSERT_TRUE(L.legend.y + L.legend.h <= L.height - 12 && L.flow.y + L.flow.h + 8 <= L.legend.y);
}

// CREDITS: DOGGYSTYLE [24,102,952,68], COMPONENTS AND LICENSES [24,182,952,184] with nine rows from baseline 212 every 17.5 px,
// NOTICES [24,378,952,74]; the author column at x 520 clears the longest component name.
void test_back_layout_fits_the_credits() {
  const auto& L = kBackLayout;
  const auto c = backContent(CommonPrefs{}, Prefs{});
  ASSERT_TRUE(L.creditsTitle.y == 102 && L.creditsTitle.h == 68 && L.components.y == 182 && L.components.h == 184);
  ASSERT_TRUE(L.notices.y == 378 && L.notices.h == 74 && L.creditAuthorX == 520);
  ASSERT_TRUE(L.versionBaseline == 128 && L.licenseFirstBaseline == 144 && L.licenseStep == 15);
  ASSERT_TRUE(L.noticesFirstBaseline == 404 && L.noticesStep == 17);
  ASSERT_TRUE(L.creditFirstBaseline == 212);
  const int n = static_cast<int>(c.credits.entries.size());
  ASSERT_TRUE(n == 9 && std::fabs(FairyTapes::Ui::creditRowStep(n, L) - 17.5) < 1e-9);
  ASSERT_TRUE(std::fabs(FairyTapes::Ui::creditBaseline(n - 1, n, L) - 352.0) < 1e-9);
  ASSERT_TRUE(FairyTapes::Ui::creditBaseline(n - 1, n, L) + 6 <= L.components.y + L.components.h);
  ASSERT_TRUE(L.versionBaseline > L.creditsTitle.y &&
              L.licenseFirstBaseline + L.licenseStep * (static_cast<double>(c.credits.licenseLines.size()) - 1) + 6 <= L.creditsTitle.y + L.creditsTitle.h);
  ASSERT_TRUE(L.noticesFirstBaseline + L.noticesStep * (static_cast<double>(c.credits.notices.size()) - 1) + 6 <= L.notices.y + L.notices.h);
  ASSERT_TRUE(L.creditsTitle.y + L.creditsTitle.h < L.components.y && L.components.y + L.components.h < L.notices.y &&
              L.notices.y + L.notices.h <= L.height - 12);
  // a name of 13 px bold is about 6.7 px a character: the longest one ends before the author column
  std::size_t longest = 0;
  for (const auto& e : c.credits.entries) longest = std::max(longest, e.name.size());
  ASSERT_TRUE(L.creditNameX + 6.7 * static_cast<double>(longest) < L.creditAuthorX);
}

void test_back_tabs_in_spec_order() {
  const auto c = backContent(CommonPrefs{}, Prefs{});
  ASSERT_TRUE(c.tabs.size() == 3);   // no DEVICES tab: SETTINGS, ROUTING, CREDITS
  ASSERT_TRUE(c.tabs[0].label == "SETTINGS" && c.tabs[0].kind == BackTabKind::Settings);
  ASSERT_TRUE(c.tabs[1].label == "ROUTING" && c.tabs[1].kind == BackTabKind::Routing);
  ASSERT_TRUE(c.tabs[2].label == "CREDITS" && c.tabs[2].kind == BackTabKind::Credits);
  ASSERT_TRUE(FairyTapes::Ui::tabIndexOf(c, BackTabKind::Custom) < 0);
  // the links of the preview: the text right-aligned at 698 / 788 / 878, i.e. the template's boxes end at 700 / 790 / 880 (the text
  // sits 2 px inside), and "<- BACK" at the right edge 966
  ASSERT_TRUE(FairyTapes::Ui::tabLinkBox(0, 3, kBackLayout).x + FairyTapes::Ui::Back::kLinkWidth == 700);
  ASSERT_TRUE(FairyTapes::Ui::tabLinkBox(1, 3, kBackLayout).x + FairyTapes::Ui::Back::kLinkWidth == 790);
  ASSERT_TRUE(FairyTapes::Ui::tabLinkBox(2, 3, kBackLayout).x + FairyTapes::Ui::Back::kLinkWidth == 880);
  ASSERT_TRUE(FairyTapes::Ui::backLinkBox(kBackLayout).x + FairyTapes::Ui::Back::kLinkWidth == 966);
  ASSERT_TRUE(!c.routing.flow.empty());
}

// SETTINGS in the order of the preview: APPEARANCE WEAR, NOTES LAYER, TAPE FONT, VALUES FONT, SIZE; BEHAVIOUR RECALL MARKS,
// MARK NOW, NAM MODELS (the FOLDERS... button, which opens the model browser on the folder list).
void test_settings_rows_and_size_options() {
  const auto c = backContent(CommonPrefs{}, Prefs{});
  struct Row { int key; BackColumn col; BackItemKind kind; const char* label; std::vector<std::string> options; };
  const std::vector<Row> rows = {
      {kSetWear, BackColumn::Appearance, BackItemKind::Choice, "WEAR", {"OFF", "LIGHT", "HEAVY"}},
      {kSetNotes, BackColumn::Appearance, BackItemKind::Choice, "NOTES LAYER", {"HIDE", "SHOW"}},
      {kSetTapeFont, BackColumn::Appearance, BackItemKind::Stepper, "TAPE FONT", {"Zeyada", "Rock Salt", "Homemade Apple"}},
      {kSetValuesFont, BackColumn::Appearance, BackItemKind::Choice, "VALUES FONT", {"STANDARD", "TAPE FONT"}},
      {kSetRecallMode, BackColumn::Appearance, BackItemKind::Choice, "RECALL MARKS", {"AUTO", "MANUAL"}},
      {kSetModelFolders, BackColumn::Appearance, BackItemKind::Button, "NAM MODELS", {"FOLDERS\xE2\x80\xA6"}},   // Common.prefs
      {kSetMarkNow, BackColumn::Behaviour, BackItemKind::Button, "MARK NOW", {"MARK NOW"}},
      {kSetSize, BackColumn::ThisPlugin, BackItemKind::Choice, "SIZE", {"75 %", "90 %", "100 %", "125 %"}},
  };
  ASSERT_TRUE(c.items.size() == rows.size());
  for (std::size_t i = 0; i < rows.size(); ++i) {
    const auto& it = c.items[i];
    ASSERT_TRUE(it.key == rows[i].key && it.column == rows[i].col && it.kind == rows[i].kind && it.label == rows[i].label);
    ASSERT_TRUE(it.options == rows[i].options);
  }
  ASSERT_TRUE(item(c, kSetNotes)->hint == "pen marks on the knobs" && item(c, kSetNotes)->selected == 1);   // SHOW
  ASSERT_TRUE(item(c, kSetRecallMode)->hint == "same for all projects" && item(c, kSetRecallMode)->cellWidth == 84);   // a user preference
  ASSERT_TRUE(item(c, kSetMarkNow)->hint == "marks at the current values" && item(c, kSetMarkNow)->cellWidth == 120);
  ASSERT_TRUE(item(c, kSetModelFolders)->cellWidth == 120);
  // NAM unavailable for now (kNamEnabled, params.h): FOLDERS... is drawn disabled and says why; the folders stay in Common.prefs
  ASSERT_TRUE(item(c, kSetModelFolders)->enabled == kNamEnabled);
  ASSERT_TRUE(item(c, kSetModelFolders)->hint == (kNamEnabled ? "folders for every project" : "NAM is disabled for now"));
  ASSERT_TRUE(item(c, kSetRecallMode)->selected == 0);   // Auto by default
  ASSERT_TRUE(item(c, kSetValuesFont)->selected == 1 && item(c, kSetWear)->selected == 1 && item(c, kSetTapeFont)->selected == 0);

  // SIZE: 75 / 90 / 100 / 125 %, a preference of this plug-in (Prefs::size); a click changes only that field
  using FairyTapes::Ui::EditorSize;
  const EditorSize sizes[] = {EditorSize::S75, EditorSize::S90, EditorSize::S100, EditorSize::S125};
  ASSERT_TRUE(Prefs{}.size == EditorSize::S100 && item(c, kSetSize)->selected == 2);
  for (int i = 0; i < 4; ++i) {
    Prefs p;
    p.size = sizes[i];
    const auto d = backContent(CommonPrefs{}, p);
    const auto* it = item(d, kSetSize);
    ASSERT_TRUE(it->hint == "editor size of this plugin" && it->cellWidth == 63 && it->selected == i &&
                selectedFor(kSetSize, CommonPrefs{}, p) == i);
    CommonPrefs cq;
    cq.wear = WearLevel::Heavy;
    cq.tapeFont = TapeFontId::RockSalt;
    Prefs q;
    ASSERT_TRUE(applySetting(kSetSize, i, cq, q) == SettingTarget::Prefs && q.size == sizes[i]);
    ASSERT_TRUE(cq.wear == WearLevel::Heavy && cq.tapeFont == TapeFontId::RockSalt);   // SIZE never touches the common preferences
  }
  Prefs bad;
  CommonPrefs none;
  for (int i : {-1, 4, 99}) ASSERT_TRUE(applySetting(kSetSize, i, none, bad) == SettingTarget::None && bad.size == EditorSize::S100);
  ASSERT_TRUE(scaledEditorSize(1.0, EditorSize::S90).width == 900 && scaledEditorSize(1.0, EditorSize::S90).height == 423);
  ASSERT_TRUE(scaledEditorSize(-3.0, EditorSize::S125).width == 1250);   // a bad host factor counts as 1
}

// WEAR, NOTES LAYER, VALUES FONT, TAPE FONT and RECALL MARKS are the user's preferences common to the suite
// (CommonPrefs, Common.prefs): each row changes its own field there and nothing else (not the plug-in's Prefs); out of range
// changes nothing.
void test_common_keys_target_common() {
  CommonPrefs c;
  Prefs p;
  const Prefs p0;
  ASSERT_TRUE(applySetting(kSetWear, 0, c, p) == SettingTarget::Common && c.wear == WearLevel::Off);
  ASSERT_TRUE(applySetting(kSetWear, 2, c, p) == SettingTarget::Common && c.wear == WearLevel::Heavy);
  ASSERT_TRUE(applySetting(kSetTapeFont, 2, c, p) == SettingTarget::Common && c.tapeFont == TapeFontId::HomemadeApple);
  ASSERT_TRUE(applySetting(kSetNotes, 0, c, p) == SettingTarget::Common && !c.notesShown);
  ASSERT_TRUE(applySetting(kSetValuesFont, 0, c, p) == SettingTarget::Common && !c.handwrittenValues);
  ASSERT_TRUE(applySetting(kSetRecallMode, 1, c, p) == SettingTarget::Common && c.recallMarks == RecallMode::Manual);
  ASSERT_TRUE(p.size == p0.size);   // the plug-in's own preferences stay as they were
  // one field per row: nothing else changes
  CommonPrefs one;
  applySetting(kSetTapeFont, 1, one, p);
  CommonPrefs expected;
  expected.tapeFont = TapeFontId::RockSalt;
  ASSERT_TRUE(one == expected);
  // the model folders are not on any row of the back (the FOLDERS... button opens the browser): never touched here
  c.modelFoldersConfigured = true;
  c.modelFolders = {"/models"};
  const CommonPrefs before = c;
  ASSERT_TRUE(applySetting(kSetWear, 1, c, p) == SettingTarget::Common);
  ASSERT_TRUE(c.modelFoldersConfigured && c.modelFolders == before.modelFolders && c.recallMarks == before.recallMarks);
  c = before;
  // out of range, buttons and unknown keys: None, nothing changes
  for (int index : {-1, 3, 99}) ASSERT_TRUE(applySetting(kSetWear, index, c, p) == SettingTarget::None);
  ASSERT_TRUE(applySetting(kSetTapeFont, 3, c, p) == SettingTarget::None && applySetting(kSetTapeFont, -1, c, p) == SettingTarget::None);
  ASSERT_TRUE(applySetting(kSetNotes, 2, c, p) == SettingTarget::None && applySetting(kSetValuesFont, 2, c, p) == SettingTarget::None);
  ASSERT_TRUE(applySetting(kSetRecallMode, 2, c, p) == SettingTarget::None && applySetting(kSetRecallMode, -1, c, p) == SettingTarget::None);
  ASSERT_TRUE(applySetting(kSetMarkNow, 0, c, p) == SettingTarget::None && applySetting(kSetModelFolders, 0, c, p) == SettingTarget::None);
  ASSERT_TRUE(applySetting(12345, 0, c, p) == SettingTarget::None);
  ASSERT_TRUE(c == before && p.size == p0.size);
}

// The rows show the common preferences (and SIZE the plug-in's); an unknown key reads 0; the buttons are not choices.
void test_current_values_are_selected() {
  CommonPrefs c;
  c.wear = WearLevel::Heavy;
  c.notesShown = false;
  c.tapeFont = TapeFontId::HomemadeApple;
  c.handwrittenValues = false;
  c.recallMarks = RecallMode::Manual;
  const Prefs p;
  const auto k = backContent(c, p);
  ASSERT_TRUE(item(k, kSetWear)->selected == 2 && item(k, kSetNotes)->selected == 0 && item(k, kSetTapeFont)->selected == 2);
  ASSERT_TRUE(item(k, kSetValuesFont)->selected == 0 && item(k, kSetRecallMode)->selected == 1 && item(k, kSetSize)->selected == 2);
  for (int key : {kSetWear, kSetNotes, kSetTapeFont, kSetValuesFont, kSetRecallMode, kSetSize})
    ASSERT_TRUE(selectedFor(key, c, p) == item(k, key)->selected);
  ASSERT_TRUE(selectedFor(999, c, p) == 0);
  c.recallMarks = RecallMode::Auto;
  ASSERT_TRUE(selectedFor(kSetRecallMode, c, p) == 0);
}

// MARK NOW and NAM MODELS are buttons that change no preference; the model folders are never a row's choice (they are per
// user, in Common.prefs, edited in the browser).
void test_settings_buttons() {
  ASSERT_TRUE(isButtonSetting(kSetMarkNow) && isButtonSetting(kSetModelFolders) && !isButtonSetting(kSetWear) && !isButtonSetting(kSetRecallMode));
  // the keys are distinct
  std::set<int> keys;
  for (const auto& it : backContent(CommonPrefs{}, Prefs{}).items) ASSERT_TRUE(keys.insert(it.key).second);
}

void test_settings_notes_in_english() {
  const auto c = backContent(CommonPrefs{}, Prefs{});
  ASSERT_TRUE(c.notes.size() >= 3 && static_cast<int>(c.notes.size()) <= FairyTapes::Ui::Back::kMaxNotes);
  ASSERT_TRUE(c.notes.size() == 4);
  // the first note: what is the user's (every project, every plug-in); the second: what the project keeps
  ASSERT_TRUE(c.notes[0] == "Appearance settings and RECALL MARKS belong to you: they apply to every project and every Fairy Tapes plugin.");
  ASSERT_TRUE(c.notes[0] == FairyTapes::Ui::Back::kOwnershipNote);   // NAM MODELS is in APPEARANCE: the user's too
  ASSERT_TRUE(c.notes[1] == "The tape writing and MARK NOW are saved in the project, with the parameters.");
  ASSERT_TRUE(!contains(c.notes[1], "Behaviour settings"));   // Doggystyle keeps no behaviour setting in the project
  ASSERT_TRUE(contains(c.notes[3], "Alt + double-click to the recalled value"));
}

// ---- CREDITS --------------------------------------------------------------------------------------------------------------
void test_credits_list_only_used_components() {
  const auto c = backCredits();
  // what the plug-in links and ships: the SDK, VSTGUI, the three tape fonts, the NAM core with its dependencies, the transformer
  // and tube stages (THIRD_PARTY.md, README)
  const std::vector<std::string> expected = {"VST 3 SDK",
                                              "VSTGUI",
                                              "Zeyada (tape font)",
                                              "Rock Salt (tape font)",
                                              "Homemade Apple (tape font)",
                                              "NeuralAmpModelerCore, AudioDSPTools (NAM stage)",
                                              "Eigen (NAM core dependency)",
                                              "nlohmann/json (.nam files)",
                                              "Multi-Comp hardware emulation (transformer, tube)"};
  ASSERT_TRUE(c.entries.size() == expected.size() && kCreditCount == static_cast<int>(expected.size()));
  for (std::size_t i = 0; i < expected.size(); ++i) ASSERT_TRUE(c.entries[i].name == expected[i]);
  ASSERT_TRUE(c.entries[0].author == "Steinberg Media Technologies" && c.entries[0].license == "MIT");
  ASSERT_TRUE(c.entries[1].license == "BSD-3-Clause");
  ASSERT_TRUE(c.entries[2].author == "Kimberly Geswein" && c.entries[2].license == "OFL-1.1");
  ASSERT_TRUE(c.entries[3].author == "Font Diner" && c.entries[3].license == "Apache-2.0");
  ASSERT_TRUE(c.entries[4].author == "Font Diner" && c.entries[4].license == "Apache-2.0");
  ASSERT_TRUE(c.entries[5].author == "Steven Atkinson" && c.entries[5].license == "MIT");
  ASSERT_TRUE(c.entries[6].author == "Eigen contributors" && c.entries[6].license == "MPL-2.0");
  ASSERT_TRUE(c.entries[7].author == "Niels Lohmann" && c.entries[7].license == "MIT");
  ASSERT_TRUE(c.entries[8].author == "Dusk Audio" && c.entries[8].license == "GPL-3.0");
  // not Doggystyle's: the other plug-ins' components (The Stripper's EQ and the Airwindows code, Happy Ending's, Hotline has none)
  std::string all = c.title + c.versionLine;
  for (const auto& e : c.entries) all += "|" + e.name + "|" + e.author + "|" + e.license;
  for (const auto& l : c.licenseLines) all += "|" + l;
  for (const auto& n : c.notices) all += "|" + n;
  for (const char* banned : {"4K-EQ", "Airwindows", "Chris Johnson", "ZL Audio", "ZLInflator", "Multi-Q", "Hotline", "Stripper"})
    ASSERT_TRUE(!contains(all, banned));
}

void test_credits_version_license_and_notices() {
  ASSERT_TRUE(std::string(kPluginVersion) == DOGGYSTYLE_VERSION && *kPluginVersion);
  const auto c = backCredits();
  ASSERT_TRUE(c.title == "DOGGYSTYLE");
  ASSERT_TRUE(c.versionLine == std::string("Version ") + kPluginVersion + "  \xC2\xB7  Fairy Tapes  \xC2\xB7  github.com/sweetspot-tools");
  std::string license;
  for (const auto& l : c.licenseLines) license += l + "\n";
  ASSERT_TRUE(contains(license, "GNU General Public License v3.0") && contains(license, "GPL-3.0") && contains(license, "LICENSE file"));
  std::string notices;
  for (const auto& n : c.notices) notices += n + "\n";
  ASSERT_TRUE(contains(notices, "trademark") && contains(notices, "Steinberg") && contains(notices, "Third-party names"));
  ASSERT_TRUE(static_cast<int>(c.licenseLines.size()) <= FairyTapes::Ui::Back::kMaxLicenseLines && c.licenseLines.size() == 2);
  ASSERT_TRUE(static_cast<int>(c.notices.size()) <= FairyTapes::Ui::Back::kMaxNotices && c.notices.size() == 3);
  std::set<std::string> names;
  for (const auto& e : c.entries) ASSERT_TRUE(names.insert(e.name).second);
}
} // namespace

int main() {
  RUN_TEST(test_routing_diagram_blocks_in_engine_order);
  RUN_TEST(test_routing_dry_bypass_and_nam_switch);
  RUN_TEST(test_routing_detector_is_a_dashed_control_line_that_never_carries_audio);
  RUN_TEST(test_routing_legend_explains_detector_and_nam_in);
  RUN_TEST(test_back_content_valid);
  RUN_TEST(test_back_layout_matches_the_editor_height);
  RUN_TEST(test_back_layout_fits_the_settings);
  RUN_TEST(test_back_layout_fits_the_credits);
  RUN_TEST(test_back_tabs_in_spec_order);
  RUN_TEST(test_settings_rows_and_size_options);
  RUN_TEST(test_common_keys_target_common);
  RUN_TEST(test_current_values_are_selected);
  RUN_TEST(test_settings_buttons);
  RUN_TEST(test_settings_notes_in_english);
  RUN_TEST(test_credits_list_only_used_components);
  RUN_TEST(test_credits_version_license_and_notices);
  std::printf("doggystyle_back_tests: %d passed, %d failed\n", g_passed, g_failed);
  return g_failed ? 1 : 0;
}
