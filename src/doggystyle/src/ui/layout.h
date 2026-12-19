/**
 * Fairy Tapes · Doggystyle — editor layout table, IN-button polarity, dimming rules, printed items.
 * Header-only and free of VSTGUI so it is unit tested (tests/test_layout.cpp). Every coordinate is a logical px of the
 * 1000 x 470 panel of src/doggystyle/docs/mockups/doggystyle_rack.html, front side: the `GEO` table at the top of its script,
 * approved by the user on 2026-12-12 (the preview wins over any number in the plan). The back of the panel is not here
 * (ui/back_layout.h, ui/back_settings.h). Wear, screws and paper tapes: the corner screws (kScrewPos) and the tape slots
 * (kTapeSlots) are here, their seeded look in ui/decor.h.
 *
 * Rows: INPUT, LEVEL, OUTPUT (y 92) and SLAP, BLEND, THUMP, NAM (y 268). 12 knobs, the BYPASS and NAM IN buttons and the
 * Slap Ratio: five lit faces stacked (4, 8, 12, 20, ALL), the active one amber. The NAM IN button is the inverse of the
 * parameter kNamBypass (IN lit = NAM active), off by default.
 */

#pragma once

#include "params.h"
#include "ui/editor_size.h"

#include "fairy_ui/sanitize.h"
#include "fairy_ui/silkscreen.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace FairyTapes::Doggystyle::Ui {

// A control or display id (a ParamID or a DisplayID): the VST 3 type, wide enough for both.
using CtlId = Steinberg::Vst::ParamID;

struct Rect {
  float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
};

// ---- Modules and boxes ----------------------------------------------------------------------------------------------
// None: not in a box (never used by the control table). Level has no controls, only the meters.
enum class Module { None, Input, Level, Output, Slap, Blend, Thump, Nam };

struct BoxSpec {
  Module module;
  Rect rect;
  const char* title;   // printed in a gap of the bottom border
};

constexpr BoxSpec kBoxes[] = {
    {Module::Input, {24, 92, 230, 156}, "INPUT"},     {Module::Level, {260, 92, 430, 156}, "LEVEL"},
    {Module::Output, {696, 92, 280, 156}, "OUTPUT"},  {Module::Slap, {24, 268, 340, 172}, "SLAP"},
    {Module::Blend, {370, 268, 140, 172}, "BLEND"},   {Module::Thump, {516, 268, 264, 172}, "THUMP"},
    {Module::Nam, {786, 268, 190, 172}, "NAM"},
};

constexpr const BoxSpec& boxOf(Module m) {
  for (const auto& b : kBoxes)
    if (b.module == m) return b;
  return kBoxes[0];
}

// ---- Controls -------------------------------------------------------------------------------------------------------
enum class Kind { Knob, Toggle, LitChoice };
// docs/DESIGN_SYSTEM.md: on/off buttons have a red LED; the Slap Ratio has the name on the faces and lights the active one amber.
enum class Led { None, Red };

constexpr int kMaxChoices = kNumSlapRatios;

struct ControlSpec {
  CtlId id;
  Kind kind;
  Module module;          // the box the control stands in (and the module whose IN it follows)
  Rect rect;              // Knob: the cell (cap centre knobCentreOffsetY below its top). Toggle: the face. LitChoice: the stack.
  const char* name;       // Knob: printed under the cap. Toggle: printed above the face. LitChoice: printed under the faces.
  const char* lo;         // Knob: end values of the printed scale
  const char* hi;
  float capRadius;        // Knob
  Led led;
  bool isIn;              // the IN button of its module: lit = module in, follows the global bypass only
  int choiceCount;        // LitChoice: number of faces, `columns` per row, names on the faces
  int columns;
  float faceWidth;        // LitChoice: size of one face
  float faceHeight;
  const char* choices[kMaxChoices];
};

