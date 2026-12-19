/**
 * Fairy Tapes · Doggystyle — tests for the front panel decor (pure, no VSTGUI): paper tapes and corner screws from the
 * instance seed (ui/decor.h), the screws' stored rotations (ui/screw_angles.h), the writing on the tapes (ui/tapes.h),
 * the panel and control wear seeds, and the plug-in's own preferences file (ui/prefs.h: SIZE only; the rest is the suite's
 * Common.prefs, fairy_ui/common_prefs.h). The wear marks themselves come from
 * shared/ui (fairy_ui/wear.h) and are tested there. Build target: doggystyle_decor_tests.
 */
#include "ui/decor.h"
#include "ui/prefs.h"
#include "ui/screw_angles.h"
#include "ui/tapes.h"

#include "fairy_ui/back_panel.h"
#include "fairy_ui/screws.h"
#include "fairy_ui/tape_paper.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <random>
#include <set>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <process.h>
static unsigned long long processId() { return static_cast<unsigned long long>(_getpid()); }
#else
#include <unistd.h>
static unsigned long long processId() { return static_cast<unsigned long long>(::getpid()); }
#endif

using namespace FairyTapes::Doggystyle;
using namespace FairyTapes::Doggystyle::Ui;
using FairyTapes::Ui::TapeFontId;
using FairyTapes::Ui::WearLevel;
namespace fs = std::filesystem;

