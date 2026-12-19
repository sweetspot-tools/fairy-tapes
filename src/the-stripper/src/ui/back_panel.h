/**
 * Fairy Tapes · The Stripper — what the back of the panel says and offers (spec 4, "Retro del pannello"): the credits with
 * the licenses, the help for the buttons that impose settings, the settings options. Header-only and free of VSTGUI so it
 * is unit tested; BackPanel draws it. All visible text is English.
 *
 * The help is generated from the same layout table the editor is built from (ui/layout.h): the titles are the labels of
 * the controls, and every button of the table must have an explanation (the test fails otherwise), so the help cannot
 * fall behind the code.
 */

#pragma once

#include "preferences.h"
#include "version.h"
#include "ui/layout.h"
#include "fairy_ui/common_prefs.h"
#include "fairy_ui/model_source.h"
#include "ui/tape_font_id.h"

#include <cmath>
#include <functional>
#include <string>
#include <vector>

namespace FairyTapes::TheStripper::Ui {

// ---- Credits ------------------------------------------------------------------------------------------------------
struct CreditEntry {
  const char* component;
  const char* author;
  const char* license;
};

// Components shipped inside the plug-in, with the licenses read from their LICENSE files (rechecked 2026-10-15).
constexpr CreditEntry kCredits[] = {
    {"4K-EQ \xC2\xB7 Multi-Comp", "Dusk Audio", "GPL-3.0"},
    {"Airwindows (BlockParty, DeNoise, Tape)", "Chris Johnson", "MIT"},
    {"Neural Amp Modeler Core", "Steven Atkinson", "MIT"},
    {"AudioDSPTools", "Steven Atkinson", "MIT"},
    {"Eigen", "Eigen contributors", "MPL-2.0"},
    {"nlohmann/json", "Niels Lohmann", "MIT"},
    {"VST 3 SDK", "Steinberg Media Technologies", "MIT"},
    {"VSTGUI", "Steinberg Media Technologies", "BSD-3-Clause"},
    {"Zeyada (tape font)", "Kimberly Geswein", "OFL-1.1"},
    {"Rock Salt (tape font)", "Font Diner", "Apache-2.0"},
    {"Homemade Apple (tape font)", "Font Diner", "Apache-2.0"},
};
constexpr int kCreditCount = static_cast<int>(sizeof(kCredits) / sizeof(kCredits[0]));

constexpr const char* kLicenseLine = "Free software: released under the GNU General Public License v3.0 (GPL-3.0), full text in the LICENSE file.";
constexpr const char* kLicenseLine2 = "The plugin includes GPL-3.0 components, so the combined work is distributed under the same license.";
constexpr const char* kLicenseLine3 = "Source code and build instructions are available in the project repository.";

constexpr const char* kNotices[] = {
    "VST is a trademark of Steinberg Media Technologies GmbH, registered in Europe and other countries.",
    ".nam models belong to their authors and each carries its own license.",
    "Third-party names are cited for attribution only.",
};

// ---- Help for the buttons that impose settings --------------------------------------------------------------------
constexpr unsigned kNoModelHelpId = 0xFFFF0001u;      // the NO MODEL button of the model popup (not a parameter)
constexpr unsigned kModelStripHelpId = 0xFFFF0002u;   // the paper strip with the model name

struct HelpEntry {
  std::string title;              // the labels of the control(s), as printed on the panel
  std::string what;               // what the control is for
  std::string imposes;            // the values and settings it imposes or changes
  std::vector<unsigned> ids;      // the parameters (or the special ids above) it covers
};

inline const char* moduleName(Module m) {
  switch (m) {
  case Module::Filters: return "FILTERS";
  case Module::Eq: return "EQUALISER";
  case Module::Comp: return "COMPRESSION";
  case Module::Drive: return "DRIVE";
  case Module::Limiter: return "LIMITER";
  case Module::Gate: return "GATE";
  default: return "";
  }
}

namespace help_detail {
inline std::string joinChoices(const ControlSpec& c) {
  std::string out;
  for (int k = 0; k < 3 && c.choices[k]; ++k) out += (out.empty() ? "" : " / ") + std::string(c.choices[k]);
  return out;
}
}  // namespace help_detail

inline std::vector<HelpEntry> helpEntries() {
  std::vector<HelpEntry> out;
  HelpEntry in{"IN", "", "", {}};
  HelpEntry bell{"BELL", "", "", {}};
  std::string inModules;
  for (const ControlSpec& c : kControls) {
    if (c.kind == Kind::Knob) continue;
    if (c.isIn) {
      in.ids.push_back(c.id);
      inModules += (inModules.empty() ? "" : ", ") + std::string(moduleName(c.module));
      continue;
    }
    if (isBellButton(c.id)) {
      bell.ids.push_back(c.id);
      continue;
    }
    if (c.id == kDriveTapeOn) continue;   // explained together with the NAM switch: one entry for the Drive's two engines
    HelpEntry e;
    e.ids = {c.id};
    e.title = c.kind == Kind::Choice ? help_detail::joinChoices(c) : std::string(c.label ? c.label : "");
    if (c.id == kDriveNamOn) {
      e.ids.push_back(kDriveTapeOn);
      e.title = "NAM / TAPE";
    }
    switch (c.id) {
    case kStripMode:
      e.what = "Chooses the processing: a channel strip (CHAN) or a mix bus (BUS).";
      e.imposes = "CHAN: EQ \"Black\" (G series) and its saturation, compressor character selectable (VOICE, DRUMS, CLASSIC), "
                  "DRIVE right after the INPUT with TAPE as a multitrack machine. BUS: EQ \"Brown\" (E series) and its saturation, "
                  "Bus compressor, DRIVE before the LIMITER with TAPE as the 2-track mixdown machine; VOICE / DRUMS / CLASSIC "
                  "hidden and the Bell buttons out of use. No knob value is changed.";
      break;
    case kCompressorMode:
      e.what = "Chooses the character of the compressor (CHAN only).";
      e.imposes = "VOICE: OPTO compressor (smooth, program dependent). DRUMS: FET compressor (fast, punchy). CLASSIC: VCA compressor "
                  "(soft knee, all round). Amount and Mix keep their values. In BUS the Bus compressor is always used.";
      break;
    case kDriveNamOn:
      e.what = "Switch the two engines of the DRIVE block on or off; with both on, NAM comes first.";
      e.imposes = "NAM: the loaded .nam model, driven by the DRIVE knob; without a model it passes the signal through. TAPE: "
                  "tape saturation and head bump, one knob, output level matched to the input. Off: the engine is skipped "
                  "and its knob dims. Knob values are not changed.";
      if (!kNamEnabled) e.imposes += " NAM is disabled for now: its switch stays off and the DRIVE knob dims.";
      break;
    case kBypass:
      e.what = "Bypasses the whole plug-in.";
      e.imposes = "The output equals the input: every module is out, the gain reduction meters are at zero and only the IN and OUT clip LEDs stay on. "
                  "No parameter value is changed; the modules and their IN buttons dim.";
      break;
    default:
      e.what = "(no description)";
      e.imposes = "(no description)";
      break;
    }
    out.push_back(std::move(e));
  }
  in.what = "Puts a module in or out of the signal path: " + inModules + ".";
  in.imposes = "Lit: the module is in (its bypass parameter is 0). Off: the module is bypassed (parameter 1) and its controls dim. "
               "FILTERS has one button for High Pass and Low Pass together. Knob values are not changed.";
  bell.what = "Chooses the shape of the LF and HF bands of the equaliser.";
  bell.imposes = "Lit: bell (peak) filter. Off: shelf filter. Only the CHAN equaliser has the bell; in BUS the buttons are out of use. "
                 "The band's frequency and gain are not changed.";
  if (!in.ids.empty()) out.push_back(std::move(in));
  if (!bell.ids.empty()) out.push_back(std::move(bell));
  out.push_back({"NO MODEL", "Unloads the NAM model (button of the model picker).",
                 "The model path is cleared and saved empty. With NAM on, the NAM passes the signal through unchanged. The Drive knob value is not changed.",
                 {kNoModelHelpId}});
  out.push_back({"MODEL STRIP", "The paper strip in the Drive box: click it to pick a .nam model.",
                 "LOAD loads the chosen file on a separate thread (the audio never stops) and saves its path with the project. "
                 "A file that cannot be loaded shows its error on the strip and the Drive passes the signal through.",
                 {kModelStripHelpId}});
  return out;
}

// ---- Settings: options and their mapping to the preferences ---------------------------------------------------------
// WEAR, NOTES LAYER, TAPE FONT, VALUES FONT and RECALL MARKS are the suite's common preferences (Common.prefs); each setter
// changes only its own field, so it can be applied to a fresh read of the file (updateCommonPrefs) without undoing what
// another plug-in wrote. An index out of range changes nothing (TAPE FONT: clamped).
using FairyTapes::Ui::CommonPrefs;
inline int wearIndex(const CommonPrefs& p) { return static_cast<int>(p.wear); }
inline void setWearIndex(CommonPrefs& p, int i) {
  if (i >= 0 && i <= 2) p.wear = static_cast<WearLevel>(i);
}
inline int notesIndex(const CommonPrefs& p) { return p.notesShown ? 1 : 0; }   // HIDE / SHOW
inline void setNotesIndex(CommonPrefs& p, int i) {
  if (i >= 0 && i <= 1) p.notesShown = i == 1;
}
inline int valuesFontIndex(const CommonPrefs& p) { return p.handwrittenValues ? 1 : 0; }   // STANDARD / TAPE FONT
inline void setValuesFontIndex(CommonPrefs& p, int i) {
  if (i >= 0 && i <= 1) p.handwrittenValues = i == 1;
}
inline int tapeFontIndex(const CommonPrefs& p) { return static_cast<int>(p.tapeFont); }
inline void setTapeFontIndex(CommonPrefs& p, int i) {
  p.tapeFont = static_cast<TapeFont>(i < 0 ? 0 : i > 2 ? 2 : i);
}
inline int recallIndex(const CommonPrefs& p) { return FairyTapes::Ui::recallModeIndex(p.recallMarks); }   // AUTO / MANUAL
inline void setRecallIndex(CommonPrefs& p, int i) {
  if (i >= 0 && i <= 1) p.recallMarks = FairyTapes::Ui::recallModeFromIndex(i);
}
inline int tapeFontStep(int current, int delta) { return ((current + delta) % 3 + 3) % 3; }   // the stepper wraps around

// METER HOLD: OFF / 1.5 S / 3 S / INF; METER RELEASE: SLOW / NORMAL / FAST (dB per second).
inline double holdSecondsForIndex(int i) {
  static const double v[] = {0.0, 1.5, 3.0, kMaxMeterHoldSeconds};
  return v[i < 0 ? 0 : i > 3 ? 3 : i];
}
inline double releaseForIndex(int i) {
  static const double v[] = {10.0, 20.0, 40.0};
  return v[i < 0 ? 0 : i > 2 ? 2 : i];
}
inline bool holdIsForever(double seconds) { return seconds >= kMaxMeterHoldSeconds; }
inline int holdIndex(const Preferences& p) {
  int best = 0;
  for (int i = 1; i < 4; ++i)
    if (std::fabs(holdSecondsForIndex(i) - p.meterHoldSeconds) < std::fabs(holdSecondsForIndex(best) - p.meterHoldSeconds)) best = i;
  return best;
}
inline int releaseIndex(const Preferences& p) {
  int best = 0;
  for (int i = 1; i < 3; ++i)
    if (std::fabs(releaseForIndex(i) - p.meterReleaseDbPerSec) < std::fabs(releaseForIndex(best) - p.meterReleaseDbPerSec)) best = i;
  return best;
}
inline void setHoldIndex(Preferences& p, int i) {
  if (i >= 0 && i <= 3) p.meterHoldSeconds = holdSecondsForIndex(i);
}
inline void setReleaseIndex(Preferences& p, int i) {
  if (i >= 0 && i <= 2) p.meterReleaseDbPerSec = releaseForIndex(i);
}

// ---- Tabs ----------------------------------------------------------------------------------------------------------
// The tabs of the back in the order they are shown; the preference stores the BackTab, the shared BackView an index.
constexpr BackTab kBackTabOrder[] = {BackTab::Settings, BackTab::Buttons, BackTab::Routing, BackTab::Credits};
inline int backTabIndex(BackTab t) {
  for (int i = 0; i < static_cast<int>(sizeof(kBackTabOrder) / sizeof(kBackTabOrder[0])); ++i)
    if (kBackTabOrder[i] == t) return i;
  return 0;
}
inline BackTab backTabOfIndex(int i) { return kBackTabOrder[i < 0 ? 0 : i > 3 ? 3 : i]; }

} // namespace FairyTapes::TheStripper::Ui