// A knob cell is 64 x 88 with the cap centre 30 px below the top. A big knob (the Blend, R 30) does not fit, so its cell is
// wider and 8 px taller above: the editor draws the cap that much lower in it (RackKnob::setCenterOffsetY).
constexpr float kKnobCellW = 64, kKnobCellH = 88, kKnobCentreOffsetY = 30;
constexpr float kBigKnobMinRadius = 28, kBigKnobExtra = 8, kBigKnobCellW = 76;
constexpr bool isBigKnob(float r) { return r >= kBigKnobMinRadius; }
// The cap centre below the view top; the editor passes it to RackKnob::setCenterOffsetY, so center(), valueArea() and the drawing use the same offset.
constexpr float knobCentreOffsetY(float r) { return kKnobCentreOffsetY + (isBigKnob(r) ? kBigKnobExtra : 0.f); }
constexpr Rect knob(float cx, float cy, float r) {
  const float w = isBigKnob(r) ? kBigKnobCellW : kKnobCellW;
  const float off = knobCentreOffsetY(r);
  return {cx - w / 2, cy - off, w, kKnobCellH + off - kKnobCentreOffsetY};
}
// Button face centred on (cx, cy): 24 x 22 (Rack::kFaceWidth x kFaceHeight).
constexpr Rect face(float cx, float cy) { return {cx - 12, cy - 11, 24, 22}; }
// Room under a face for its LED: the view of a toggle is taller than its face.
constexpr float kLedZone = 14;

// The two knob sizes of the preview: R 22 (INPUT, OUTPUT rows) and R 21 (rows 2), the Blend R 30.
constexpr float kRow1Radius = 22, kRow2Radius = 21, kBlendRadius = 30;

// Slap Ratio: five faces stacked, 44 x 14, centres x 149 and y 296 + 16 i (4, 8, 12, 20, ALL from the top). The view is the
// stack: five equal cells of 16 px, each face centred in its cell. The name RATIO and the printed value sit under it like a
// knob's (baselines 382 and 397.5).
constexpr float kRatioCx = 149, kRatioFace0Y = 296, kRatioPitch = 16, kRatioFaceW = 44, kRatioFaceH = 14;
constexpr int kSlapRatioDefaultFace = 2;   // 12 (kDefaultSlapRatio)
constexpr float kRatioLabelY = 382, kRatioValueY = 397.5f;
constexpr Rect kRatioStack{kRatioCx - kRatioFaceW / 2, kRatioFace0Y - kRatioPitch / 2, kRatioFaceW, kRatioPitch * kNumSlapRatios};

constexpr ControlSpec kControls[] = {
    // INPUT: the gain and the detector's high-pass
    {kInput, Kind::Knob, Module::Input, knob(82, 158, kRow1Radius), "INPUT", "-12", "+12", kRow1Radius, Led::None, false, 0, 0, 0, 0, {}},
    {kDetectorHp, Kind::Knob, Module::Input, knob(196, 158, kRow1Radius), "DETECTOR HP", "20", "250", kRow1Radius, Led::None, false, 0, 0, 0, 0, {}},
    // OUTPUT: output gain and mix, the global BYPASS at the top right
    {kOutput, Kind::Knob, Module::Output, knob(752, 158, kRow1Radius), "OUTPUT", "-12", "+12", kRow1Radius, Led::None, false, 0, 0, 0, 0, {}},
    {kMix, Kind::Knob, Module::Output, knob(852, 158, kRow1Radius), "MIX", "DRY", "COMP", kRow1Radius, Led::None, false, 0, 0, 0, 0, {}},
    {kBypass, Kind::Toggle, Module::Output, face(947, 130), "BYPASS", nullptr, nullptr, 0, Led::Red, false, 0, 0, 0, 0, {}},
    // SLAP
    {kSlapAmount, Kind::Knob, Module::Slap, knob(72, 337, kRow2Radius), "AMOUNT", "0", "100", kRow2Radius, Led::None, false, 0, 0, 0, 0, {}},
    {kSlapRatio, Kind::LitChoice, Module::Slap, kRatioStack, "RATIO", nullptr, nullptr, 0, Led::None, false, kNumSlapRatios, 1, kRatioFaceW,
     kRatioFaceH, {"4", "8", "12", "20", "ALL"}},
    {kSlapAttack, Kind::Knob, Module::Slap, knob(226, 337, kRow2Radius), "ATTACK", ".02", ".8", kRow2Radius, Led::None, false, 0, 0, 0, 0, {}},
    {kSlapRelease, Kind::Knob, Module::Slap, knob(307, 337, kRow2Radius), "RELEASE", "20", "1.1k", kRow2Radius, Led::None, false, 0, 0, 0, 0, {}},
    // BLEND: one big knob
    {kBlend, Kind::Knob, Module::Blend, knob(440, 337, kBlendRadius), "BLEND", "SLAP", "THUMP", kBlendRadius, Led::None, false, 0, 0, 0, 0, {}},
    // THUMP
    {kThumpAmount, Kind::Knob, Module::Thump, knob(562, 337, kRow2Radius), "AMOUNT", "0", "100", kRow2Radius, Led::None, false, 0, 0, 0, 0, {}},
    {kThumpAttack, Kind::Knob, Module::Thump, knob(644, 337, kRow2Radius), "ATTACK", "5", "60", kRow2Radius, Led::None, false, 0, 0, 0, 0, {}},
    {kThumpRelease, Kind::Knob, Module::Thump, knob(726, 337, kRow2Radius), "RELEASE", "40", "800", kRow2Radius, Led::None, false, 0, 0, 0, 0, {}},
    // NAM: the IN button at the top right (the inverse of kNamBypass), the model strip, Drive lower than the row 2 knobs
    {kNamBypass, Kind::Toggle, Module::Nam, face(947, 306), "IN", nullptr, nullptr, 0, Led::Red, true, 0, 0, 0, 0, {}},
    {kNamDrive, Kind::Knob, Module::Nam, knob(881, 366, kRow2Radius), "DRIVE", "0", "100", kRow2Radius, Led::None, false, 0, 0, 0, 0, {}},
};