namespace {
int g_failed = 0, g_passed = 0;

#define ASSERT_TRUE(expr) do { \
  if (!(expr)) { \
    std::fprintf(stderr, "  FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #expr); \
    ++g_failed; return; \
  } \
} while(0)
#define RUN_TEST(fn) do { const int before_ = g_failed; fn(); if (g_failed == before_) ++g_passed; } while(0)

const Rect kPanel{0, 0, static_cast<float>(kEditorWidth), static_cast<float>(kEditorHeight)};

// ---- Tapes and screws ---------------------------------------------------------------------------------------------
bool tapeInside(const TapePlacement& t, const Rect& p) {
  const float r = t.rotDeg * 3.14159265f / 180.f, c = std::cos(r), s = std::sin(r);
  for (int i = 0; i < 4; ++i) {
    const float lx = (i & 1 ? 0.5f : -0.5f) * t.w, ly = (i & 2 ? 0.5f : -0.5f) * t.h;
    const float x = t.cx + lx * c - ly * s, y = t.cy + lx * s + ly * c;
    if (x < p.x || x > p.x + p.w || y < p.y || y > p.y + p.h) return false;
  }
  return true;
}

void layoutInsidePanelAndOneScrewMissingAtMost() {
  const Rect panels[] = {kPanel, {0, 0, 2000, 940}, {10, 20, 500, 235}};
  int sawMissing = 0;
  for (uint32_t seed = 0; seed < 3000; ++seed)
    for (WearLevel lv : {WearLevel::Off, WearLevel::Light, WearLevel::Heavy})
      for (const Rect& p : panels) {
        const WearLayout l = layoutFromSeed(seed, lv, p);
        ASSERT_TRUE(l.screws.size() == 4);
        int missing = 0;
        for (const auto& s : l.screws) {
          missing += s.missing;
          ASSERT_TRUE(s.x >= p.x && s.x <= p.x + p.w && s.y >= p.y && s.y <= p.y + p.h);
        }
        ASSERT_TRUE(missing <= 1);
        sawMissing += missing;
        for (const auto& t : l.tapes) ASSERT_TRUE(tapeInside(t, p));
        const size_t n = l.tapes.size();
        if (lv == WearLevel::Off) ASSERT_TRUE(n == 0);
        if (lv == WearLevel::Light) ASSERT_TRUE(n >= 2 && n <= 3);   // the preview: round(1.5 * 1) + a coin toss
        if (lv == WearLevel::Heavy) ASSERT_TRUE(n >= 3 && n <= 4);   // round(1.5 * 2.2) + a coin toss
      }
  ASSERT_TRUE(sawMissing > 0);   // the rare missing screw does occur
}

void layoutDeterministicAndSeedDependent() {
  const WearLayout a = layoutFromSeed(5u, WearLevel::Heavy, kPanel), b = layoutFromSeed(5u, WearLevel::Heavy, kPanel);
  ASSERT_TRUE(a.tapes.size() == b.tapes.size());
  for (size_t i = 0; i < a.tapes.size(); ++i)
    ASSERT_TRUE(a.tapes[i].cx == b.tapes[i].cx && a.tapes[i].cy == b.tapes[i].cy && a.tapes[i].rotDeg == b.tapes[i].rotDeg &&
                a.tapes[i].slot == b.tapes[i].slot);
  bool differs = false;
  for (uint32_t s = 6; s < 30 && !differs; ++s) {
    const WearLayout c = layoutFromSeed(s, WearLevel::Heavy, kPanel);
    differs = c.tapes.size() != a.tapes.size() || c.tapes[0].cx != a.tapes[0].cx || c.screws[0].angleDeg != a.screws[0].angleDeg;
  }
  ASSERT_TRUE(differs);
}

void screwsIndependentOfWearLevelAndShared() {
  for (uint32_t seed : {1u, 3u, 7u, 555u, 31337u, 4203449416u}) {
    const auto shared = FairyTapes::Ui::generateScrews(seed);
    const WearLayout a = layoutFromSeed(seed, WearLevel::Off, kPanel), b = layoutFromSeed(seed, WearLevel::Heavy, kPanel);
    for (int i = 0; i < 4; ++i) {
      ASSERT_TRUE(a.screws[i].angleDeg == b.screws[i].angleDeg && a.screws[i].missing == b.screws[i].missing &&
                  a.screws[i].cross == b.screws[i].cross);
      ASSERT_TRUE(a.screws[i].cross == shared[i].cross && a.screws[i].missing == shared[i].missing &&
                  a.screws[i].angleDeg == static_cast<float>(shared[i].initialAngle));
      ASSERT_TRUE(a.screws[i].x == kScrewPos[i][0] && a.screws[i].y == kScrewPos[i][1]);
    }
  }
}

// The corners of the 1000 x 470 panel, 18 px in (docs/DESIGN_SYSTEM.md; the preview still has the 628 template's 610).
void screwsSitInTheCornersOfThePanel() {
  ASSERT_TRUE(kScrewPos[0][0] == 18.f && kScrewPos[0][1] == 18.f);
  ASSERT_TRUE(kScrewPos[1][0] == kEditorWidth - 18.f && kScrewPos[1][1] == 18.f);
  ASSERT_TRUE(kScrewPos[2][0] == 18.f && kScrewPos[2][1] == kEditorHeight - 18.f);
  ASSERT_TRUE(kScrewPos[3][0] == kEditorWidth - 18.f && kScrewPos[3][1] == kEditorHeight - 18.f);
}

// What a tape must never cover: every control view, the model strip, the LEVEL rows, the clip LEDs, the reduction rows,
// the printed names and values around the knobs, the title block of the header, the LEVEL scale (-60..+3) with IN / OUT /
// CLIP and the L / R tags, the GR labels and ticks, RATIO and its value, the BYPASS and IN labels, the engine tags, the box
// titles, the corner screws and "BACK ->".
std::vector<Rect> tapeObstacles() {
  std::vector<Rect> out;
  for (const ControlSpec& c : kControls) out.push_back(viewRect(c));
  out.push_back(kModelStrip);
  for (const MeterRow& r : kMeterRows) out.push_back(meterBarRect(r));
  for (const ClipSpec& c : kClips) out.push_back(clipRect(c));
  for (const GrRow& g : kGrRows) out.push_back(grRowRect(g));
  // what is printed around each knob: the 11 scale dots, the end values, the name and the value (modelled with the shared
  // geometry, texts by an average character width of bold 12 / 10 / 8 px type)
  for (const ControlSpec& c : kControls)
    if (c.kind == Kind::Knob) {
      namespace Rack = FairyTapes::Ui::Rack;
      const double cx = knobCentreX(c), cy = knobCentreY(c), r = c.capRadius;
      for (int d = 0; d < Rack::kScaleDots; ++d) {
        const Rack::Pt q = Rack::scaleDot(cx, cy, r, d);
        const double rr = Rack::scaleDotRadius(d);
        out.push_back(Rect{static_cast<float>(q.x - rr), static_cast<float>(q.y - rr), static_cast<float>(2 * rr), static_cast<float>(2 * rr)});
      }
      const auto text = [&](double x, double baseline, double size, const std::string& t, int align) {   // align: -1 right of x, 0 centre, 1 left
        const double w = 0.62 * size * static_cast<double>(t.size());
        const double left = align < 0 ? x - w : (align == 0 ? x - w / 2 : x);
        out.push_back(Rect{static_cast<float>(left), static_cast<float>(baseline - size * 0.8), static_cast<float>(w), static_cast<float>(size)});
      };
      const Rack::Pt lo = Rack::endLabelLow(cx, cy, r), hi = Rack::endLabelHigh(cx, cy, r);
      text(lo.x, lo.y, 8, c.lo, -1);
      text(hi.x, hi.y, 8, c.hi, 1);
      text(cx, Rack::nameBaseline(cy, r), 12, c.name, 0);
      text(cx, Rack::valueBaseline(cy, r), 10, "+12.0 dB", 0);
    }
  out.push_back(Rect{34.f, 22.f, 262.f, 38.f});   // the title "DOGGYSTYLE" (38 px) and the brand line under it
  out.push_back(Rect{34.f, 66.f, 120.f, 14.f});
  out.push_back(Rect{640.f, 34.f, 330.f, 16.f});  // the tagline (13 px, right-aligned at 966)
  // The other printed texts, from their real places in ui/layout.h and the shared silkscreen; widths by a generous average
  // advance of bold capitals (0.72 em; digits and signs are narrower), the box from the cap line to below the baseline.
  const auto printed = [&](double x, double baseline, double size, const std::string& t, FairyTapes::Ui::TextAlign align) {
    std::size_t chars = 0;
    for (unsigned char ch : t) chars += (ch & 0xC0) != 0x80;   // UTF-8 characters (the middle dot is two bytes)
    const double w = 0.72 * size * static_cast<double>(chars);
    const double left = FairyTapes::Ui::alignedLeft(x, w, align);
    out.push_back(Rect{static_cast<float>(left - 1), static_cast<float>(baseline - size * 0.8 - 1), static_cast<float>(w + 2),
                       static_cast<float>(size + 2)});
  };
  // LEVEL: the dB scale -60..+3, IN / OUT / CLIP, the L / R row tags; the GR labels and their ticks 6 / 12 / 18 / 24
  for (const PanelText& t : kPanelTexts) {
    double size = 0;
    switch (t.style) {
    case TextStyle::Section:
    case TextStyle::RowTag: size = 11; break;
    case TextStyle::Scale: size = 9; break;
    default: continue;   // title, brand line and tagline: measured above
    }
    printed(t.x, t.y, size, t.text, t.align);
  }
  // the engine tags at the top left of SLAP, THUMP and NAM (7 px, the baseline's left end at the slot)
  for (const TagSpec& t : kTags) printed(t.slot.x, t.slot.y, FairyTapes::Ui::kSilkTagSize, t.text, FairyTapes::Ui::TextAlign::Left);
  // the box titles in the gap of each bottom border (14 px, centred, baseline 5 px under the border)
  for (const BoxSpec& b : kBoxes) printed(b.rect.x + b.rect.w / 2, b.rect.y + b.rect.h + 5, 14, b.title, FairyTapes::Ui::TextAlign::Centre);
  // the Slap Ratio: RATIO under the faces and its printed value (the widest, "All")
  printed(kRatioCx, kRatioLabelY, FairyTapes::Ui::kSilkNameSize, "RATIO", FairyTapes::Ui::TextAlign::Centre);
  printed(kRatioCx, kRatioValueY, FairyTapes::Ui::kSilkValueSize, "All", FairyTapes::Ui::TextAlign::Centre);
  // the names above the buttons: BYPASS and the NAM IN
  for (const ControlSpec& c : kControls)
    if (c.kind == Kind::Toggle)
      printed(c.rect.x + c.rect.w / 2, c.rect.y + c.rect.h / 2 + FairyTapes::Ui::Rack::kLabelOffsetY, FairyTapes::Ui::kSilkLabelSize, c.name,
              FairyTapes::Ui::TextAlign::Centre);
  for (const auto& s : kScrewPos) {
    const float r = static_cast<float>(FairyTapes::Ui::kScrewHitRadius);
    out.push_back(Rect{s[0] - r, s[1] - r, 2 * r, 2 * r});
  }
  const FairyTapes::Ui::BackBox link = FairyTapes::Ui::frontBackLinkBox();
  out.push_back(Rect{static_cast<float>(link.x), static_cast<float>(link.y), static_cast<float>(link.w), static_cast<float>(link.h)});
  return out;
}
bool overlaps(const FairyTapes::Ui::TapeBox& b, const Rect& r) {
  return b.left < r.x + r.w && b.right > r.x && b.top < r.y + r.h && b.bottom > r.y;
}
// The drawn tape: rotated rectangle plus its ragged ends and shadow (1 px more for safety).
FairyTapes::Ui::TapeBox drawnBox(const TapePlacement& t) {
  return FairyTapes::Ui::tapeBounds(t.cx, t.cy, t.w, t.h, t.rotDeg, FairyTapes::Ui::kTapeRaggedX + 1.f);
}

// The tape rotation of the preview is at most 4 degrees.
void tapesAreAtMostFourDegreesTilted() {
  for (uint32_t seed = 0; seed < 2000; ++seed)
    for (const auto& t : layoutFromSeed(seed, WearLevel::Heavy, kPanel).tapes) ASSERT_TRUE(std::fabs(t.rotDeg) <= 4.f && t.w >= 58.f && t.w <= 96.f && t.h >= 19.f && t.h <= 26.f);
}

void tapesNeverCoverControlsOrEachOther() {
  const std::vector<Rect> obstacles = tapeObstacles();
  for (uint32_t seed = 0; seed < 5000; ++seed)
    for (WearLevel lv : {WearLevel::Light, WearLevel::Heavy}) {
      const WearLayout l = layoutFromSeed(seed, lv, kPanel);
      for (size_t i = 0; i < l.tapes.size(); ++i) {
        const auto b = drawnBox(l.tapes[i]);
        for (std::size_t k = 0; k < obstacles.size(); ++k) {
          if (overlaps(b, obstacles[k]))
            std::fprintf(stderr, "  seed %u slot %d overlaps obstacle %zu (tape %.1f..%.1f x %.1f..%.1f)\n", seed, l.tapes[i].slot, k, b.left, b.right, b.top, b.bottom);
          ASSERT_TRUE(!overlaps(b, obstacles[k]));
        }
        for (size_t j = i + 1; j < l.tapes.size(); ++j) {
          const auto o = drawnBox(l.tapes[j]);
          ASSERT_TRUE(!overlaps(b, Rect{static_cast<float>(o.left), static_cast<float>(o.top),
                                        static_cast<float>(o.right - o.left), static_cast<float>(o.bottom - o.top)}));
        }
      }
    }
}

// Each tape names its slot (the index of its stored text): valid, distinct, and the same tape keeps its slot and place
// when the wear goes from Light to Heavy (Light is a prefix of Heavy).
void tapeSlotsAreDistinctAndStable() {
  ASSERT_TRUE(kNumTapeSlots == kMaxTapeTexts);
  for (uint32_t seed = 0; seed < 2000; ++seed) {
    const WearLayout light = layoutFromSeed(seed, WearLevel::Light, kPanel), heavy = layoutFromSeed(seed, WearLevel::Heavy, kPanel);
    std::set<int> seen;
    for (const auto& t : heavy.tapes) {
      ASSERT_TRUE(t.slot >= 0 && t.slot < kNumTapeSlots);
      ASSERT_TRUE(seen.insert(t.slot).second);
    }
    ASSERT_TRUE(light.tapes.size() <= heavy.tapes.size());
    for (size_t i = 0; i < light.tapes.size(); ++i)
      ASSERT_TRUE(light.tapes[i].slot == heavy.tapes[i].slot && light.tapes[i].cx == heavy.tapes[i].cx);
  }
}

// Every slot is used by some seed (no dead slot).
void everyTapeSlotIsReachable() {
  std::set<int> used;
  for (uint32_t seed = 0; seed < 2000; ++seed)
    for (const auto& t : layoutFromSeed(seed, WearLevel::Heavy, kPanel).tapes) used.insert(t.slot);
  ASSERT_TRUE(static_cast<int>(used.size()) == kNumTapeSlots);
}

// ---- Wear seeds ----------------------------------------------------------------------------------------------------
void panelWearIsDeterministicAndFitsThePanel() {
  ASSERT_TRUE(panelWear(1234u, WearLevel::Off).empty());
  const auto a = panelWear(1234u, WearLevel::Light), b = panelWear(1234u, WearLevel::Light);
  ASSERT_TRUE(!a.empty() && a.size() == b.size());
  for (size_t i = 0; i < a.size(); ++i) {
    ASSERT_TRUE(a[i].kind == b[i].kind && a[i].pts.size() == b[i].pts.size() && a[i].rgb == b[i].rgb);
    for (size_t k = 0; k < a[i].pts.size(); ++k) ASSERT_TRUE(a[i].pts[k].x == b[i].pts[k].x && a[i].pts[k].y == b[i].pts[k].y);
  }
  ASSERT_TRUE(panelWear(1234u, WearLevel::Heavy).size() > a.size());
  const auto c = panelWear(1235u, WearLevel::Light);
  ASSERT_TRUE(c.size() != a.size() || c[0].pts[0].x != a[0].pts[0].x);
  // scaled to the 470 px panel (the shared generator is written for 628): the specks' centres stay on it
  for (uint32_t seed = 0; seed < 200; ++seed)
    for (const auto& m : panelWear(seed, WearLevel::Heavy))
      if (m.kind == FairyTapes::Ui::WearMark::Kind::Speck)
        ASSERT_TRUE(m.pts[0].y >= 0 && m.pts[0].y <= kEditorHeight && m.pts[0].x >= 0 && m.pts[0].x <= kEditorWidth);
}

void controlWearSeedsDifferPerControl() {
  std::set<uint32_t> seen;
  for (const ControlSpec& c : kControls) ASSERT_TRUE(seen.insert(controlWearSeed(99u, c.id)).second);
  ASSERT_TRUE(controlWearSeed(99u, kSlapAmount) == controlWearSeed(99u, kSlapAmount));
  ASSERT_TRUE(controlWearSeed(99u, kSlapAmount) != controlWearSeed(100u, kSlapAmount));
  // the preview's ctrlSeed: seed ^ (index * 2654435761)
  ASSERT_TRUE(controlWearSeed(99u, kBlend) == (99u ^ (static_cast<uint32_t>(kBlend) * 2654435761u)));
}

// ---- Screw rotations in the instance decor --------------------------------------------------------------------------
bool near(double a, double b) { return std::fabs(a - b) < 1e-4; }

void shownAngleIsInitialPlusUserRotation() {
  ASSERT_TRUE(near(shownScrewAngle(30.f, 0.f), 30));
  ASSERT_TRUE(near(shownScrewAngle(30.f, 45.5f), 75.5));
  ASSERT_TRUE(near(shownScrewAngle(170.f, 300.f), 110));
  ASSERT_TRUE(near(shownScrewAngle(30.f, std::numeric_limits<float>::quiet_NaN()), 30));
  ASSERT_TRUE(near(userScrewAngle(75.5, 30.f), 45.5));
  ASSERT_TRUE(near(userScrewAngle(10, 30.f), 340));
  for (float initial : {0.f, 8.f, 91.f, 180.f})
    for (double shown : {0.0, 0.25, 33.3, 179.9, 359.75}) {
      const float user = userScrewAngle(shown, initial);
      ASSERT_TRUE(user >= 0.f && user < 360.f);
      const double back = shownScrewAngle(initial, user);
      ASSERT_TRUE(near(back, shown) || near(std::fabs(back - shown), 360));
    }
}

void withScrewAngleChangesOnlyThatScrew() {
  Decor d;
  d.seed = 77;
  d.screwAngles[1] = 12.f;
  d.tapeTexts = {"VOX"};
  const Decor e = withScrewAngle(d, 2, 400.f);
  ASSERT_TRUE(e.seed == 77 && e.tapeTexts == d.tapeTexts);
  ASSERT_TRUE(e.screwAngles[0] == 0.f && e.screwAngles[1] == 12.f && e.screwAngles[2] == 40.f && e.screwAngles[3] == 0.f);
  ASSERT_TRUE(withScrewAngle(d, -1, 5.f).screwAngles[0] == 0.f);
  ASSERT_TRUE(withScrewAngle(d, kNumScrews, 5.f).screwAngles[3] == 0.f);
  ASSERT_TRUE(withScrewAngle(d, 0, std::nanf("")).screwAngles[0] == 0.f);
}

void screwSpecsForTheViews() {
  for (uint32_t seed : {1u, 3u, 7u, 555u, 123456789u}) {
    const auto shared = FairyTapes::Ui::generateScrews(seed);
    const auto specs = screwSpecs(seed);
    for (int i = 0; i < kNumScrews; ++i) {
      ASSERT_TRUE(specs[i].x == kScrewPos[i][0] && specs[i].y == kScrewPos[i][1]);
      ASSERT_TRUE(specs[i].cross == shared[i].cross && specs[i].missing == shared[i].missing &&
                  specs[i].initialAngle == shared[i].initialAngle);
    }
  }
}

// ---- Writing on the tapes -------------------------------------------------------------------------------------------
void tapeTextsPerSlot() {
  ASSERT_TRUE(tapeFontIdOf(TapeFont::Zeyada) == TapeFontId::Zeyada);
  ASSERT_TRUE(tapeFontIdOf(TapeFont::RockSalt) == TapeFontId::RockSalt);
  ASSERT_TRUE(tapeFontIdOf(TapeFont::HomemadeApple) == TapeFontId::HomemadeApple);
  Decor d;
  d.seed = 77;
  ASSERT_TRUE(tapeTextFor(d, 0).empty());
  Decor e = withTapeText(d, 4, "  TAKE 3  ");
  ASSERT_TRUE(e.seed == 77 && e.tapeTexts.size() == 5 && e.tapeTexts[4] == "TAKE 3" && tapeTextFor(e, 4) == "TAKE 3");
  e = withTapeText(e, 4, "a very long text indeed");
  ASSERT_TRUE(e.tapeTexts[4] == "a very long te");
  ASSERT_TRUE(withTapeText(e, kNumTapeSlots, "x").tapeTexts == e.tapeTexts);
  ASSERT_TRUE(withTapeText(e, -1, "x").tapeTexts == e.tapeTexts);
  ASSERT_TRUE(tapeTextFor(e, -1).empty() && tapeTextFor(e, 99).empty());
}

void tapeInkStaysOnTheTape() {
  for (TapeFontId f : {TapeFontId::Zeyada, TapeFontId::RockSalt, TapeFontId::HomemadeApple})
    for (const char* t : {"VOX", "WWWWWWWWWWWWWW", "7/12 keep!"})
      for (double w : {58.0, 96.0})
        for (uint32_t seed = 0; seed < 20; ++seed) {
          const TapeLook look = tapeLook(seed, static_cast<int>(seed % kNumTapeSlots));
          ASSERT_TRUE(look.textSize >= 11 && look.textSize <= 14 && std::fabs(look.textRotDeg) <= 3);
          const TapeInk ink = tapeInk(f, t, w, look);
          ASSERT_TRUE(ink.emPx > 0);
          double lo = 0, hi = 0;
          for (const auto& p : FairyTapes::Ui::layoutText(f, ink.text, ink.emPx, look.inkSeed, 1.0)) {
            lo = std::min(lo, p.x);
            hi = std::max(hi, p.x + p.glyph->advance / 1000.0 * ink.emPx * p.scale);
          }
          ASSERT_TRUE(hi - lo <= w - 2 * kTapeTextEdge);
        }
  ASSERT_TRUE(tapeInk(TapeFontId::Zeyada, "", 96, tapeLook(1, 0)).text.empty());
}

// ---- User preferences -----------------------------------------------------------------------------------------------
// Unique per process and per run: parallel runs and worktrees must not share the folder.
std::string uniqueSuffix() {
  return std::to_string(processId()) + "_" +
         std::to_string(static_cast<unsigned long long>(std::chrono::steady_clock::now().time_since_epoch().count())) + "_" +
         std::to_string(static_cast<unsigned long long>(std::random_device{}()));
}

fs::path tempDir() {
  static fs::path dir;
  if (dir.empty()) {
    std::error_code ec;
    dir = fs::temp_directory_path(ec) / ("doggystyle_prefs_test_" + uniqueSuffix());
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);
  }
  return dir;
}
void writeFile(const fs::path& p, const std::string& text) { std::ofstream(p, std::ios::binary) << text; }
bool isDefault(const Prefs& p) { return p.size == Prefs{}.size; }

// Only SIZE is this plug-in's own: wear, notes layer, fonts, RECALL MARKS and the NAM model folders are the suite's
// (Common.prefs, fairy_ui/common_prefs.h; the folders are tested in test_editor.cpp through modelFolderStore).
void prefsDefaults() {
  const Prefs p;
  ASSERT_TRUE(p.size == FairyTapes::Ui::EditorSize::S100);   // SIZE 100 %
}

void prefsMissingEmptyOrCorruptFileGivesDefaults() {
  ASSERT_TRUE(isDefault(loadPrefs(tempDir() / "does_not_exist.prefs")));
  ASSERT_TRUE(isDefault(loadPrefs(fs::path())));
  ASSERT_TRUE(isDefault(loadPrefs(tempDir())));   // a folder, not a file
  const fs::path f = tempDir() / "bad.prefs";
  writeFile(f, "");
  ASSERT_TRUE(isDefault(loadPrefs(f)));
  writeFile(f, "{\"size\": \"125\"}\n=125\nsize\n\x01\x02garbage=\n");
  ASSERT_TRUE(isDefault(loadPrefs(f)));
  writeFile(f, std::string("size=75\n\0\0\0binary", 18));   // binary content: the whole file is ignored
  ASSERT_TRUE(isDefault(loadPrefs(f)));
  writeFile(f, std::string(70 * 1024, 'x'));                  // oversized (over 64 KiB)
  ASSERT_TRUE(isDefault(loadPrefs(f)));
  writeFile(f, "size=75\n" + std::string(70 * 1024, '#'));   // oversized with a good line in it
  ASSERT_TRUE(isDefault(loadPrefs(f)));
}

// What older versions wrote here (wear, notes, tapeFont, valuesFont and the model folders) is ignored when read (Common.prefs
// takes it over once, loadCommonPrefsMigrated) and never written again: the file holds the comment and size= only.
void test_only_size_is_kept() {
  using FairyTapes::Ui::EditorSize;
  const Prefs p = parsePrefs("wear=Heavy\nnotes=Hide\ntapeFont=RockSalt\nvaluesFont=Standard\nsize=90\nmodelFolders=set\nmodelFolder=/m\n");
  ASSERT_TRUE(p.size == EditorSize::S90);
  Prefs q;
  q.size = EditorSize::S125;
  const std::string text = serializePrefs(q);
  ASSERT_TRUE(text == "# Fairy Tapes - Doggystyle user preferences (safe to delete: defaults are used)\nsize=125\n");
  const fs::path f = tempDir() / "only_size" / "Doggystyle.prefs";
  ASSERT_TRUE(savePrefs(f, q));
  std::ifstream in(f);
  const std::string onDisk((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  ASSERT_TRUE(onDisk == text);
  std::error_code ec;
  std::size_t files = 0;
  for (const auto& e : fs::directory_iterator(f.parent_path(), ec)) {
    (void)e;
    ++files;
  }
  ASSERT_TRUE(files == 1);   // no temporary file left behind
}

// A bad size falls back on its own; the lines around it do not matter.
void prefsBadValuesFallBackOneByOne() {
  using FairyTapes::Ui::EditorSize;
  ASSERT_TRUE(parsePrefs("size=Rusty\n").size == EditorSize::S100);
  ASSERT_TRUE(parsePrefs("# only the size\n  size = 75  \r\nunknownKey=1\n").size == EditorSize::S75);
  ASSERT_TRUE(parsePrefs("size=90\n").size == EditorSize::S90);
}

// size= (SIZE of the editor window, this plug-in only): 75 / 90 / 100 / 125 or the label ("90 %"); anything else is the
// default 100; every size is written back and read again.
void prefsSizeKey() {
  using FairyTapes::Ui::EditorSize;
  ASSERT_TRUE(parsePrefs("size=90\n").size == EditorSize::S90 && parsePrefs("size=125 %\n").size == EditorSize::S125);
  ASSERT_TRUE(parsePrefs("size=75\n").size == EditorSize::S75 && parsePrefs("size=100\n").size == EditorSize::S100);
  for (const char* bad : {"size=80\n", "size=\n", "size=big\n", "size=-90\n", "size=1250\n"})
    ASSERT_TRUE(parsePrefs(bad).size == EditorSize::S100);
  const fs::path f = tempDir() / "size" / "Doggystyle.prefs";   // folders are created
  for (EditorSize z : {EditorSize::S75, EditorSize::S90, EditorSize::S100, EditorSize::S125}) {
    Prefs p;
    p.size = z;
    const std::string text = serializePrefs(p);
    ASSERT_TRUE(text.find(std::string("size=") + FairyTapes::Ui::sizeKey(z) + "\n") != std::string::npos);
    ASSERT_TRUE(text.find("Doggystyle") != std::string::npos && text.find("Hotline") == std::string::npos && text.find("Stripper") == std::string::npos);
    ASSERT_TRUE(savePrefs(f, p));
    ASSERT_TRUE(loadPrefs(f).size == z);
  }
  std::error_code ec;
  ASSERT_TRUE(!fs::exists(fs::path(f) += ".tmp", ec));   // no temporary file left behind
}

void prefsSaveFailsOnUnwritablePath() {
  ASSERT_TRUE(!savePrefs(fs::path(), Prefs{}));
  const fs::path blocker = tempDir() / "blocker";
  writeFile(blocker, "a file, not a folder");
  ASSERT_TRUE(!savePrefs(blocker / "Doggystyle.prefs", Prefs{}));   // parent is a file
  const fs::path dirAsFile = tempDir() / "is_a_dir";
  std::error_code ec;
  fs::create_directories(dirAsFile, ec);
  ASSERT_TRUE(!savePrefs(dirAsFile, Prefs{}));                    // target is a folder
}

void prefsOwnFilePerOs() {
#if defined(_WIN32)
  ASSERT_TRUE(prefsPathFor("C:/Users/u", "", "C:/Users/u/AppData/Roaming") ==
              fs::path("C:/Users/u/AppData/Roaming") / "FairyTapes" / "Doggystyle.prefs");
#elif defined(__APPLE__)
  ASSERT_TRUE(prefsPathFor("/Users/u", "", "") == fs::path("/Users/u/Library/Application Support/FairyTapes/Doggystyle.prefs"));
#else
  ASSERT_TRUE(prefsPathFor("/home/u", "", "") == fs::path("/home/u/.config/FairyTapes/Doggystyle.prefs"));
  ASSERT_TRUE(prefsPathFor("/home/u", "/xdg", "") == fs::path("/xdg/FairyTapes/Doggystyle.prefs"));
  ASSERT_TRUE(prefsPathFor("/home/u", "relative/xdg", "") == fs::path("/home/u/.config/FairyTapes/Doggystyle.prefs"));
#endif
  ASSERT_TRUE(prefsPathFor("", "", "").empty());
  // Own file, never another plug-in's (PillowTalk.prefs, the Stripper's) and never the suite's Common.prefs.
  ASSERT_TRUE(prefsPath().empty() || prefsPath().filename() == "Doggystyle.prefs");
}

// A file saved by an editor that adds a UTF-8 byte order mark: the first key is still read (and the mark alone is no key).
void test_prefs_utf8_bom_keeps_first_key() {
  const std::string bom = "\xEF\xBB\xBF";
  ASSERT_TRUE(parsePrefs(bom + "size=90\n").size == FairyTapes::Ui::EditorSize::S90);
  ASSERT_TRUE(isDefault(parsePrefs(bom)));
  const fs::path f = tempDir() / "bom" / "Doggystyle.prefs";
  std::error_code ec;
  fs::create_directories(f.parent_path(), ec);
  writeFile(f, bom + "size=125\r\n");
  ASSERT_TRUE(loadPrefs(f).size == FairyTapes::Ui::EditorSize::S125);
  // only at the very start: a mark further on is part of a line, as before
  ASSERT_TRUE(parsePrefs("unknown=1\n" + bom + "size=75\n").size == FairyTapes::Ui::EditorSize::S100);
}

// The atomic save writes a temporary file of its own: a leftover "<file>.tmp" (here a folder, which no write can replace)
// does not stop it, two saves at the same time both succeed, and no temporary file stays behind.
void test_prefs_save_uses_unique_temporary_file() {
  using FairyTapes::Ui::EditorSize;
  const fs::path dir = tempDir() / "unique_tmp";
  std::error_code ec;
  fs::remove_all(dir, ec);
  const fs::path f = dir / "Doggystyle.prefs";
  fs::create_directories(fs::path(f) += ".tmp", ec);   // a squatter at the old fixed name
  Prefs p;
  p.size = EditorSize::S125;
  ASSERT_TRUE(savePrefs(f, p));
  ASSERT_TRUE(loadPrefs(f).size == EditorSize::S125);
  fs::remove_all(fs::path(f) += ".tmp", ec);
  // two writers (two editors of the same user) racing on the same file
  std::atomic<int> failures{0};
  auto writer = [&](EditorSize z) {
    Prefs q;
    q.size = z;
    for (int i = 0; i < 300; ++i)
      if (!savePrefs(f, q)) ++failures;
  };
  std::thread a(writer, EditorSize::S75), b(writer, EditorSize::S125);
  a.join();
  b.join();
#if defined(_WIN32)
  // Windows may refuse a rename over a file the other writer has open at that moment (sharing violation): a save may
  // fail now and then there, it is reported and harmless; the file must still be whole and no temporary file left.
  ASSERT_TRUE(failures.load() < 600);
#else
  ASSERT_TRUE(failures.load() == 0);   // rename(2) replaces the target atomically
#endif
  ASSERT_TRUE(fs::is_regular_file(f, ec));
  const EditorSize last = loadPrefs(f).size;
  ASSERT_TRUE(last == EditorSize::S75 || last == EditorSize::S125);
  std::size_t files = 0;
  for (const auto& e : fs::directory_iterator(dir, ec)) {
    (void)e;
    ++files;
  }
  ASSERT_TRUE(files == 1);   // only Doggystyle.prefs
}

}  // namespace

int main() {
  RUN_TEST(layoutInsidePanelAndOneScrewMissingAtMost);
  RUN_TEST(layoutDeterministicAndSeedDependent);
  RUN_TEST(screwsIndependentOfWearLevelAndShared);
  RUN_TEST(screwsSitInTheCornersOfThePanel);
  RUN_TEST(tapesAreAtMostFourDegreesTilted);
  RUN_TEST(tapesNeverCoverControlsOrEachOther);
  RUN_TEST(tapeSlotsAreDistinctAndStable);
  RUN_TEST(everyTapeSlotIsReachable);
  RUN_TEST(panelWearIsDeterministicAndFitsThePanel);
  RUN_TEST(controlWearSeedsDifferPerControl);
  RUN_TEST(shownAngleIsInitialPlusUserRotation);
  RUN_TEST(withScrewAngleChangesOnlyThatScrew);
  RUN_TEST(screwSpecsForTheViews);
  RUN_TEST(tapeTextsPerSlot);
  RUN_TEST(tapeInkStaysOnTheTape);
  RUN_TEST(prefsDefaults);
  RUN_TEST(prefsMissingEmptyOrCorruptFileGivesDefaults);
  RUN_TEST(test_only_size_is_kept);
  RUN_TEST(prefsBadValuesFallBackOneByOne);
  RUN_TEST(prefsSizeKey);
  RUN_TEST(prefsSaveFailsOnUnwritablePath);
  RUN_TEST(prefsOwnFilePerOs);
  RUN_TEST(test_prefs_utf8_bom_keeps_first_key);
  RUN_TEST(test_prefs_save_uses_unique_temporary_file);
  std::error_code ec;
  fs::remove_all(tempDir(), ec);
  std::printf("doggystyle_decor_tests: %d passed, %d failed\n", g_passed, g_failed);
  return g_failed ? EXIT_FAILURE : EXIT_SUCCESS;
}
