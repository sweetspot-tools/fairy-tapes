/**
 * Fairy Tapes · Doggystyle — tests for the editor layout table (ui/layout.h, pure, no VSTGUI): every parameter in exactly
 * one control, the rects inside the panel and their box, no overlaps, the IN buttons in the common place, the dimming
 * rules, the printed values, the numbers of the approved preview (docs/mockups/doggystyle_rack.html, GEO). Build target:
 * doggystyle_layout_tests.
 */
#include "ui/editor_size.h"
#include "ui/layout.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <set>
#include <string>
#include <vector>

using namespace FairyTapes::Doggystyle;
using namespace FairyTapes::Doggystyle::Ui;
using FairyTapes::Ui::PrintKind;

namespace {
int g_failed = 0, g_passed = 0;

#define ASSERT_TRUE(expr) do { \
  if (!(expr)) { \
    std::fprintf(stderr, "  FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #expr); \
    ++g_failed; return; \
  } \
} while(0)
#define RUN_TEST(fn) do { const int before_ = g_failed; fn(); if (g_failed == before_) ++g_passed; } while(0)

constexpr float kEps = 1e-3f;
bool near(float a, float b) { return std::fabs(a - b) < kEps; }
bool sameRect(const Rect& a, float x, float y, float w, float h) { return near(a.x, x) && near(a.y, y) && near(a.w, w) && near(a.h, h); }

bool inside(const Rect& r, const Rect& outer) {
  return r.x >= outer.x - kEps && r.y >= outer.y - kEps && r.x + r.w <= outer.x + outer.w + kEps && r.y + r.h <= outer.y + outer.h + kEps;
}
bool overlap(const Rect& a, const Rect& b) { return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h; }

const Rect kPanel{0, 0, static_cast<float>(kEditorWidth), static_cast<float>(kEditorHeight)};

// ---- parameters and controls ----------------------------------------------------------------------------------------
void test_every_param_in_one_control() {
  ASSERT_TRUE(kNumParams == 15 && kControlCount == 15);
  for (int id = 0; id < kNumParams; ++id) {
    int n = 0;
    for (const ControlSpec& c : kControls) n += c.id == static_cast<ParamID>(id);
    ASSERT_TRUE(n == 1);
    ASSERT_TRUE(controlOf(static_cast<ParamID>(id)) != nullptr);
  }
  ASSERT_TRUE(controlOf(kMeterInL) == nullptr && controlOf(kNumParams) == nullptr);   // display ids are not controls
  int knobs = 0, toggles = 0, choices = 0;
  for (const ControlSpec& c : kControls) {
    knobs += c.kind == Kind::Knob;
    toggles += c.kind == Kind::Toggle;
    choices += c.kind == Kind::LitChoice;
  }
  ASSERT_TRUE(knobs == 12 && toggles == 2 && choices == 1);   // spec §5
  ASSERT_TRUE(controlOf(kBypass)->kind == Kind::Toggle && controlOf(kNamBypass)->kind == Kind::Toggle);
  ASSERT_TRUE(controlOf(kSlapRatio)->kind == Kind::LitChoice);
}

void test_boxes_are_the_previews() {
  struct B { Module m; float x, y, w, h; const char* title; };
  const B expect[] = {
      {Module::Input, 24, 92, 230, 156, "INPUT"},   {Module::Level, 260, 92, 430, 156, "LEVEL"},
      {Module::Output, 696, 92, 280, 156, "OUTPUT"}, {Module::Slap, 24, 268, 340, 172, "SLAP"},
      {Module::Blend, 370, 268, 140, 172, "BLEND"},  {Module::Thump, 516, 268, 264, 172, "THUMP"},
      {Module::Nam, 786, 268, 190, 172, "NAM"},
  };
  ASSERT_TRUE(sizeof(kBoxes) / sizeof(kBoxes[0]) == 7);
  for (std::size_t i = 0; i < 7; ++i) {
    ASSERT_TRUE(kBoxes[i].module == expect[i].m && sameRect(kBoxes[i].rect, expect[i].x, expect[i].y, expect[i].w, expect[i].h));
    ASSERT_TRUE(std::strcmp(kBoxes[i].title, expect[i].title) == 0);
    ASSERT_TRUE(inside(kBoxes[i].rect, kPanel));
    ASSERT_TRUE(&boxOf(expect[i].m) == &kBoxes[i]);
  }
  for (std::size_t i = 0; i < 7; ++i)
    for (std::size_t j = i + 1; j < 7; ++j) ASSERT_TRUE(!overlap(kBoxes[i].rect, kBoxes[j].rect));
}

void test_knob_centres_and_radii_are_the_previews() {
  struct K { ParamID id; float cx, cy, r; const char* name; const char* lo; const char* hi; Module m; };
  const K expect[] = {
      {kInput, 82, 158, 22, "INPUT", "-12", "+12", Module::Input},
      {kDetectorHp, 196, 158, 22, "DETECTOR HP", "20", "250", Module::Input},
      {kOutput, 752, 158, 22, "OUTPUT", "-12", "+12", Module::Output},
      {kMix, 852, 158, 22, "MIX", "DRY", "COMP", Module::Output},
      {kSlapAmount, 72, 337, 21, "AMOUNT", "0", "100", Module::Slap},
      {kSlapAttack, 226, 337, 21, "ATTACK", ".02", ".8", Module::Slap},
      {kSlapRelease, 307, 337, 21, "RELEASE", "20", "1.1k", Module::Slap},
      {kBlend, 440, 337, 30, "BLEND", "SLAP", "THUMP", Module::Blend},
      {kThumpAmount, 562, 337, 21, "AMOUNT", "0", "100", Module::Thump},
      {kThumpAttack, 644, 337, 21, "ATTACK", "5", "60", Module::Thump},
      {kThumpRelease, 726, 337, 21, "RELEASE", "40", "800", Module::Thump},
      {kNamDrive, 881, 366, 21, "DRIVE", "0", "100", Module::Nam},
  };
  for (const K& k : expect) {
    const ControlSpec* c = controlOf(k.id);
    ASSERT_TRUE(c && c->kind == Kind::Knob && c->module == k.m);
    ASSERT_TRUE(near(knobCentreX(*c), k.cx) && near(knobCentreY(*c), k.cy) && near(c->capRadius, k.r));
    ASSERT_TRUE(std::strcmp(c->name, k.name) == 0 && std::strcmp(c->lo, k.lo) == 0 && std::strcmp(c->hi, k.hi) == 0);
    ASSERT_TRUE(c->led == Led::None && !c->isIn);
  }
  // the one big knob (Blend, R 30) has the wider cell and sits 8 px lower in it
  ASSERT_TRUE(isBigKnob(30) && !isBigKnob(22) && !isBigKnob(21));
  ASSERT_TRUE(near(controlOf(kBlend)->rect.w, kBigKnobCellW) && near(controlOf(kSlapAmount)->rect.w, kKnobCellW));
}

void test_buttons_ratio_and_strip_are_the_previews() {
  const ControlSpec* byp = controlOf(kBypass);
  ASSERT_TRUE(byp->kind == Kind::Toggle && byp->led == Led::Red && !byp->isIn && std::strcmp(byp->name, "BYPASS") == 0);
  ASSERT_TRUE(sameRect(byp->rect, 947 - 12, 130 - 11, 24, 22));
  const ControlSpec* in = controlOf(kNamBypass);
  ASSERT_TRUE(in->kind == Kind::Toggle && in->led == Led::Red && in->isIn && in->module == Module::Nam && std::strcmp(in->name, "IN") == 0);
  ASSERT_TRUE(sameRect(in->rect, 947 - 12, 306 - 11, 24, 22));
  // a toggle's view is taller than its face (room for the LED)
  ASSERT_TRUE(near(viewRect(*in).h, in->rect.h + kLedZone) && near(viewRect(*in).y, in->rect.y));

  const ControlSpec* r = controlOf(kSlapRatio);
  ASSERT_TRUE(r->module == Module::Slap && r->choiceCount == 5 && r->columns == 1);
  ASSERT_TRUE(near(r->faceWidth, 44) && near(r->faceHeight, 14));
  const char* names[] = {"4", "8", "12", "20", "ALL"};
  for (int i = 0; i < 5; ++i) ASSERT_TRUE(std::strcmp(r->choices[i], names[i]) == 0);
  ASSERT_TRUE(kSlapRatioDefaultFace == 2);
  // face centres: x 149, y 296 + 16 i (the grid is divided in five equal cells)
  ASSERT_TRUE(near(r->rect.x + r->rect.w / 2, 149));
  for (int i = 0; i < 5; ++i) ASSERT_TRUE(near(r->rect.y + r->rect.h * (static_cast<float>(i) + 0.5f) / 5.f, 296.f + 16.f * static_cast<float>(i)));
  ASSERT_TRUE(near(kRatioLabelY, 382) && near(kRatioValueY, 397.5f));

  ASSERT_TRUE(sameRect(kModelStrip, 800, 298, 122, 28) && near(kModelStripAngleDeg, -1.2f));
  ASSERT_TRUE(near(kModelStripTextInset, 12) && near(kModelStripMaxTextWidth, 98));
}

void test_rects_inside_panel_and_box() {
  for (const ControlSpec& c : kControls) {
    const Rect v = viewRect(c);
    ASSERT_TRUE(v.w > 0 && v.h > 0);
    ASSERT_TRUE(inside(v, kPanel));
    ASSERT_TRUE(c.module != Module::None);
    ASSERT_TRUE(inside(v, boxOf(c.module).rect));
  }
  ASSERT_TRUE(inside(kModelStrip, boxOf(Module::Nam).rect));
  for (const MeterRow& m : kMeterRows) ASSERT_TRUE(inside(meterBarRect(m), boxOf(Module::Level).rect));
  for (const ClipSpec& c : kClips) ASSERT_TRUE(inside(clipRect(c), boxOf(Module::Level).rect));
  for (const GrRow& g : kGrRows) ASSERT_TRUE(inside(grRowRect(g), boxOf(g.module).rect));
}

void test_no_overlap_between_controls() {
  std::vector<Rect> all;
  for (const ControlSpec& c : kControls) all.push_back(viewRect(c));
  all.push_back(kModelStrip);   // the strip of the NAM box is a view too
  for (const MeterRow& m : kMeterRows) all.push_back(meterBarRect(m));
  for (const ClipSpec& c : kClips) all.push_back(clipRect(c));
  for (const GrRow& g : kGrRows) all.push_back(grRowRect(g));
  for (std::size_t i = 0; i < all.size(); ++i)
    for (std::size_t j = i + 1; j < all.size(); ++j) {
      if (overlap(all[i], all[j])) std::fprintf(stderr, "  overlap %zu / %zu\n", i, j);
      ASSERT_TRUE(!overlap(all[i], all[j]));
    }
}

void test_in_button_position() {
  // BYPASS and the NAM IN: (x + w - 29, y + 38) of their boxes, the place of the IN button in every plug-in
  for (ParamID id : {kBypass, kNamBypass}) {
    const ControlSpec* c = controlOf(id);
    const Rect& b = boxOf(c->module).rect;
    ASSERT_TRUE(near(c->rect.x + c->rect.w / 2, b.x + b.w - 29) && near(c->rect.y + c->rect.h / 2, b.y + 38));
  }
  ASSERT_TRUE(controlOf(kBypass)->module == Module::Output);
  // only the NAM IN is the IN of a module
  int ins = 0;
  for (const ControlSpec& c : kControls) ins += c.isIn;
  ASSERT_TRUE(ins == 1);
}

// ---- dimming ---------------------------------------------------------------------------------------------------------
void test_dimming_rules() {
  for (const ControlSpec& c : kControls)
    for (bool bypass : {false, true})
      for (bool namOn : {false, true}) {
        bool want;
        if (c.id == kBypass) want = false;                              // never dimmed
        else if (c.id == kNamBypass) want = bypass || !kNamEnabled;     // the IN follows the bypass only (it must stay usable),
                                                                        // dimmed for good while NAM is unavailable (kNamEnabled)
        else if (c.module == Module::Nam) want = bypass || !namOn;      // the NAM box: IN off or bypass
        else want = bypass;                                             // everything else: the bypass
        ASSERT_TRUE(dimmedBy(c.id, bypass, namOn) == want);
        ASSERT_TRUE(controlDimmed(c, bypass, namOn) == want);
      }
  // concrete cases
  ASSERT_TRUE(!dimmedBy(kNamDrive, false, true) && dimmedBy(kNamDrive, false, false) && dimmedBy(kNamDrive, true, true));
  ASSERT_TRUE(dimmedBy(kNamBypass, false, false) == !kNamEnabled);   // NAM off: the IN button itself stays lit-able, unless unavailable
  ASSERT_TRUE(!dimmedBy(kSlapAmount, false, false));           // NAM off dims only its own box
  ASSERT_TRUE(dimmedBy(kSlapAmount, true, true) && dimmedBy(kBlend, true, true) && dimmedBy(kInput, true, false));
  ASSERT_TRUE(!dimmedBy(kBypass, true, false));
  // the module view of the same rule
  ASSERT_TRUE(moduleDimmed(Module::Nam, false, false) && !moduleDimmed(Module::Slap, false, false));
  ASSERT_TRUE(moduleDimmed(Module::Slap, true, true) && moduleDimmed(Module::Output, true, true));
  ASSERT_TRUE(!moduleDimmed(Module::Level, true, false) && !moduleDimmed(Module::None, true, false));
  // the meters and the clip LEDs stay lit under the bypass; the reduction rows go blank (spec §6)
  for (const MeterRow& m : kMeterRows) ASSERT_TRUE(m.alwaysLit && !dimmedBy(m.id, true, false) && !dimmedBy(m.id, false, false));
  for (const ClipSpec& c : kClips) ASSERT_TRUE(c.alwaysLit && !dimmedBy(c.id, true, false));
  for (const GrRow& g : kGrRows) ASSERT_TRUE(dimmedBy(g.id, true, true) && !dimmedBy(g.id, false, false));
  ASSERT_TRUE(!dimmedBy(kClearClips, true, false) && !dimmedBy(99999, true, false));
}

void test_nam_in_is_the_inverse_of_nam_bypass() {
  ASSERT_TRUE(!namInFromParam(kDefaultNamBypass));   // off by default: NAM Bypass = 1
  ASSERT_TRUE(namInFromParam(0.0) && !namInFromParam(1.0));
  ASSERT_TRUE(namParamFromIn(true) == 0.0 && namParamFromIn(false) == 1.0);
  for (bool in : {false, true}) ASSERT_TRUE(namInFromParam(namParamFromIn(in)) == in);
}

// ---- LEVEL, GR rows, texts, tags -------------------------------------------------------------------------------------
void test_level_gr_and_text_positions_are_the_previews() {
  ASSERT_TRUE(kMeterLeds == 24 && near(kMeterFirstX, 330) && near(kMeterPitch, 14.5f));
  ASSERT_TRUE(kMeterRowCount == 4);
  const Steinberg::Vst::ParamID ids[] = {kMeterInL, kMeterInR, kMeterOutL, kMeterOutR};
  const float ys[] = {124, 138, 170, 184};
  for (int i = 0; i < 4; ++i) ASSERT_TRUE(kMeterRows[i].id == ids[i] && near(kMeterRows[i].cy, ys[i]));
  ASSERT_TRUE(kClipCount == 2 && kClips[0].id == kClipIn && kClips[1].id == kClipOut);
  ASSERT_TRUE(near(kClips[0].cx, 334) && near(kClips[1].cx, 404) && near(kClipRowY, 218));
  ASSERT_TRUE(std::strcmp(kClips[0].label, "IN") == 0 && std::strcmp(kClips[1].label, "OUT") == 0);

  // GR rows: 16 LEDs, 0..24 dB, from the left
  ASSERT_TRUE(kGrLeds == 16 && near(kGrRowY, 416) && near(kGrTickY, 428));
  ASSERT_TRUE(kGrRows[0].id == kReductionSlap && kGrRows[0].module == Module::Slap && near(kGrRows[0].x0, 68) && near(kGrRows[0].step, 18) && near(kGrRows[0].labelX, 40));
  ASSERT_TRUE(kGrRows[1].id == kReductionThump && kGrRows[1].module == Module::Thump && near(kGrRows[1].x0, 556) && near(kGrRows[1].step, 13.5f) && near(kGrRows[1].labelX, 532));
  ASSERT_TRUE(near(grLedX(kGrRows[0], 3), 122) && near(grLedX(kGrRows[1], 15), 758.5f));
  ASSERT_TRUE(grLitCount(0.0) == 0 && grLitCount(1.0) == 16 && grLitCount(0.5) == 8 && grLitCount(2.0) == 16 && grLitCount(-1.0) == 0);
  ASSERT_TRUE(grLitCount(std::numeric_limits<double>::quiet_NaN()) == 0 && grLitCount(std::numeric_limits<double>::infinity()) == 0);
  ASSERT_TRUE(grLitCount(1.0 / 32.0 + 1e-9) == 1);   // 0.75 dB rounds up to the first LED

  const auto find = [](const char* text, float x) -> const PanelText* {
    for (const PanelText& t : kPanelTexts)
      if (std::strcmp(t.text, text) == 0 && near(t.x, x)) return &t;
    return nullptr;
  };
  ASSERT_TRUE(find("DOGGYSTYLE", 34) && near(find("DOGGYSTYLE", 34)->y, 58));
  ASSERT_TRUE(find("FAIRY TAPES", 36) && near(find("FAIRY TAPES", 36)->y, 78));
  ASSERT_TRUE(find("PARALLEL COMPRESSION  \xC2\xB7  SLAP  \xC2\xB7  THUMP  \xC2\xB7  NAM", 966) != nullptr);
  ASSERT_TRUE(find("IN", 296) && near(find("IN", 296)->y, 134) && find("OUT", 296) && near(find("OUT", 296)->y, 180));
  ASSERT_TRUE(find("CLIP", 296) && near(find("CLIP", 296)->y, 222));
  ASSERT_TRUE(find("GR", 40) && near(find("GR", 40)->y, 420) && find("GR", 532) && near(find("GR", 532)->y, 420));
  ASSERT_TRUE(find("GR", 40)->module == Module::Slap && find("GR", 532)->module == Module::Thump);
  // the reduction ticks sit under the LED of their value (6 dB -> index 3, 24 dB -> index 15)
  ASSERT_TRUE(find("6", grLedX(kGrRows[0], 3)) && find("24", grLedX(kGrRows[0], 15)) && find("12", grLedX(kGrRows[1], 7)) &&
              find("18", grLedX(kGrRows[1], 11)));
  ASSERT_TRUE(near(find("6", grLedX(kGrRows[0], 3))->y, 428));
  // dB scale under the LEVEL rows at y 157, -60 under the first LED, 0 under the 22nd, +3 under the 23rd (the preview's idx)
  ASSERT_TRUE(find("-60", 330) && near(find("-60", 330)->y, 157) && find("+3", 330 + 14.5f * 22) && find("0", 330 + 14.5f * 21));
  ASSERT_TRUE(find("-18", 330 + 14.5f * 15) && find("-9", 330 + 14.5f * 18));

  ASSERT_TRUE(kTagCount == 3);
  ASSERT_TRUE(near(kTags[0].slot.x, 40) && near(kTags[0].slot.y, 290) && std::strcmp(kTags[0].text, "FET \xC2\xB7 XFMR") == 0 && kTags[0].module == Module::Slap);
  ASSERT_TRUE(near(kTags[1].slot.x, 532) && near(kTags[1].slot.y, 290) && std::strcmp(kTags[1].text, "VCA \xC2\xB7 TUBE") == 0 && kTags[1].module == Module::Thump);
  ASSERT_TRUE(near(kTags[2].slot.x, 802) && near(kTags[2].slot.y, 290) && std::strcmp(kTags[2].text, "NAM") == 0 && kTags[2].module == Module::Nam);
  std::set<int> keys;
  for (const TagSpec& t : kTags) ASSERT_TRUE(keys.insert(t.slot.key).second);
  ASSERT_TRUE(silkscreenTags().size() == 3);
}

void test_decor_positions_are_the_previews() {
  const float screws[4][2] = {{18, 18}, {982, 18}, {18, 452}, {982, 452}};
  for (int i = 0; i < 4; ++i) ASSERT_TRUE(near(kScrewPos[i][0], screws[i][0]) && near(kScrewPos[i][1], screws[i][1]));
  const float slots[6][4] = {{470, 50, 50, 8}, {139, 103.5f, 25, 1}, {800, 103.5f, 25, 1}, {580, 218, 40, 2}, {265, 283, 22, 2}, {300, 455, 15, 2}};
  ASSERT_TRUE(kNumTapeSlots == 6);
  for (int i = 0; i < 6; ++i)
    ASSERT_TRUE(near(kTapeSlots[i].cx, slots[i][0]) && near(kTapeSlots[i].cy, slots[i][1]) && near(kTapeSlots[i].jx, slots[i][2]) &&
                near(kTapeSlots[i].jy, slots[i][3]));
}

// ---- printed values --------------------------------------------------------------------------------------------------
void test_panel_value_text() {
  // the defaults, as the preview and CONTROLS.md print them
  ASSERT_TRUE(panelValueText(kInput, kDefaultInput) == "0.0 dB" && panelValueText(kOutput, kDefaultOutput) == "0.0 dB");
  ASSERT_TRUE(panelValueText(kInput, 1.0) == "+12.0 dB" && panelValueText(kInput, 0.0) == "-12.0 dB" && panelValueText(kOutput, 0.75) == "+6.0 dB");
  ASSERT_TRUE(panelValueText(kInput, 0.4999) == "0.0 dB");   // never "-0.0 dB"
  ASSERT_TRUE(panelValueText(kSlapAmount, kDefaultSlapAmount) == "50 %" && panelValueText(kThumpAmount, kDefaultThumpAmount) == "40 %");
  ASSERT_TRUE(panelValueText(kBlend, kDefaultBlend) == "50 %" && panelValueText(kMix, kDefaultMix) == "100 %" && panelValueText(kNamDrive, kDefaultNamDrive) == "30 %");
  ASSERT_TRUE(panelValueText(kSlapAttack, kDefaultSlapAttack) == "0.06 ms");
  ASSERT_TRUE(panelValueText(kSlapRelease, kDefaultSlapRelease) == "81 ms");
  ASSERT_TRUE(panelValueText(kThumpAttack, kDefaultThumpAttack) == "13.5 ms");
  ASSERT_TRUE(panelValueText(kThumpRelease, kDefaultThumpRelease) == "179 ms");
  ASSERT_TRUE(panelValueText(kDetectorHp, kDefaultDetectorHp) == "80 Hz");
  ASSERT_TRUE(panelValueText(kSlapAttack, 0.0) == "0.02 ms" && panelValueText(kSlapAttack, 1.0) == "0.80 ms");
  ASSERT_TRUE(panelValueText(kSlapRelease, 1.0) == "1100 ms" && panelValueText(kDetectorHp, 0.0) == "20 Hz" && panelValueText(kDetectorHp, 1.0) == "250 Hz");
  // the same mappings as the controller's parameters (params.h): the number printed is the one the host shows
  for (double n : {0.0, 0.1, 0.33, 0.5, 0.77, 1.0}) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.2f ms", slapAttackMsFromNorm(n));
    ASSERT_TRUE(panelValueText(kSlapAttack, n) == buf);
    std::snprintf(buf, sizeof buf, "%.0f ms", thumpReleaseMsFromNorm(n));
    ASSERT_TRUE(panelValueText(kThumpRelease, n) == buf);
    std::snprintf(buf, sizeof buf, "%.1f ms", thumpAttackMsFromNorm(n));
    ASSERT_TRUE(panelValueText(kThumpAttack, n) == buf);
  }
  // the ratio prints the choice (controller strings 4, 8, 12, 20, All)
  const char* ratios[] = {"4", "8", "12", "20", "All"};
  for (int i = 0; i < 5; ++i) ASSERT_TRUE(panelValueText(kSlapRatio, (i + 0.5) / 5.0) == ratios[i]);
  ASSERT_TRUE(panelValueText(kSlapRatio, 1.0) == "All" && panelValueText(kSlapRatio, kDefaultSlapRatio) == "12");
  // the buttons print nothing; bad numbers never crash and read as 0
  ASSERT_TRUE(panelValueText(kBypass, 1.0).empty() && panelValueText(kNamBypass, 0.0).empty());
  const double nan = std::numeric_limits<double>::quiet_NaN(), inf = std::numeric_limits<double>::infinity();
  for (int id = 0; id < kNumParams; ++id)
    for (double v : {nan, inf, -inf, -3.0, 7.0}) {
      const std::string s = panelValueText(static_cast<ParamID>(id), v);
      ASSERT_TRUE(s.find("nan") == std::string::npos && s.find("inf") == std::string::npos);
    }
  ASSERT_TRUE(panelValueText(kInput, nan) == "-12.0 dB" && panelValueText(kSlapAmount, nan) == "0 %" && panelValueText(kSlapAmount, 3.0) == "100 %");
}

// ---- silkscreen, recall knobs ----------------------------------------------------------------------------------------
void test_silkscreen_items() {
  const auto items = silkscreenItems();
  ASSERT_TRUE(items.size() == 15);
  int knobs = 0, buttons = 0, labels = 0;
  std::set<int> ids;
  for (const auto& it : items) {
    ASSERT_TRUE(ids.insert(it.id).second);
    const ControlSpec* c = controlOf(static_cast<ParamID>(it.id));
    ASSERT_TRUE(c != nullptr);
    ASSERT_TRUE(it.steps == 0);   // no stepped knob: Slap Ratio is five lit faces
    if (it.kind == PrintKind::Knob) {
      ++knobs;
      ASSERT_TRUE(c->kind == Kind::Knob && near(static_cast<float>(it.cx), knobCentreX(*c)) && near(static_cast<float>(it.cy), knobCentreY(*c)));
      ASSERT_TRUE(near(static_cast<float>(it.capRadius), c->capRadius) && it.name == c->name && it.lo == c->lo && it.hi == c->hi);
    } else if (it.kind == PrintKind::Button) {
      ++buttons;
      ASSERT_TRUE(c->kind == Kind::Toggle && it.name == c->name);
    } else if (it.kind == PrintKind::Label) {
      ++labels;   // RATIO: the name is printed under the faces, the value (panelValueText) is placed by the editor
      ASSERT_TRUE(it.id == kSlapRatio && it.name == "RATIO" && near(static_cast<float>(it.cx), 149) && near(static_cast<float>(it.cy), kRatioLabelY));
    } else {
      ASSERT_TRUE(false);
    }
  }
  ASSERT_TRUE(knobs == 12 && buttons == 2 && labels == 1);
}

void test_recall_knobs_are_the_knobs() {
  const auto knobs = recallKnobs();
  ASSERT_TRUE(knobs.size() == 12);
  std::set<int> ids;
  for (const RecallKnobSpec& k : knobs) {
    ASSERT_TRUE(ids.insert(k.id).second);
    const ControlSpec* c = controlOf(static_cast<ParamID>(k.id));
    ASSERT_TRUE(c && c->kind == Kind::Knob);
    ASSERT_TRUE(near(static_cast<float>(k.cx), knobCentreX(*c)) && near(static_cast<float>(k.cy), knobCentreY(*c)) && near(static_cast<float>(k.capRadius), c->capRadius));
  }
  ASSERT_TRUE(ids.count(kBypass) == 0 && ids.count(kNamBypass) == 0 && ids.count(kSlapRatio) == 0);
}

void test_editor_size() {
  ASSERT_TRUE(kEditorWidth == 1000 && kEditorHeight == 470);
  ASSERT_TRUE(scaledEditorSize(1.0).width == 1000 && scaledEditorSize(1.0).height == 470);
  ASSERT_TRUE(scaledEditorSize(1.0, FairyTapes::Ui::EditorSize::S125).width == 1250);
}
} // namespace

int main() {
  RUN_TEST(test_every_param_in_one_control);
  RUN_TEST(test_boxes_are_the_previews);
  RUN_TEST(test_knob_centres_and_radii_are_the_previews);
  RUN_TEST(test_buttons_ratio_and_strip_are_the_previews);
  RUN_TEST(test_rects_inside_panel_and_box);
  RUN_TEST(test_no_overlap_between_controls);
  RUN_TEST(test_in_button_position);
  RUN_TEST(test_dimming_rules);
  RUN_TEST(test_nam_in_is_the_inverse_of_nam_bypass);
  RUN_TEST(test_level_gr_and_text_positions_are_the_previews);
  RUN_TEST(test_decor_positions_are_the_previews);
  RUN_TEST(test_panel_value_text);
  RUN_TEST(test_silkscreen_items);
  RUN_TEST(test_recall_knobs_are_the_knobs);
  RUN_TEST(test_editor_size);
  std::printf("doggystyle_layout_tests: %d passed, %d failed\n", g_passed, g_failed);
  return g_failed ? 1 : 0;
}