constexpr int kControlCount = static_cast<int>(sizeof(kControls) / sizeof(kControls[0]));
static_assert(kControlCount == kNumParams, "every parameter has one control");

inline const ControlSpec* controlOf(CtlId id) {
  for (const auto& c : kControls)
    if (c.id == id) return &c;
  return nullptr;
}

constexpr float knobCentreX(const ControlSpec& c) { return c.rect.x + c.rect.w / 2; }
constexpr float knobCentreY(const ControlSpec& c) { return c.rect.y + knobCentreOffsetY(c.capRadius); }

// The rect of the control's view: the knob cell, the face plus the LED zone under it, or the stack of the Slap Ratio.
constexpr Rect viewRect(const ControlSpec& c) {
  return c.kind == Kind::Toggle ? Rect{c.rect.x, c.rect.y, c.rect.w, c.rect.h + kLedZone} : c.rect;
}

// The model strip of the NAM box (a strip of paper tape written in the tape font; a click opens the model browser): its
// rect before the small tilt, the tilt, the writing's inset from the left and the room for the name.
constexpr Rect kModelStrip{800, 298, 122, 28};
constexpr float kModelStripAngleDeg = -1.2f, kModelStripTextInset = 12, kModelStripMaxTextWidth = 98;

// ---- NAM IN: the inverse of the parameter -------------------------------------------------------------------------------
// The button is lit when the NAM stage is active, i.e. when kNamBypass is 0. The default (kNamBypass = 1) is IN off.
constexpr bool namInFromParam(double norm) { return norm < 0.5; }
constexpr double namParamFromIn(bool in) { return in ? 0.0 : 1.0; }

// ---- Dimming --------------------------------------------------------------------------------------------------------
// The global bypass dims everything but the BYPASS button, the LEVEL meters and the clip LEDs (and it blanks the reduction
// rows); the NAM box also dims with its IN off. The NAM IN button follows the global bypass only (it must stay usable to
// switch the module back in), but while NAM is unavailable (kNamEnabled, params.h) it is dimmed for good.
constexpr bool moduleDimmed(Module m, bool bypass, bool namOn) {
  if (m == Module::Level || m == Module::None) return false;
  return bypass || (m == Module::Nam && !namOn);
}

inline bool dimmedBy(CtlId id, bool bypass, bool namOn) {
  if (id == kBypass) return false;
  if (id == kNamBypass) return bypass || !kNamEnabled;
  if (id == kReductionSlap || id == kReductionThump) return bypass;   // blank under the bypass
  const ControlSpec* c = controlOf(id);
  return c ? moduleDimmed(c->module, bypass, namOn) : false;          // meters, clip LEDs and unknown ids: never
}

inline bool controlDimmed(const ControlSpec& c, bool bypass, bool namOn) { return dimmedBy(c.id, bypass, namOn); }

// ---- LEVEL: LED rows and clip LEDs ----------------------------------------------------------------------------------
constexpr int kMeterLeds = 24;
constexpr float kMeterFirstX = 330, kMeterPitch = 14.5f, kMeterBarHeight = 8;   // centre of the first LED, LED pitch

struct MeterRow {
  CtlId id;          // display parameter (norm over kMeterMinDb..kMeterMaxDb)
  float cy;
  bool alwaysLit;    // stays lit under the global bypass (all four)
};
constexpr MeterRow kMeterRows[] = {
    {kMeterInL, 124, true}, {kMeterInR, 138, true}, {kMeterOutL, 170, true}, {kMeterOutR, 184, true},
};
constexpr int kMeterRowCount = static_cast<int>(sizeof(kMeterRows) / sizeof(kMeterRows[0]));

constexpr Rect meterBarRect(const MeterRow& r) {
  return {kMeterFirstX - kMeterPitch / 2, r.cy - kMeterBarHeight / 2, kMeterPitch * kMeterLeds, kMeterBarHeight};
}

struct ClipSpec {
  CtlId id;
  const char* label;
  float cx;           // LED centre
  bool alwaysLit;     // stays lit under the global bypass
};
constexpr int kClipCount = 2;
constexpr ClipSpec kClips[kClipCount] = {{kClipIn, "IN", 334, true}, {kClipOut, "OUT", 404, true}};
constexpr float kClipRowY = 218;
// ClipLed draws its LED (radius 3.4) 1 px from the left edge and the label after it.
constexpr Rect clipRect(const ClipSpec& c) { return {c.cx - 4.4f, kClipRowY - 8, 40, 16}; }

// ---- GR rows: the gain reduction of each branch -----------------------------------------------------------------------
// 16 LEDs for 0..24 dB (1.5 dB each), lit from the left in amber, a "GR" label at the left and the ticks 6 / 12 / 18 / 24 under
// the LED of that value. Blank (nothing lit) under the global bypass.
constexpr int kGrLeds = 16;
constexpr float kGrRowY = 416, kGrTickY = 428, kGrLedRadius = 3;

struct GrRow {
  CtlId id;          // display parameter (norm = dB / 24)
  Module module;
  float x0, step;    // centre of the first LED, LED pitch
  float labelX;
};
constexpr GrRow kGrRows[] = {{kReductionSlap, Module::Slap, 68, 18, 40}, {kReductionThump, Module::Thump, 556, 13.5f, 532}};
constexpr int kGrRowCount = 2;

constexpr float grLedX(const GrRow& g, int i) { return g.x0 + g.step * static_cast<float>(i); }
constexpr Rect grRowRect(const GrRow& g) {
  return {g.x0 - kGrLedRadius - 0.5f, kGrRowY - kGrLedRadius - 0.5f, g.step * (kGrLeds - 1) + 2 * kGrLedRadius + 1, 2 * kGrLedRadius + 1};
}
// The LEDs lit for a reduction norm (dB / 24): rounded, 0 for NaN and infinities.
inline int grLitCount(double norm) {
  return static_cast<int>(std::lround(FairyTapes::Ui::sanitizeNorm(norm, 0.0) * kGrLeds));
}

// ---- Panel readouts (the yellow value under a knob, as the preview prints it) -------------------------------------------
// Input and Output: "+x.x dB". Amount, Blend, Mix and NAM Drive: percent. Slap Attack "x.xx ms", Slap Release "x ms", Thump
// Attack "x.x ms", Thump Release "x ms", Detector HP "x Hz" (the mappings of params.h, the ones the controller's parameters
// show). Slap Ratio: 4 / 8 / 12 / 20 / All. The buttons print nothing. A bad number reads as 0.
inline std::string panelValueText(CtlId id, double norm) {
  const double n = FairyTapes::Ui::sanitizeNorm(norm, 0.0);
  char buf[32] = {0};
  const auto signedOneDecimal = [&](double v) {
    const double r = std::round(v * 10.0) / 10.0;
    if (r == 0.0) return std::string("0.0");
    std::snprintf(buf, sizeof buf, "%+.1f", r);
    return std::string(buf);
  };
  switch (id) {
  case kInput:
  case kOutput: return signedOneDecimal(gainDbFromNorm(n)) + " dB";
  case kSlapAmount:
  case kThumpAmount:
  case kBlend:
  case kMix:
  case kNamDrive: std::snprintf(buf, sizeof buf, "%.0f %%", n * 100.0); return buf;
  case kSlapAttack: std::snprintf(buf, sizeof buf, "%.2f ms", slapAttackMsFromNorm(n)); return buf;
  case kSlapRelease: std::snprintf(buf, sizeof buf, "%.0f ms", slapReleaseMsFromNorm(n)); return buf;
  case kThumpAttack: std::snprintf(buf, sizeof buf, "%.1f ms", thumpAttackMsFromNorm(n)); return buf;
  case kThumpRelease: std::snprintf(buf, sizeof buf, "%.0f ms", thumpReleaseMsFromNorm(n)); return buf;
  case kDetectorHp: std::snprintf(buf, sizeof buf, "%.0f Hz", detectorHpHzFromNorm(n)); return buf;
  case kSlapRatio: {
    const int i = slapRatioIndexFromNorm(n);
    return slapRatioIsAll(i) ? std::string("All") : controlOf(kSlapRatio)->choices[i];
  }
  default: return {};
  }
}

// ---- Printed on the panel (panel layer, below the silkscreen) -------------------------------------------------------
enum class TextStyle {
  Title,      // 38 px bold italic, white
  Brand,      // 11 px bold, dim white
  Tagline,    // 13 px bold, white
  Section,    // 11 px bold, yellow (IN / OUT / CLIP of the LEVEL box, GR)
  RowTag,     // 11 px bold, white (L / R)
  Scale,      // 9 px bold, dim white (dB scale, reduction ticks)
};
using FairyTapes::Ui::TextAlign;

struct PanelText {
  const char* text;
  float x, y;   // y is the baseline
  TextStyle style;
  TextAlign align;
  Module module = Module::None;   // dims with this module (the reduction labels and ticks); None: never
};

constexpr float kRowTagX = kMeterFirstX - 12, kSectionTagX = kMeterFirstX - 34;
// The editor gives every MeterBar the range the processor publishes with (kMeterMinDb..kMeterMaxDb), so the LED colours
// and the fall of the held peak (fairy_ui/meter_math.h: ledColor, PeakHold) follow these constants.
// LED under a dB scale label: the kMeterLeds LEDs span kMeterMinDb..kMeterMaxDb, so the index is
// round(meterNormFromDb(db) * (kMeterLeds - 1)) (written constexpr here).
constexpr int scaleLedIndex(int db) {
  return static_cast<int>((db - kMeterMinDb) / (kMeterMaxDb - kMeterMinDb) * (kMeterLeds - 1) + 0.5);
}
constexpr float scaleX(int db) { return kMeterFirstX + kMeterPitch * static_cast<float>(scaleLedIndex(db)); }
constexpr float kScaleY = 157;

// The reduction tick of `db` (6, 12, 18, 24): under LED round(db / 24 * 16) - 1.
constexpr int grTickLed(int db) { return static_cast<int>(db / 24.0 * kGrLeds + 0.5) - 1; }
constexpr float grTickX(const GrRow& g, int db) { return grLedX(g, grTickLed(db)); }

constexpr PanelText kPanelTexts[] = {
    {"DOGGYSTYLE", 34, 58, TextStyle::Title, TextAlign::Left},
    {"FAIRY TAPES", 36, 78, TextStyle::Brand, TextAlign::Left},
    {"PARALLEL COMPRESSION  \xC2\xB7  SLAP  \xC2\xB7  THUMP  \xC2\xB7  NAM", 966, 46, TextStyle::Tagline, TextAlign::Right},
    // LEVEL
    {"IN", kSectionTagX, 134, TextStyle::Section, TextAlign::Centre},
    {"OUT", kSectionTagX, 180, TextStyle::Section, TextAlign::Centre},
    {"CLIP", kSectionTagX, 222, TextStyle::Section, TextAlign::Centre},
    {"L", kRowTagX, 128, TextStyle::RowTag, TextAlign::Right},
    {"R", kRowTagX, 142, TextStyle::RowTag, TextAlign::Right},
    {"L", kRowTagX, 174, TextStyle::RowTag, TextAlign::Right},
    {"R", kRowTagX, 188, TextStyle::RowTag, TextAlign::Right},
    {"-60", scaleX(-60), kScaleY, TextStyle::Scale, TextAlign::Centre},
    {"-48", scaleX(-48), kScaleY, TextStyle::Scale, TextAlign::Centre},
    {"-36", scaleX(-36), kScaleY, TextStyle::Scale, TextAlign::Centre},
    {"-24", scaleX(-24), kScaleY, TextStyle::Scale, TextAlign::Centre},
    {"-18", scaleX(-18), kScaleY, TextStyle::Scale, TextAlign::Centre},
    {"-12", scaleX(-12), kScaleY, TextStyle::Scale, TextAlign::Centre},
    {"-9", scaleX(-9), kScaleY, TextStyle::Scale, TextAlign::Centre},
    {"-6", scaleX(-6), kScaleY, TextStyle::Scale, TextAlign::Centre},
    {"-3", scaleX(-3), kScaleY, TextStyle::Scale, TextAlign::Centre},
    {"0", scaleX(0), kScaleY, TextStyle::Scale, TextAlign::Centre},
    {"+3", scaleX(3), kScaleY, TextStyle::Scale, TextAlign::Centre},
    // GR rows: the label at the left of the LEDs (baseline 4 px under the row), the ticks under them
    {"GR", 40, kGrRowY + 4, TextStyle::Section, TextAlign::Left, Module::Slap},
    {"6", grTickX(kGrRows[0], 6), kGrTickY, TextStyle::Scale, TextAlign::Centre, Module::Slap},
    {"12", grTickX(kGrRows[0], 12), kGrTickY, TextStyle::Scale, TextAlign::Centre, Module::Slap},
    {"18", grTickX(kGrRows[0], 18), kGrTickY, TextStyle::Scale, TextAlign::Centre, Module::Slap},
    {"24", grTickX(kGrRows[0], 24), kGrTickY, TextStyle::Scale, TextAlign::Centre, Module::Slap},
    {"GR", 532, kGrRowY + 4, TextStyle::Section, TextAlign::Left, Module::Thump},
    {"6", grTickX(kGrRows[1], 6), kGrTickY, TextStyle::Scale, TextAlign::Centre, Module::Thump},
    {"12", grTickX(kGrRows[1], 12), kGrTickY, TextStyle::Scale, TextAlign::Centre, Module::Thump},
    {"18", grTickX(kGrRows[1], 18), kGrTickY, TextStyle::Scale, TextAlign::Centre, Module::Thump},
    {"24", grTickX(kGrRows[1], 24), kGrTickY, TextStyle::Scale, TextAlign::Centre, Module::Thump},
};

// The engine tags: very faint 7 px names of the circuit family at the top left of their box (silkscreen layer, 10 %).
constexpr int kTagSlap = 1, kTagThump = 2, kTagNam = 3;
struct TagSpec {
  FairyTapes::Ui::BlockTag slot;
  Module module;      // dims with this module
  const char* text;
};
constexpr int kTagCount = 3;
constexpr TagSpec kTags[kTagCount] = {
    {{kTagSlap, 40, 290}, Module::Slap, "FET \xC2\xB7 XFMR"},
    {{kTagThump, 532, 290}, Module::Thump, "VCA \xC2\xB7 TUBE"},
    {{kTagNam, 802, 290}, Module::Nam, "NAM"},
};
inline std::vector<FairyTapes::Ui::BlockTag> silkscreenTags() {
  std::vector<FairyTapes::Ui::BlockTag> out;
  for (const TagSpec& t : kTags) out.push_back(t.slot);
  return out;
}

// ---- Silkscreen: the printed parts of every control (fairy_ui/silkscreen.h), ids are ParamIDs ---------------------
// Knobs: the cap's scale, end values, name and the value. Buttons: the name above the face. The Slap Ratio: the name RATIO
// at (kRatioCx, kRatioLabelY); its value (panelValueText) goes at kRatioValueY, placed by the editor.
inline std::vector<FairyTapes::Ui::PrintedItem> silkscreenItems() {
  using FairyTapes::Ui::PrintedItem;
  using FairyTapes::Ui::PrintKind;
  std::vector<PrintedItem> out;
  for (const ControlSpec& c : kControls) {
    PrintedItem it;
    it.id = static_cast<int>(c.id);
    it.cx = c.rect.x + c.rect.w / 2;
    it.name = c.name;
    switch (c.kind) {
    case Kind::Knob:
      it.kind = PrintKind::Knob;
      it.cy = knobCentreY(c);
      it.capRadius = c.capRadius;
      it.lo = c.lo;
      it.hi = c.hi;
      break;
    case Kind::Toggle:
      it.kind = PrintKind::Button;
      it.cy = c.rect.y + c.rect.h / 2;
      break;
    case Kind::LitChoice:
      it.kind = PrintKind::Label;
      it.cy = kRatioLabelY;
      break;
    }
    out.push_back(std::move(it));
  }
  return out;
}

// The knobs the recall marks are drawn on (the scale of the knobs only), pure copies of the layout for the shared view.
struct RecallKnobSpec {
  int id;
  double cx, cy;
  double capRadius;
};
inline std::vector<RecallKnobSpec> recallKnobs() {
  std::vector<RecallKnobSpec> out;
  for (const ControlSpec& c : kControls)
    if (c.kind == Kind::Knob) out.push_back({static_cast<int>(c.id), knobCentreX(c), knobCentreY(c), c.capRadius});
  return out;
}

// ---- Decor: corner screws and paper tapes (ui/decor.h) ----------------------------------------------------------------
// The corners of the 1000 x 470 panel, 18 px in (docs/DESIGN_SYSTEM.md).
constexpr float kScrewPos[4][2] = {{18.f, 18.f}, {982.f, 18.f}, {18.f, 452.f}, {982.f, 452.f}};

// Where a strip of writable paper tape may land (centre and jitter, panel px): the empty bands of the front panel, never
// over a control, a meter row, a clip LED, a printed text (scales, tags, labels, box titles), a screw or "BACK ->" (tested in
// tests/test_decor.cpp for 5000 seeds). The index is
// the tape's slot: the index of its text in the instance decor (Decor::tapeTexts).
struct TapeSlot {
  float cx, cy, jx, jy;
};
constexpr TapeSlot kTapeSlots[] = {
    {470.f, 50.f, 50.f, 8.f},    // header, between the title and the tagline
    {139.f, 103.5f, 25.f, 1.f},  // above the INPUT knobs (the preview had 108 +-2: its tape touched the top scale dots)
    {800.f, 103.5f, 25.f, 1.f},  // above the OUTPUT knobs (the preview had 108, +-35 +-2: touched the dots and "BACK")
    {580.f, 218.f, 40.f, 2.f},   // LEVEL, right of the clip LEDs
    {265.f, 283.f, 22.f, 2.f},   // SLAP, top band right of the RATIO (the preview had 286: its tape touched the top scale dot of ATTACK)
    {300.f, 455.f, 15.f, 2.f},   // band under the boxes, between the SLAP and BLEND titles
};
constexpr int kNumTapeSlots = static_cast<int>(sizeof(kTapeSlots) / sizeof(kTapeSlots[0]));

} // namespace FairyTapes::Doggystyle::Ui
