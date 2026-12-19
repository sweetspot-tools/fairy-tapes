/**
 * Fairy Tapes · Deep Throat — editor behaviour without a window (build target: deep_throat_editor_tests).
 * A real Controller is the host; EditorTest (a friend of Editor) builds the views in a container instead of a frame,
 * runs the UI timer's work by hand and reaches the views. Drawing goes to an offscreen context: the pixels checked here
 * are the panel colour, the white box borders, the gap of the box titles, the LED / lamp colour families and the SCOPE
 * breath band; the exact colours, the fonts as the host
 * renders them and the 3D flip stay a manual check.
 * Also the recall marks (shared fairy_ui/recall_marks.h, mandatory for every plug-in since 2026-12-04; model: Pillow
 * Talk's tests): the pen marks on the knobs, MARK NOW and RECALL MARKS on the back, NOTES LAYER, Alt/Ctrl + double click,
 * the load rule of the controller and of the processor; and that the SETTINGS labels and hints fit the label column.
 * Also the preferences common to the suite (fairy_ui/common_prefs.h, Common.prefs in the scratch $XDG_CONFIG_HOME): the
 * back's appearance rows and RECALL MARKS write that file and not DeepThroat.prefs, an editor opens with it and follows it
 * while it is open (EditorTest::pollCommon stands for the timer), a deleted file means the defaults, an unknown folder
 * still applies the choice to the editor, a stale editor never overwrites another plug-in's choice, and a project load takes
 * the RECALL MARKS mode from it (processor and controller; the instance is not marked modified by the choice).
 */
#include "controller.h"
#include "params.h"
#include "processor.h"
#include "ui/back_modes.h"
#include "ui/back_settings.h"
#include "ui/editor.h"
#include "ui/layout.h"
#include "ui/dynamic_text.h"
#include "ui/panel_view.h"
#include "ui/decor.h"
#include "ui/prefs.h"
#include "ui/readout_view.h"
#include "ui/scope_view.h"
#include "ui/screw_angles.h"
#include "ui/tape_view.h"
#include "ui/tapes.h"
#include "ui/value_text.h"

#include "fairy_ui/back_view.h"
#include "fairy_ui/back_widgets.h"
#include "fairy_ui/common_prefs.h"
#include "fairy_ui/controls.h"
#include "fairy_ui/flip_view.h"
#include "fairy_ui/knob_math.h"
#include "fairy_ui/limited_text_edit.h"
#include "fairy_ui/meter_math.h"
#include "fairy_ui/meters.h"
#include "fairy_ui/rack_controls.h"
#include "fairy_ui/recall_marks_view.h"
#include "fairy_ui/silkscreen.h"
#include "fairy_ui/screw_view.h"
#include "fairy_ui/silkscreen_view.h"
#include "fairy_ui/tape_paper.h"
#include "fairy_ui/wear_view.h"

#include "state.h"

#include "public.sdk/source/common/memorystream.h"
#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "vstgui/lib/controls/ctextedit.h"
#include "vstgui/lib/events.h"
#include "vstgui/lib/cbitmap.h"
#include "vstgui/lib/cfont.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/coffscreencontext.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/lib/platform/platformfactory.h"
#include "vstgui/lib/vstguiinit.h"
#if SMTG_OS_LINUX
#include "vstgui/lib/platform/linux/linuxfactory.h"
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>
#include <thread>
#include <chrono>
#include <ctime>
#include <vector>

// The SDK's VSTGUI init hook asks the module for its factory; there is none in this test.
extern "C" Steinberg::IPluginFactory* GetPluginFactory() { return nullptr; }
void* moduleHandle = nullptr;   // normally set by the platform module entry point

namespace FairyTapes::DeepThroat::Ui {

// What the tests may reach inside the editor (the later tasks add controls, meters, tapes, screws and the back).
struct EditorTest {
  // Builds the editor's views in a container, as open() does in the frame.
  static VSTGUI::SharedPointer<VSTGUI::CViewContainer> build(Editor& ed) {
    auto root = VSTGUI::makeOwned<VSTGUI::CViewContainer>(VSTGUI::CRect(0, 0, Editor::kWidth, Editor::kHeight));
    ed.createViews(root);
    return root;
  }
  // Removes the views, as close() does (the parameters are no longer watched).
  static void destroy(Editor& ed, VSTGUI::CViewContainer* root) {
    ed.unwatchParameters();
    ed.closeValueEdit(false);
    ed.closeTapeEdit(false);
    ed.flip_.reset();
    root->removeAll(true);
    ed.resetViewPointers();
  }
  // Both sides of the panel in a container, as open() does in the frame: the front (a container with the views of
  // build()), the hidden back and the turn between them.
  static VSTGUI::SharedPointer<VSTGUI::CViewContainer> buildSides(Editor& ed) {
    auto root = VSTGUI::makeOwned<VSTGUI::CViewContainer>(VSTGUI::CRect(0, 0, Editor::kWidth, Editor::kHeight));
    ed.createSides(root);
    return root;
  }
  static VSTGUI::CViewContainer* front(const Editor& ed) { return ed.front_; }
  static FairyTapes::Ui::BackView* back(const Editor& ed) { return ed.back_; }
  static FairyTapes::Ui::TextLink* backLink(const Editor& ed) { return ed.backLink_; }
  static FairyTapes::Ui::PanelFlip& flip(Editor& ed) { return ed.flip_; }
  static const Prefs& prefs(const Editor& ed) { return ed.prefs_; }
  static const FairyTapes::Ui::CommonPrefs& common(const Editor& ed) { return ed.common_; }
  // What the timer does about once a second: the common preferences file again, what changed applied.
  static void pollCommon(Editor& ed) { ed.pollCommon(); }
  // A choice on the back, as its row reports it (also for the TAPE FONT stepper).
  static void changeSetting(Editor& ed, int key, int index) { ed.changeSetting(key, index); }
  // One run of the UI timer's work.
  static void tick(Editor& ed) { ed.onTimer(); }
  static PanelView* panel(const Editor& ed) { return ed.panel_; }
  // The control view bound to a parameter (nullptr when there is none).
  static FairyTapes::Ui::NormalizedControl* control(const Editor& ed, ParamID id) {
    return id < kNumParams ? ed.controls_[id] : nullptr;
  }
  static const FairyTapes::Ui::SilkscreenModel* silk(const Editor& ed) { return ed.silk_ ? &ed.silk_->model() : nullptr; }
  // The printed value of the first silkscreen item of `id` ("" when none).
  static std::string silkValue(const Editor& ed, int id) {
    if (const auto* m = silk(ed))
      for (std::size_t i = 0; i < m->size(); ++i)
        if (m->item(i).id == id) return m->value(i);
    return {};
  }
  // Whether every silkscreen item of `id` is dimmed (false when there is none).
  static bool silkDimmed(const Editor& ed, int id) {
    bool any = false, all = true;
    if (const auto* m = silk(ed))
      for (std::size_t i = 0; i < m->size(); ++i)
        if (m->item(i).id == id) {
          any = true;
          all = all && m->dimmed(i);
        }
    return any && all;
  }
  static const FairyTapes::Ui::SilkscreenModel::Tag* tag(const Editor& ed, int key) {
    if (const auto* m = silk(ed))
      for (const auto& t : m->tags())
        if (t.slot.key == key) return &t;
    return nullptr;
  }
  static ReadoutView* readouts(const Editor& ed) { return ed.readouts_; }
  static ReadoutView* lamp(const Editor& ed) { return ed.lamp_; }
  static VSTGUI::CTextEdit* valueEdit(const Editor& ed) { return ed.valueEdit_; }
  static void closeValueEdit(Editor& ed, bool confirm) { ed.closeValueEdit(confirm); }
  static bool handwritten(const Editor& ed) { return ed.valuesHandwritten_; }
  // The LEVEL rows (kMeterRows order), the clip LEDs (kClips order) and the SCOPE.
  static FairyTapes::Ui::MeterBar* bar(const Editor& ed, int i) { return ed.bars_[static_cast<std::size_t>(i)]; }
  static FairyTapes::Ui::ClipLed* clip(const Editor& ed, int i) { return ed.clips_[static_cast<std::size_t>(i)]; }
  static ScopeView* scope(const Editor& ed) { return ed.scope_; }
  static bool timerRunning(const Editor& ed) { return ed.timer_ != nullptr; }
  static void setHandwritten(Editor& ed, bool on) { ed.valuesHandwritten_ = on; }
  // Wear, tapes and screws (Task 10).
  static FairyTapes::Ui::WearView* wear(const Editor& ed) { return ed.wear_; }
  static const std::vector<TapeView*>& tapes(const Editor& ed) { return ed.tapes_; }
  static FairyTapes::Ui::ScrewView* screw(const Editor& ed, int i) { return ed.screws_[static_cast<std::size_t>(i)]; }
  static VSTGUI::CTextEdit* tapeEdit(const Editor& ed) { return ed.tapeEdit_; }
  static void closeTapeEdit(Editor& ed, bool confirm) { ed.closeTapeEdit(confirm); }
  static void loadAppearance(Editor& ed, const std::filesystem::path& file) { ed.loadAppearance(file); }
  // What open() does with the preferences (Wear and the fonts again, never SIZE).
  static void reloadAppearanceOnOpen(Editor& ed) { ed.reloadAppearanceOnOpen(); }
  // The size the window has now (the preference may be ahead of it when the host refused).
  static EditorSize appliedSize(const Editor& ed) { return ed.size_; }
  // A frame that was never opened (no window): the editor zooms it as it zooms the real one.
  static void setFrame(Editor& ed, VSTGUI::CFrame* frame) { ed.frame = frame; }
  // Gives the editor the host's IPlugFrame (nullptr takes it away), as the host does through IPlugView::setFrame.
  static Steinberg::tresult setPlugFrame(Editor& ed, Steinberg::IPlugFrame* frame) {
    return static_cast<Steinberg::IPlugView&>(ed).setFrame(frame);
  }
  static FairyTapes::Ui::TapeFontId valuesFont(const Editor& ed) { return ed.valuesFont_; }
  static FairyTapes::Ui::RecallMarksView* recallView(const Editor& ed) { return ed.recallView_; }
  // Every parameter from the controller, as the timer does for the host's changes.
  static void syncAll(Editor& ed) {
    for (Steinberg::Vst::ParamID id = 0; id < kNumParams; ++id) ed.syncFromController(id);
  }
};

} // namespace FairyTapes::DeepThroat::Ui

using namespace FairyTapes::DeepThroat;
using namespace FairyTapes::DeepThroat::Ui;

namespace {
int g_failed = 0, g_passed = 0;
Controller* g_ctl = nullptr;
std::filesystem::path g_prefsHome;   // the scratch $XDG_CONFIG_HOME: an editor made here never reads the user's file

// The suite's common preferences file in the scratch folder (what commonPrefsPath() gives with the scratch
// $XDG_CONFIG_HOME).
std::filesystem::path commonFile() { return g_prefsHome / "FairyTapes" / "Common.prefs"; }
// No common preferences file (the defaults), and the process cache told so.
void resetCommon() {
  std::error_code ec;
  std::filesystem::remove(commonFile(), ec);
  FairyTapes::Ui::invalidateCommonPrefsCache();
}
// The common preferences file holding `text` only (the cache told so).
void writeCommon(const std::string& text) {
  std::filesystem::create_directories(commonFile().parent_path());
  std::ofstream(commonFile(), std::ios::binary | std::ios::trunc) << text;
  FairyTapes::Ui::invalidateCommonPrefsCache();
}
// Makes commonPrefsPath() return `file` for the life of the guard (an empty path removes the override): a failed ASSERT
// leaves nothing behind.
struct CommonPathOverride {
  explicit CommonPathOverride(const std::filesystem::path& file) { FairyTapes::Ui::setCommonPrefsPathOverride(file); }
  ~CommonPathOverride() { FairyTapes::Ui::setCommonPrefsPathOverride({}); }
  CommonPathOverride(const CommonPathOverride&) = delete;
  CommonPathOverride& operator=(const CommonPathOverride&) = delete;
};
// Removes `path` (a file or a folder with what it holds) when the guard goes, also after a failed ASSERT.
struct RemoveOnExit {
  std::filesystem::path path;
  explicit RemoveOnExit(std::filesystem::path p) : path(std::move(p)) {}
  ~RemoveOnExit() {
    std::error_code ec;
    std::filesystem::remove_all(path, ec);
  }
  RemoveOnExit(const RemoveOnExit&) = delete;
  RemoveOnExit& operator=(const RemoveOnExit&) = delete;
};

#define ASSERT_TRUE(expr) do { \
  if (!(expr)) { \
    std::fprintf(stderr, "  FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #expr); \
    ++g_failed; return; \
  } \
} while(0)
// Every test starts with no Common.prefs (the defaults): what an earlier test chose never leaks into the next one.
#define RUN_TEST(fn) do { resetCommon(); const int before = g_failed; fn(); if (g_failed == before) ++g_passed; } while(0)

constexpr std::size_t kNumPanelTexts = std::size(kPanelTexts);

void setResourcePath(bool grain) {
#if SMTG_OS_LINUX
  if (auto* lf = VSTGUI::getPlatformFactory().asLinuxFactory()) lf->setResourcePath(grain ? DEEP_THROAT_ASSETS : "/nonexistent/");
#else
  (void)grain;
#endif
}

// Draws `v` into a 1000 x 614 offscreen bitmap at scale 1.
VSTGUI::SharedPointer<VSTGUI::CBitmap> drawOffscreen(VSTGUI::CView* v) {
  auto ctx = VSTGUI::COffscreenContext::create(VSTGUI::CPoint(Editor::kWidth, Editor::kHeight), 1.0);
  if (!ctx) return nullptr;
  ctx->beginDraw();
  v->draw(ctx);
  ctx->endDraw();
  return VSTGUI::SharedPointer<VSTGUI::CBitmap>(ctx->getBitmap());
}

struct Pixels {
  VSTGUI::SharedPointer<VSTGUI::CBitmapPixelAccess> access;
  VSTGUI::CColor at(int x, int y) const {
    VSTGUI::CColor c;
    if (access && access->setPosition(static_cast<uint32_t>(x), static_cast<uint32_t>(y))) access->getColor(c);
    return c;
  }
};
Pixels pixelsOf(VSTGUI::CBitmap* bmp) {
  return {VSTGUI::owned(VSTGUI::CBitmapPixelAccess::create(bmp, false))};
}
int brightness(const VSTGUI::CColor& c) { return std::max({c.red, c.green, c.blue}); }
// The brightest of the two pixel rows a 2 px line at `y` covers.
int lineBrightness(const Pixels& p, int x, int y) { return std::max(brightness(p.at(x, y - 1)), brightness(p.at(x, y))); }

// Width of a box title as drawTitledBox measures it. Duplicates private details of shared/ui/src/draw_util.cpp
// (drawTitledBox: title font Arial 14 bold): keep in step with it.
double titleWidth(const char* title) {
  auto ctx = VSTGUI::COffscreenContext::create(VSTGUI::CPoint(8, 8), 1.0);
  if (!ctx) return 0;
  ctx->beginDraw();
  ctx->setFont(VSTGUI::makeOwned<VSTGUI::CFontDesc>("Arial", 14, VSTGUI::kBoldFace));
  const double w = ctx->getStringWidth(title);
  ctx->endDraw();
  return w;
}

// The host side of the controller: counts what the editor sends (beginEdit / performEdit / endEdit per parameter).
class CountingHandler : public Steinberg::Vst::IComponentHandler {
public:
  int begins[kNumParams] = {}, performs[kNumParams] = {}, ends[kNumParams] = {};
  double last[kNumParams] = {};
  int others = 0;   // calls for ids outside the 25 parameters (kClearClips included)
  int clearBegins = 0, clearPerforms = 0, clearEnds = 0;   // the clip-clear trigger
  double clearLast = -1;

  void clear() { *this = CountingHandler(); }
  int total() const {
    int n = others;
    for (int i = 0; i < kNumParams; ++i) n += begins[i] + performs[i] + ends[i];
    return n;
  }
  Steinberg::tresult PLUGIN_API beginEdit(Steinberg::Vst::ParamID id) override {
    if (id == kClearClips) ++clearBegins;
    (id < kNumParams ? begins[id] : others) += 1;
    return Steinberg::kResultOk;
  }
  Steinberg::tresult PLUGIN_API performEdit(Steinberg::Vst::ParamID id, Steinberg::Vst::ParamValue v) override {
    if (id < kNumParams) {
      ++performs[id];
      last[id] = v;
    } else {
      if (id == kClearClips) {
        ++clearPerforms;
        clearLast = v;
      }
      ++others;
    }
    return Steinberg::kResultOk;
  }
  Steinberg::tresult PLUGIN_API endEdit(Steinberg::Vst::ParamID id) override {
    if (id == kClearClips) ++clearEnds;
    (id < kNumParams ? ends[id] : others) += 1;
    return Steinberg::kResultOk;
  }
  int latencyRestarts = 0;   // restartComponent(kLatencyChanged)
  Steinberg::tresult PLUGIN_API restartComponent(Steinberg::int32 flags) override {
    if (flags & Steinberg::Vst::kLatencyChanged) ++latencyRestarts;
    return Steinberg::kResultOk;
  }
  Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID iid, void** obj) override {
    QUERY_INTERFACE(iid, obj, Steinberg::FUnknown::iid, Steinberg::Vst::IComponentHandler)
    QUERY_INTERFACE(iid, obj, Steinberg::Vst::IComponentHandler::iid, Steinberg::Vst::IComponentHandler)
    *obj = nullptr;
    return Steinberg::kNoInterface;
  }
  Steinberg::uint32 PLUGIN_API addRef() override { return 1000; }
  Steinberg::uint32 PLUGIN_API release() override { return 1000; }
};
CountingHandler g_host;

// A controller that counts the texts it is asked to read (the typed values must go through it).
class SpyController : public Controller {
public:
  int parsed = 0;
  Steinberg::tresult PLUGIN_API getParamValueByString(Steinberg::Vst::ParamID id, Steinberg::Vst::TChar* string,
                                                      Steinberg::Vst::ParamValue& v) override {
    ++parsed;
    return Controller::getParamValueByString(id, string, v);
  }
};

double defaultOf(Steinberg::Vst::EditController* ctl, Steinberg::Vst::ParamID id) {
  const auto* p = ctl->getParameterObject(id);
  return p ? p->getInfo().defaultNormalizedValue : 0.0;
}
void resetParams(Steinberg::Vst::EditController* ctl) {
  for (Steinberg::Vst::ParamID id = 0; id < kNumParams; ++id) ctl->setParamNormalized(id, defaultOf(ctl, id));
}
std::string ascii(const Steinberg::Vst::String128 s) {
  std::string out;
  for (int i = 0; i < 128 && s[i]; ++i) out.push_back(static_cast<char>(s[i]));
  return out;
}
void toStr128(const std::string& in, Steinberg::Vst::String128 out) {
  std::size_t i = 0;
  for (; i < in.size() && i < 127; ++i) out[i] = static_cast<Steinberg::Vst::TChar>(in[i]);
  out[i] = 0;
}
bool near(double a, double b) { return std::fabs(a - b) < 1e-6; }
std::string readout(const Editor& ed, ReadoutId id) {
  const ReadoutView* r = EditorTest::readouts(ed);
  return r ? r->text(id) : std::string("<no view>");
}

// What the dynamic texts must read for the controller's current Mode, EQ Amount, Tone and Comp choices.
bool dynamicTextsMatch(const Editor& ed) {
  const Mode m = modeFromNorm(g_ctl->getParamNormalized(kMode));
  const double eq = g_ctl->getParamNormalized(kEqAmount), tone = g_ctl->getParamNormalized(kTone);
  const int ratio = compRatioChoiceFromNorm(g_ctl->getParamNormalized(kCompRatio));
  const int dist = compDistChoiceFromNorm(g_ctl->getParamNormalized(kCompDist));
  const int hpf = compHpfChoiceFromNorm(g_ctl->getParamNormalized(kCompHpf));
  auto tagIs = [&](int key, const std::string& want) {
    const auto* t = EditorTest::tag(ed, key);
    if (!t || t->text != want) std::fprintf(stderr, "  tag %d: \"%s\" (expected \"%s\")\n", key, t ? t->text.c_str() : "-", want.c_str());
    return t && t->text == want;
  };
  auto valueIs = [&](int id, const std::string& want) {
    const std::string got = EditorTest::silkValue(ed, id);
    if (got != want) std::fprintf(stderr, "  value %d: \"%s\" (expected \"%s\")\n", id, got.c_str(), want.c_str());
    return got == want;
  };
  auto readoutIs = [&](ReadoutId id, const std::string& want) {
    const std::string got = readout(ed, id);
    if (got != want) std::fprintf(stderr, "  readout %d: \"%s\" (expected \"%s\")\n", (int)id, got.c_str(), want.c_str());
    return got == want;
  };
  const LatencyMode latency = g_ctl->decor().behaviour.latency;
  return tagIs(kTagModeName, modeTagLine1(m)) && tagIs(kTagModeInfo, modeTagLine2(m)) && tagIs(kTagBreath, detectorTag(m, latency)) &&
         readoutIs(ReadoutId::LiveDetector, liveDetectorText(latency)) &&
         tagIs(kTagDeEss, deEssNote(m)) && readoutIs(ReadoutId::RiderInfo, riderMaxText(m)) &&
         readoutIs(ReadoutId::EqHpf, eqHpfText(m, eq)) && readoutIs(ReadoutId::EqMud, eqMudText(m, eq)) &&
         readoutIs(ReadoutId::ToneMud, toneGainText(m, 0, tone)) && readoutIs(ReadoutId::TonePresence, toneGainText(m, 1, tone)) &&
         readoutIs(ReadoutId::ToneAir, toneGainText(m, 2, tone)) && valueIs(kCompRatio, ratioText(ratio, m)) &&
         valueIs(kCompDist, distText(dist, m)) && valueIs(kCompHpf, hpfChoiceText(hpf));
}

// ---- Tests ----------------------------------------------------------------------------------------------------------

// The panel layer is the bottom view of the editor and covers the whole 1000 x 614 panel; clicks go through it.
void test_panel_layer_built() {
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  PanelView* panel = EditorTest::panel(ed);
  ASSERT_TRUE(panel != nullptr);
  ASSERT_TRUE(root->getNbViews() >= 1 && root->getView(0) == panel);
  const VSTGUI::CRect r = panel->getViewSize();
  ASSERT_TRUE(r.left == 0 && r.top == 0 && r.getWidth() == kEditorWidth && r.getHeight() == kEditorHeight);
  ASSERT_TRUE(!panel->getMouseEnabled());
  EditorTest::destroy(ed, root);
  ASSERT_TRUE(EditorTest::panel(ed) == nullptr);
}

// Every kPanelTexts string is drawn once, in table order, at its position with its alignment.
void test_panel_texts_from_layout() {
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  PanelView* panel = EditorTest::panel(ed);
  ASSERT_TRUE(panel != nullptr);
  ASSERT_TRUE(drawOffscreen(root) != nullptr);
  const auto& drawn = panel->drawnTexts();
  ASSERT_TRUE(drawn.size() == kNumPanelTexts);
  for (std::size_t i = 0; i < kNumPanelTexts; ++i) {
    const PanelText& t = kPanelTexts[i];
    const PanelView::DrawnText& d = drawn[i];
    ASSERT_TRUE(d.text && !std::strcmp(d.text, t.text));
    ASSERT_TRUE(d.width > 0 && d.y == t.y);
    const double anchor = t.align == FairyTapes::Ui::TextAlign::Left    ? d.left
                          : t.align == FairyTapes::Ui::TextAlign::Right ? d.left + d.width
                                                                        : d.left + d.width / 2;
    ASSERT_TRUE(std::fabs(anchor - t.x) < 1e-6);
  }
  EditorTest::destroy(ed, root);
}

// The global bypass dims (35 %) only the texts flagged dimsWithBypass; a module out dims only its texts.
void test_panel_dims_only_flagged_texts() {
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  PanelView* panel = EditorTest::panel(ed);
  ASSERT_TRUE(panel != nullptr);
  auto alphas = [&]() { drawOffscreen(root); return panel->drawnTexts(); };
  auto plain = alphas();
  ASSERT_TRUE(plain.size() == kNumPanelTexts);
  for (const auto& d : plain) ASSERT_TRUE(d.alpha == 1.f);
  panel->setDimmed(true);
  auto dimmed = alphas();
  ASSERT_TRUE(dimmed.size() == kNumPanelTexts);
  int dimCount = 0;
  for (std::size_t i = 0; i < kNumPanelTexts; ++i) {
    ASSERT_TRUE(dimmed[i].alpha == (kPanelTexts[i].dimsWithBypass ? 0.35f : 1.f));
    ASSERT_TRUE(panel->textDimmed(i) == kPanelTexts[i].dimsWithBypass);
    dimCount += dimmed[i].alpha < 1.f ? 1 : 0;
  }
  ASSERT_TRUE(dimCount > 0 && dimCount < static_cast<int>(kNumPanelTexts));
  panel->setDimmed(false);
  for (const auto& d : alphas()) ASSERT_TRUE(d.alpha == 1.f);
  DimState eqOut;
  eqOut.in[static_cast<int>(Module::Eq) - 1] = false;
  panel->setDimState(eqOut);
  auto eq = alphas();
  for (std::size_t i = 0; i < kNumPanelTexts; ++i) ASSERT_TRUE(eq[i].alpha == (kPanelTexts[i].module == Module::Eq ? 0.35f : 1.f));
  EditorTest::destroy(ed, root);
}

// Bypass and the six IN parameters changed on the controller dim the panel texts on the next UI timer run (dependents).
void test_tick_applies_controller_dimming() {
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  PanelView* panel = EditorTest::panel(ed);
  ASSERT_TRUE(panel != nullptr);
  EditorTest::tick(ed);
  ASSERT_TRUE(!panel->dimState().bypass);
  g_ctl->setParamNormalized(kBypass, 1.0);
  g_ctl->setParamNormalized(kToneIn, 0.0);
  ASSERT_TRUE(!panel->dimState().bypass);   // nothing changes before the tick
  EditorTest::tick(ed);
  const bool bypassed = panel->dimState().bypass, toneOut = !panel->dimState().in[static_cast<int>(Module::Tone) - 1];
  int othersIn = 0;
  for (int m = 1; m <= 6; ++m) othersIn += (m != static_cast<int>(Module::Tone) && panel->dimState().in[m - 1]) ? 1 : 0;
  g_ctl->setParamNormalized(kBypass, 0.0);
  g_ctl->setParamNormalized(kToneIn, 1.0);
  ASSERT_TRUE(bypassed && toneOut && othersIn == 5);
  EditorTest::tick(ed);
  ASSERT_TRUE(!panel->dimState().bypass && panel->dimState().in[static_cast<int>(Module::Tone) - 1]);
  EditorTest::destroy(ed, root);
  EditorTest::tick(ed);   // no views: nothing to touch
}

// The editor from createView, its views built and removed with timer runs in between, 50 times: every view and the
// editor itself are freed (reference counts back to the owner's, then to 0).
void test_editor_open_close_repeatedly() {
  for (int i = 0; i < 50; ++i) {
    Steinberg::IPlugView* view = g_ctl->createView(Steinberg::Vst::ViewType::kEditor);
    ASSERT_TRUE(view != nullptr);
    auto* ed = dynamic_cast<Editor*>(view);
    ASSERT_TRUE(ed != nullptr);
    auto root = EditorTest::build(*ed);
    PanelView* panel = EditorTest::panel(*ed);
    ASSERT_TRUE(panel != nullptr);
    panel->remember();
    EditorTest::tick(*ed);
    g_ctl->setParamNormalized(kBypass, (i & 1) ? 1.0 : 0.0);
    EditorTest::tick(*ed);
    EditorTest::destroy(*ed, root);
    EditorTest::tick(*ed);
    const auto left = panel->getNbReference();
    panel->forget();
    ASSERT_TRUE(left == 1);   // only the test's reference: the container let it go
    ASSERT_TRUE(root->getNbReference() == 1);
    ASSERT_TRUE(view->release() == 0);
  }
  g_ctl->setParamNormalized(kBypass, 0.0);
}

// Offscreen render of the front without the grain tile: panel colour in the left margin, white box border on an edge,
// the title gap of the bottom border not white while the border next to the gap is.
void test_render_smoke() {
  setResourcePath(false);
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  ed.setWearLevel(FairyTapes::Ui::WearLevel::Off);   // the panel layer alone (no marks, no tapes)
  auto bmp = drawOffscreen(root);
  ASSERT_TRUE(bmp != nullptr);
  ASSERT_TRUE(bmp->getWidth() == kEditorWidth && bmp->getHeight() == kEditorHeight);
  const Pixels px = pixelsOf(bmp);
  ASSERT_TRUE(px.access != nullptr);
  const VSTGUI::CColor margin = px.at(10, 300);   // left of the MODE box: tint #161617 with the soft light
  ASSERT_TRUE(margin.alpha == 255 && brightness(margin) >= 0x08 && brightness(margin) <= 0x30);
  ASSERT_TRUE(std::abs(margin.red - margin.blue) <= 4);
  for (const BoxSpec& b : kBoxes) {
    const int left = static_cast<int>(b.rect.x), midY = static_cast<int>(b.rect.y + b.rect.h / 2);
    const int bottom = static_cast<int>(b.rect.y + b.rect.h), cx = static_cast<int>(b.rect.x + b.rect.w / 2);
    ASSERT_TRUE(lineBrightness(px, left, midY) > 0xc0 || lineBrightness(px, left + 1, midY) > 0xc0);   // left edge
    ASSERT_TRUE(lineBrightness(px, left - 3, midY) < 0x40);   // outside it (the box on the left ends 6 px before)
    const double half = titleWidth(b.title) / 2;
    ASSERT_TRUE(half > 4);
    // 13 = kTitleGap of shared/ui/src/draw_util.cpp (blank run on each side of a box title): keep in step with it.
    const int inGap = static_cast<int>(cx - half - 13.0 / 2), besideGap = static_cast<int>(cx - half - 13 - 8);
    ASSERT_TRUE(lineBrightness(px, inGap, bottom) < 0x60);    // the blank run before the title
    ASSERT_TRUE(lineBrightness(px, besideGap, bottom) > 0xc0);   // the bottom border goes on outside the gap
    ASSERT_TRUE(lineBrightness(px, besideGap, static_cast<int>(b.rect.y)) > 0xc0);   // the top border has no gap
    ASSERT_TRUE(lineBrightness(px, cx, static_cast<int>(b.rect.y)) > 0xc0);
  }
  EditorTest::destroy(ed, root);
}

// The texts are really drawn, not only recorded: the white bold italic "DEEP THROAT" (layout x 34, baseline 58, 38 px)
// lights many pixels of its block well above the dark panel.
void test_title_text_is_drawn() {
  setResourcePath(false);
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  ed.setWearLevel(FairyTapes::Ui::WearLevel::Off);
  auto bmp = drawOffscreen(root);
  ASSERT_TRUE(bmp != nullptr);
  const Pixels px = pixelsOf(bmp);
  const PanelText& title = kPanelTexts[0];
  ASSERT_TRUE(!std::strcmp(title.text, "DEEP THROAT"));
  int bright = 0, dark = 0;
  for (int y = static_cast<int>(title.y) - 24; y <= static_cast<int>(title.y) - 2; ++y)
    for (int x = static_cast<int>(title.x); x <= static_cast<int>(title.x) + 220; ++x) {
      const int b = brightness(px.at(x, y));
      bright += b > 0xc0 ? 1 : 0;
      dark += b < 0x40 ? 1 : 0;
    }
  EditorTest::destroy(ed, root);
  ASSERT_TRUE(bright > 300);   // letter strokes
  ASSERT_TRUE(dark > 300);     // and the panel between them
}

// The grain tile is drawn when the asset is found (pixels of a blank row vary) and the panel is plain when it is
// missing (the soft light is vertical only: the row is one colour).
void test_panel_grain_when_asset_found() {
  auto rowSpread = [](bool grain) {
    setResourcePath(grain);
    Editor ed(g_ctl);
    auto root = EditorTest::build(ed);
    ed.setWearLevel(FairyTapes::Ui::WearLevel::Off);
    auto bmp = drawOffscreen(root);
    // The widest spread of one row of the left margin (clear of boxes, texts and screws), over many rows: the finer grain
    // of the textures rendered from the preview filters (2026-12-03) varies little on a short row.
    int widest = 0;
    if (bmp) {
      const Pixels px = pixelsOf(bmp);
      for (int y = 240; y <= 420; ++y) {
        int lo = 255, hi = 0;
        for (int x = 6; x <= 20; ++x) {
          const int v = px.at(x, y).red;
          lo = std::min(lo, v);
          hi = std::max(hi, v);
        }
        widest = std::max(widest, hi - lo);
      }
    }
    EditorTest::destroy(ed, root);
    return bmp ? widest : -1;
  };
  const int plain = rowSpread(false), grain = rowSpread(true);
  setResourcePath(false);
  ASSERT_TRUE(plain >= 0 && plain <= 2);
  ASSERT_TRUE(grain > plain + 2);
}

// ---- Controls bound to the parameters (Task 8) ----------------------------------------------------------------------

using Kind = FairyTapes::DeepThroat::Ui::Kind;
using FairyTapes::Ui::NormalizedControl;

// The value strings under the knobs are the controller's: getParamStringByValue gives exactly formatKnobValue, its
// parser reads them back like parseKnobValue, and the editor prints the controller's string after a host change.
void test_value_text_matches_controller() {
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  int knobs = 0;
  for (const ControlSpec& c : kControls) {
    if (c.kind != Kind::Knob) continue;
    ++knobs;
    for (double n : {0.0, 0.25, 0.5, 1.0}) {
      Steinberg::Vst::String128 s{};
      ASSERT_TRUE(g_ctl->getParamStringByValue(c.id, n, s) == Steinberg::kResultOk);
      const std::string host = ascii(s);
      if (host != formatKnobValue(c.id, n)) std::fprintf(stderr, "  param %u at %.2f: host \"%s\" panel \"%s\"\n", (unsigned)c.id, n, host.c_str(), formatKnobValue(c.id, n).c_str());
      ASSERT_TRUE(host == formatKnobValue(c.id, n));
      Steinberg::Vst::ParamValue back = -1;
      double mine = -2;
      ASSERT_TRUE(g_ctl->getParamValueByString(c.id, s, back) == Steinberg::kResultOk && parseKnobValue(c.id, host, mine));
      ASSERT_TRUE(back == mine);
      g_ctl->setParamNormalized(c.id, n);
      EditorTest::tick(ed);
      ASSERT_TRUE(EditorTest::silkValue(ed, static_cast<int>(c.id)) == host);
    }
  }
  ASSERT_TRUE(knobs == 12);
  resetParams(g_ctl);
  EditorTest::destroy(ed, root);
}

// One control view per parameter, of the kind and at the place of its ControlSpec; nothing else in the editor carries a
// parameter tag.
void test_every_param_has_exactly_one_control_view() {
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  int count[kNumParams] = {};
  for (uint32_t i = 0; i < root->getNbViews(); ++i)
    if (auto* c = dynamic_cast<VSTGUI::CControl*>(root->getView(i)))
      if (c->getTag() >= 0 && c->getTag() < kNumParams) ++count[c->getTag()];
  for (const ControlSpec& spec : kControls) {
    ASSERT_TRUE(count[spec.id] == 1);
    NormalizedControl* v = EditorTest::control(ed, spec.id);
    ASSERT_TRUE(v != nullptr && v->getTag() == static_cast<int32_t>(spec.id) && root->isChild(v));
    switch (spec.kind) {
    case Kind::Knob: ASSERT_TRUE(dynamic_cast<FairyTapes::Ui::RackKnob*>(v) != nullptr); break;
    case Kind::Toggle: ASSERT_TRUE(dynamic_cast<FairyTapes::Ui::RackToggle*>(v) != nullptr); break;
    case Kind::Choice: ASSERT_TRUE(dynamic_cast<FairyTapes::Ui::RackLitChoice*>(v) != nullptr); break;
    case Kind::Cycle: ASSERT_TRUE(dynamic_cast<FairyTapes::Ui::RackCycle*>(v) != nullptr); break;
    }
    const VSTGUI::CRect r = v->getViewSize();
    const Rect want = viewRect(spec);
    ASSERT_TRUE(near(r.left, want.x) && near(r.top, want.y) && near(r.getWidth(), want.w) && near(r.getHeight(), want.h));
    ASSERT_TRUE(near(v->getDefaultValue(), defaultOf(g_ctl, spec.id)));
  }
  EditorTest::destroy(ed, root);
  for (const ControlSpec& spec : kControls) ASSERT_TRUE(EditorTest::control(ed, spec.id) == nullptr);
}

// A host change (automation, preset, undo) on any of the 25 parameters reaches its control on the next timer run and
// not before (update() only flags), and nothing goes back to the host.
void test_editor_controls_follow_host() {
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  g_ctl->setComponentHandler(&g_host);
  g_host.clear();
  for (const ControlSpec& spec : kControls) {
    NormalizedControl* v = EditorTest::control(ed, spec.id);
    ASSERT_TRUE(v != nullptr);
    const double cur = g_ctl->getParamNormalized(spec.id);
    const double target = spec.kind == Kind::Knob ? (cur < 0.5 ? 0.8 : 0.2) : (cur < 0.5 ? 1.0 : 0.0);
    const float before = v->getValueNormalized();
    ASSERT_TRUE(near(before, cur));
    g_ctl->setParamNormalized(spec.id, target);
    ASSERT_TRUE(v->getValueNormalized() == before);   // only flagged: the timer applies it
    EditorTest::tick(ed);
    if (!near(v->getValueNormalized(), target)) std::fprintf(stderr, "  param %u did not follow\n", (unsigned)spec.id);
    ASSERT_TRUE(near(v->getValueNormalized(), target));
    if (spec.kind == Kind::Knob) ASSERT_TRUE(EditorTest::silkValue(ed, static_cast<int>(spec.id)) == formatKnobValue(spec.id, target));
  }
  ASSERT_TRUE(dynamicTextsMatch(ed));   // Puke, AUTO ratio and dist moved, SC HPF off
  ASSERT_TRUE(g_host.total() == 0);     // no echo
  resetParams(g_ctl);
  EditorTest::tick(ed);
  for (const ControlSpec& spec : kControls) ASSERT_TRUE(near(EditorTest::control(ed, spec.id)->getValueNormalized(), defaultOf(g_ctl, spec.id)));
  ASSERT_TRUE(g_host.total() == 0);
  g_ctl->setComponentHandler(nullptr);
  EditorTest::destroy(ed, root);
}

// A user gesture (begin, one value, end) reaches the host as exactly one beginEdit / performEdit / endEdit, and the
// timer runs that follow do not send it back.
void test_user_edit_reaches_host_once() {
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  g_ctl->setComponentHandler(&g_host);
  struct Case { ParamID id; float value; };
  for (const Case& k : {Case{kInput, 0.75f}, Case{kRiderIn, 0.f}, Case{kMode, 0.5f}, Case{kCompRatio, 3.f / 7.f}, Case{kTone, 0.25f}}) {
    g_host.clear();
    NormalizedControl* v = EditorTest::control(ed, k.id);
    ASSERT_TRUE(v != nullptr);
    v->beginEdit();
    v->setValueNormalized(k.value);
    v->valueChanged();
    v->endEdit();
    ASSERT_TRUE(g_host.begins[k.id] == 1 && g_host.performs[k.id] == 1 && g_host.ends[k.id] == 1);
    ASSERT_TRUE(near(g_host.last[k.id], k.value) && near(g_ctl->getParamNormalized(k.id), k.value));
    ASSERT_TRUE(g_host.total() == 3);
    for (int t = 0; t < 3; ++t) EditorTest::tick(ed);
    ASSERT_TRUE(g_host.total() == 3);   // no echo
    ASSERT_TRUE(near(v->getValueNormalized(), k.value));
  }
  ASSERT_TRUE(EditorTest::silkValue(ed, kInput) == "+6.0 dB" && EditorTest::silkValue(ed, kTone) == "-50 %");
  ASSERT_TRUE(dynamicTextsMatch(ed));   // Sing and ratio 4:1, from the user's edits
  g_ctl->setComponentHandler(nullptr);
  resetParams(g_ctl);
  EditorTest::destroy(ed, root);
}

// The mouse wheel over a knob, sent through both sides of the panel as the frame sends it (nothing above the knobs takes
// it): every knob moves kWheelStep per notch, Shift a tenth of it, each notch one host edit with its printed value and no
// echo; dimmed by BYPASS the knobs stay operable, as by the drag.
void test_wheel_turns_every_knob() {
  resetParams(g_ctl);
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  g_ctl->setComponentHandler(&g_host);
  auto wheelAt = [&](FairyTapes::Ui::RackKnob* knob, double notches, bool shift) {
    VSTGUI::MouseWheelEvent e;
    e.mousePosition = knob->center();   // the front sits at the origin of the root
    e.deltaY = notches;
    if (shift) e.modifiers.add(VSTGUI::ModifierKey::Shift);
    root->dispatchEvent(e);
    return e.consumed;
  };
  int knobs = 0;
  for (const bool bypass : {false, true}) {
    g_ctl->setParamNormalized(kBypass, bypass ? 1.0 : 0.0);
    for (const ControlSpec& spec : kControls) {
      if (spec.kind != Kind::Knob) continue;
      auto* knob = dynamic_cast<FairyTapes::Ui::RackKnob*>(EditorTest::control(ed, spec.id));
      ASSERT_TRUE(knob != nullptr && knob->isVisible() && knob->stepCount() == 0);
      g_ctl->setParamNormalized(spec.id, 0.5);
      EditorTest::tick(ed);
      if (!bypass) ++knobs;
      g_host.clear();
      if (!wheelAt(knob, 1, false)) std::fprintf(stderr, "  knob %u: the wheel did not reach it\n", (unsigned)spec.id);
      ASSERT_TRUE(g_host.begins[spec.id] == 1 && g_host.performs[spec.id] == 1 && g_host.ends[spec.id] == 1 && g_host.total() == 3);
      const double up = 0.5 + FairyTapes::Ui::kWheelStep;
      ASSERT_TRUE(std::fabs(g_ctl->getParamNormalized(spec.id) - up) < 1e-6);
      ASSERT_TRUE(EditorTest::silkValue(ed, static_cast<int>(spec.id)) == formatKnobValue(spec.id, g_ctl->getParamNormalized(spec.id)));
      EditorTest::tick(ed);
      ASSERT_TRUE(g_host.total() == 3);   // no echo
      ASSERT_TRUE(wheelAt(knob, -1, true));   // Shift: fine
      ASSERT_TRUE(g_host.total() == 6);
      ASSERT_TRUE(std::fabs(g_ctl->getParamNormalized(spec.id) - (up - FairyTapes::Ui::kWheelStep * FairyTapes::Ui::kFineDragFactor)) < 1e-6);
    }
  }
  ASSERT_TRUE(knobs == 12);
  g_ctl->setComponentHandler(nullptr);
  resetParams(g_ctl);
  EditorTest::destroy(ed, root);
}

// A double click on a knob brings it back to its default as one undoable edit.
void test_double_click_resets_default() {
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  g_ctl->setComponentHandler(&g_host);
  int knobs = 0;
  for (const ControlSpec& spec : kControls) {
    if (spec.kind != Kind::Knob) continue;
    ++knobs;
    auto* knob = dynamic_cast<FairyTapes::Ui::RackKnob*>(EditorTest::control(ed, spec.id));
    ASSERT_TRUE(knob != nullptr);
    const double def = defaultOf(g_ctl, spec.id);
    const double away = def < 0.5 ? 0.9 : 0.1;
    g_ctl->setParamNormalized(spec.id, away);
    EditorTest::tick(ed);
    ASSERT_TRUE(near(knob->getValueNormalized(), away));
    g_host.clear();
    VSTGUI::CPoint at = knob->center();
    knob->onMouseDown(at, VSTGUI::CButtonState(VSTGUI::kLButton | VSTGUI::kDoubleClick));
    ASSERT_TRUE(g_host.begins[spec.id] == 1 && g_host.performs[spec.id] == 1 && g_host.ends[spec.id] == 1 && g_host.total() == 3);
    ASSERT_TRUE(near(g_ctl->getParamNormalized(spec.id), def) && near(knob->getValueNormalized(), def));
    ASSERT_TRUE(EditorTest::silkValue(ed, static_cast<int>(spec.id)) == formatKnobValue(spec.id, def));
    EditorTest::tick(ed);
    ASSERT_TRUE(g_host.total() == 3);
  }
  ASSERT_TRUE(knobs == 12);
  g_ctl->setComponentHandler(nullptr);
  resetParams(g_ctl);
  EditorTest::destroy(ed, root);
}

// Mode from the host: the block tags, the read-outs and the AUTO values of the Comp selectors are the dynamic_text.h
// strings for the new mode (with EQ Amount and Tone away from their defaults).
void test_mode_change_updates_dynamic_texts() {
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  ASSERT_TRUE(dynamicTextsMatch(ed));   // at open
  ASSERT_TRUE(riderMaxText(Mode::Speak) != riderMaxText(Mode::Puke) && detectorTag(Mode::Sing) != detectorTag(Mode::Puke));
  g_ctl->setParamNormalized(kEqAmount, 0.8);
  g_ctl->setParamNormalized(kTone, 0.9);
  EditorTest::tick(ed);
  for (int i : {2, 1, 0}) {
    const Mode m = static_cast<Mode>(i);
    g_ctl->setParamNormalized(kMode, i / 2.0);
    EditorTest::tick(ed);
    ASSERT_TRUE(modeFromNorm(g_ctl->getParamNormalized(kMode)) == m);
    ASSERT_TRUE(dynamicTextsMatch(ed));
    ASSERT_TRUE(EditorTest::silkValue(ed, kCompRatio) == ratioText(0, m));
    ASSERT_TRUE(near(EditorTest::control(ed, kMode)->getValueNormalized(), i / 2.0));
  }
  // the Comp selectors and Tone follow their own parameters too
  g_ctl->setParamNormalized(kCompRatio, 6.0 / 7.0);
  g_ctl->setParamNormalized(kCompDist, 1.0 / 3.0);
  g_ctl->setParamNormalized(kCompHpf, 1.0);
  g_ctl->setParamNormalized(kTone, 0.1);
  EditorTest::tick(ed);
  ASSERT_TRUE(EditorTest::silkValue(ed, kCompRatio) == "10:1" && EditorTest::silkValue(ed, kCompDist) == "OFF" &&
              EditorTest::silkValue(ed, kCompHpf) == "150 Hz");
  ASSERT_TRUE(dynamicTextsMatch(ed));
  // the fixed tags of EQ and COMP
  ASSERT_TRUE(EditorTest::tag(ed, kTagEq) && EditorTest::tag(ed, kTagEq)->text == "FOLLOWS MODE \xC2\xB7 AMOUNT");
  ASSERT_TRUE(EditorTest::tag(ed, kTagComp) &&
              EditorTest::tag(ed, kTagComp)->text == "THRESHOLD SET BY AMOUNT \xC2\xB7 GAIN REDUCTION: SEE LEVEL");
  resetParams(g_ctl);
  EditorTest::destroy(ed, root);
}

// What is dimmed in the editor: controls, silkscreen items, read-outs, tags and panel texts, against the layout rules.
bool dimmingMatches(const Editor& ed, const DimState& s) {
  for (const ControlSpec& spec : kControls) {
    const bool want = controlDimmed(spec.id, s);
    NormalizedControl* v = EditorTest::control(ed, spec.id);
    if (!v || v->isDimmed() != want) {
      std::fprintf(stderr, "  control %u dimmed %d (expected %d)\n", (unsigned)spec.id, v ? (int)v->isDimmed() : -1, (int)want);
      return false;
    }
    if (spec.kind != Kind::Choice && EditorTest::silkDimmed(ed, static_cast<int>(spec.id)) != want) {
      std::fprintf(stderr, "  silkscreen %u dimmed %d (expected %d)\n", (unsigned)spec.id, (int)!want, (int)want);
      return false;
    }
  }
  const ReadoutView* r = EditorTest::readouts(ed);
  if (!r) return false;
  for (const Readout& ro : kReadouts)
    if (r->dimmed(ro.id) != (ro.module != Module::None && (s.bypass || moduleOut(ro.module, s)))) {   // the MODE text never dims
      std::fprintf(stderr, "  readout %d\n", (int)ro.id);
      return false;
    }
  const ReadoutView* lamp = EditorTest::lamp(ed);
  if (!lamp || lamp->lampDimmed() != (s.bypass || moduleOut(Module::Breath, s))) return false;
  for (const TagSpec& t : kTags) {
    const auto* tag = EditorTest::tag(ed, t.tag.key);
    const bool want = t.module != Module::None && (s.bypass || moduleOut(t.module, s));   // the MODE tags never dim
    if (!tag || tag->dimmed != want) {
      std::fprintf(stderr, "  tag %d\n", t.tag.key);
      return false;
    }
  }
  const PanelView* p = EditorTest::panel(ed);
  if (!p || p->dimState().bypass != s.bypass) return false;
  for (int m = 0; m < 6; ++m)
    if (p->dimState().in[m] != s.in[m]) return false;
  return true;
}

// A module's IN off dims that module's controls, printed parts, read-outs and tag (and nothing else), after one tick.
void test_in_off_dims_module_controls() {
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  ASSERT_TRUE(dimmingMatches(ed, DimState{}));
  for (int m = 1; m <= 6; ++m) {
    const auto mod = static_cast<Module>(m);
    g_ctl->setParamNormalized(inParamOf(mod), 0.0);
    DimState s{};
    s.in[m - 1] = false;
    ASSERT_TRUE(dimmingMatches(ed, DimState{}));   // not before the tick
    EditorTest::tick(ed);
    int dimmedControls = 0;
    for (const ControlSpec& spec : kControls) dimmedControls += EditorTest::control(ed, spec.id)->isDimmed() ? 1 : 0;
    ASSERT_TRUE(dimmedControls > 0);
    ASSERT_TRUE(!EditorTest::control(ed, inParamOf(mod))->isDimmed());   // its IN stays bright
    ASSERT_TRUE(dimmingMatches(ed, s));
    g_ctl->setParamNormalized(inParamOf(mod), 1.0);
    EditorTest::tick(ed);
    ASSERT_TRUE(dimmingMatches(ed, DimState{}));
  }
  EditorTest::destroy(ed, root);
}

// The two Listen buttons dim with their own module's IN (as in the preview), not with the other one's.
void test_listen_dims_with_its_module() {
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  g_ctl->setParamNormalized(kBreathIn, 0.0);
  EditorTest::tick(ed);
  ASSERT_TRUE(EditorTest::control(ed, kBreathListen)->isDimmed() && EditorTest::silkDimmed(ed, kBreathListen));
  ASSERT_TRUE(!EditorTest::control(ed, kDeEssListen)->isDimmed() && !EditorTest::silkDimmed(ed, kDeEssListen));
  g_ctl->setParamNormalized(kBreathIn, 1.0);
  g_ctl->setParamNormalized(kDeEssIn, 0.0);
  EditorTest::tick(ed);
  ASSERT_TRUE(EditorTest::control(ed, kDeEssListen)->isDimmed() && EditorTest::silkDimmed(ed, kDeEssListen));
  ASSERT_TRUE(!EditorTest::control(ed, kBreathListen)->isDimmed() && !EditorTest::silkDimmed(ed, kBreathListen));
  resetParams(g_ctl);
  EditorTest::tick(ed);
  ASSERT_TRUE(!EditorTest::control(ed, kDeEssListen)->isDimmed());
  EditorTest::destroy(ed, root);
}

// The global bypass dims every control but its own button, every printed part of them, the read-outs and the module
// tags; the MODE tags stay as they are.
void test_bypass_dims_everything_but_itself() {
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  g_ctl->setParamNormalized(kBypass, 1.0);
  EditorTest::tick(ed);
  DimState s{};
  s.bypass = true;
  ASSERT_TRUE(dimmingMatches(ed, s));
  ASSERT_TRUE(!EditorTest::control(ed, kBypass)->isDimmed() && !EditorTest::silkDimmed(ed, kBypass));
  for (const ControlSpec& spec : kControls)
    if (spec.id != kBypass) ASSERT_TRUE(EditorTest::control(ed, spec.id)->isDimmed());
  // bypass with a module out: still everything (the module's IN included) but the bypass
  g_ctl->setParamNormalized(kCompIn, 0.0);
  EditorTest::tick(ed);
  s.in[static_cast<int>(Module::Comp) - 1] = false;
  ASSERT_TRUE(dimmingMatches(ed, s));
  resetParams(g_ctl);
  EditorTest::tick(ed);
  ASSERT_TRUE(dimmingMatches(ed, DimState{}));
  EditorTest::destroy(ed, root);
}

// A click on a knob's printed value opens a text field with the number; what is typed is read by the controller
// (getParamValueByString) and applied as one edit; a text the controller refuses and Escape change nothing.
void test_typed_value_goes_through_the_controller() {
  SpyController spy;
  spy.initialize(nullptr);
  spy.setComponentHandler(&g_host);
  {
    Editor ed(&spy);
    auto root = EditorTest::build(ed);
    auto* knob = dynamic_cast<FairyTapes::Ui::RackKnob*>(EditorTest::control(ed, kInput));
    ASSERT_TRUE(knob != nullptr);
    auto open = [&]() {
      VSTGUI::CPoint at = knob->valueArea().getCenter();
      knob->onMouseDown(at, VSTGUI::CButtonState(VSTGUI::kLButton));
      return EditorTest::valueEdit(ed);
    };
    g_host.clear();
    VSTGUI::CTextEdit* field = open();
    ASSERT_TRUE(field != nullptr && root->isChild(field));
    ASSERT_TRUE(field->getText() == editFieldText(kInput, 0.5));
    ASSERT_TRUE(g_host.total() == 0);   // the click did not start a drag
    ASSERT_TRUE(open() == field);       // one field at a time
    field->setText("+6");
    ed.valueChanged(field);   // Enter
    EditorTest::closeValueEdit(ed, true);
    ASSERT_TRUE(EditorTest::valueEdit(ed) == nullptr && root->isChild(field) == false);
    ASSERT_TRUE(spy.parsed == 1);
    ASSERT_TRUE(near(spy.getParamNormalized(kInput), 0.75) && near(knob->getValueNormalized(), 0.75));
    ASSERT_TRUE(g_host.begins[kInput] == 1 && g_host.performs[kInput] == 1 && g_host.ends[kInput] == 1 && g_host.total() == 3);
    ASSERT_TRUE(EditorTest::silkValue(ed, kInput) == "+6.0 dB");
    // invalid: refused by the controller, nothing applied
    field = open();
    ASSERT_TRUE(field != nullptr && field->getText() == "+6.0");
    field->setText("loud");
    ed.valueChanged(field);
    EditorTest::closeValueEdit(ed, true);
    ASSERT_TRUE(spy.parsed == 2 && near(spy.getParamNormalized(kInput), 0.75) && g_host.total() == 3);
    // Escape: the field reports what was typed, nothing is read or applied
    field = open();
    ASSERT_TRUE(field != nullptr);
    field->setText("-12");
    VSTGUI::KeyboardEvent esc;
    esc.type = VSTGUI::EventType::KeyDown;
    esc.virt = VSTGUI::VirtualKey::Escape;
    field->onKeyboardEvent(esc);
    ed.valueChanged(field);
    EditorTest::closeValueEdit(ed, false);
    ASSERT_TRUE(spy.parsed == 2 && near(spy.getParamNormalized(kInput), 0.75) && g_host.total() == 3);
    EditorTest::destroy(ed, root);
  }
  spy.setComponentHandler(nullptr);
  spy.terminate();
}

// The values under the knobs are drawn by the handwriting (tape font) by default: the pixels of the Input value differ
// from the plain bold text drawn when the switch is off, and both draw something there.
void test_values_handwritten_by_default() {
  setResourcePath(false);
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  ASSERT_TRUE(EditorTest::handwritten(ed));
  auto region = [&]() {
    std::vector<int> px;
    auto bmp = drawOffscreen(root);
    if (!bmp) return px;
    const Pixels p = pixelsOf(bmp);
    for (int y = 200; y <= 216; ++y)
      for (int x = 52; x <= 106; ++x) px.push_back(brightness(p.at(x, y)));
    return px;
  };
  auto amberCount = [](const std::vector<int>& v) { return std::count_if(v.begin(), v.end(), [](int b) { return b > 0x90; }); };
  const auto hand = region();
  EditorTest::setHandwritten(ed, false);
  const auto plain = region();
  EditorTest::destroy(ed, root);
  ASSERT_TRUE(!hand.empty() && hand.size() == plain.size());
  ASSERT_TRUE(amberCount(hand) > 5 && amberCount(plain) > 5);
  int differing = 0;
  for (std::size_t i = 0; i < hand.size(); ++i) differing += std::abs(hand[i] - plain[i]) > 0x40 ? 1 : 0;
  ASSERT_TRUE(differing > 10);
}

// Off-grid host values of the stepped parameters (automation ramps): the face lit by the control is the step the DSP
// and the SDK display use (stepIndex = floor(n * count)), and the dynamic texts agree with it.
void test_stepped_controls_show_the_dsp_step() {
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  auto index = [&](ParamID id) {
    auto* c = dynamic_cast<FairyTapes::Ui::ChoiceButtons*>(EditorTest::control(ed, id));
    return c ? c->selectedIndex() : -1;
  };
  auto setTick = [&](ParamID id, double n) {
    g_ctl->setParamNormalized(id, n);
    EditorTest::tick(ed);
  };
  // Mode 0.3: SPEAK for the DSP (floor 0.9 = 0), not SING (round 0.6 = 1)
  setTick(kMode, 0.3);
  ASSERT_TRUE(index(kMode) == 0 && modeFromNorm(0.3) == Mode::Speak);
  ASSERT_TRUE(dynamicTextsMatch(ed) && EditorTest::tag(ed, kTagModeName)->text == modeTagLine1(Mode::Speak));
  for (double n : {0.26, 0.34, 0.7}) {
    setTick(kMode, n);
    ASSERT_TRUE(index(kMode) == FairyTapes::DeepThroat::detail::stepIndex(n, kModeCount));
    ASSERT_TRUE(dynamicTextsMatch(ed));
  }
  setTick(kCompRatio, 0.1);
  ASSERT_TRUE(index(kCompRatio) == 0 && EditorTest::silkValue(ed, kCompRatio) == ratioText(0, modeFromNorm(g_ctl->getParamNormalized(kMode))));
  for (double n : {0.49, 0.51, 1.0}) {
    setTick(kCompRatio, n);
    ASSERT_TRUE(index(kCompRatio) == FairyTapes::DeepThroat::detail::stepIndex(n, kCompRatioCount));
  }
  ASSERT_TRUE(index(kCompRatio) == 7);
  setTick(kCompDist, 0.2);   // floor 0.8 = 0 (AUTO), round 0.6 + 0.5 = 1
  ASSERT_TRUE(index(kCompDist) == 0 && dynamicTextsMatch(ed));
  setTick(kCompHpf, 0.3);    // floor 0.9 = 0 (OFF), round 1.1 = 1
  ASSERT_TRUE(index(kCompHpf) == 0 && dynamicTextsMatch(ed));
  // every stepped parameter on a fine grid
  struct Stepped { ParamID id; int count; };
  for (const Stepped& st : {Stepped{kMode, kModeCount}, Stepped{kCompRatio, kCompRatioCount}, Stepped{kCompDist, kCompDistCount},
                            Stepped{kCompHpf, kCompHpfCount}}) {
    for (int k = 0; k <= 100; ++k) {
      const double n = k / 100.0;
      setTick(st.id, n);
      const int want = FairyTapes::DeepThroat::detail::stepIndex(n, st.count);
      if (index(st.id) != want) std::fprintf(stderr, "  param %u at %.2f: face %d, DSP step %d\n", (unsigned)st.id, n, index(st.id), want);
      ASSERT_TRUE(index(st.id) == want);
    }
    ASSERT_TRUE(dynamicTextsMatch(ed));
  }
  resetParams(g_ctl);
  EditorTest::destroy(ed, root);
}


// ---- LEVEL meters, clip LEDs, SCOPE (Task 9) ------------------------------------------------------------------------

void resetDisplay(Steinberg::Vst::EditController* ctl) {
  for (Steinberg::Vst::ParamID id = kMeterBase; id < kNumDisplayIDs; ++id) ctl->setParamNormalized(id, defaultOf(ctl, id));
  ctl->setParamNormalized(kClearClips, 0.0);
}
int litLeds(const FairyTapes::Ui::MeterBar* b) { return b ? FairyTapes::Ui::ledsLit(b->level(), kMeterLeds) : -1; }
// Centre pixel of LED `i` of a LEVEL row.
VSTGUI::CColor ledPixel(const Pixels& px, const MeterRow& row, int i) {
  return px.at(static_cast<int>(kMeterFirstX + kMeterPitch * static_cast<float>(i)), static_cast<int>(row.cy));
}
bool isAmber(const VSTGUI::CColor& c) { return c.red > 0xc0 && c.green > 0x90 && c.green < 0xd0 && c.blue < 0x60; }   // #f0b429
bool isRed(const VSTGUI::CColor& c) { return c.red > 0xc0 && c.green < 0x60 && c.blue < 0x60; }                      // #e8392b
bool isGreen(const VSTGUI::CColor& c) { return c.green > 0xb0 && c.red < 0x60; }                                      // #37d04a
bool isOff(const VSTGUI::CColor& c) { return brightness(c) < 0x40; }                                                   // #2a2a2c
// The processor's side of the clip-clear trigger (processor.cpp): clears the clip flags and answers with 0.
void processorAcknowledgesClear() {
  if (g_ctl->getParamNormalized(kClearClips) < 0.5) return;
  g_ctl->setParamNormalized(kDispClipIn, 0.0);
  g_ctl->setParamNormalized(kDispClipOut, 0.0);
  g_ctl->setParamNormalized(kClearClips, 0.0);
}

// Each LEVEL row reads its own display parameter on the timer: distinct values per row, every value (0, 1, in between,
// NaN, out of range) lights the nearest number of the 15 LEDs, nothing moves before the tick.
void test_meters_follow_display_params() {
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  const double nan = std::numeric_limits<double>::quiet_NaN();
  const double values[] = {0.0, 1.0, 0.5, 0.27, nan, 2.0, -1.0, 0.93};
  const int want[] = {0, 15, 8, 4, 0, 15, 0, 14};   // round(v * 15); NaN -> 0, out of range clamped by the parameter
  constexpr int kN = static_cast<int>(std::size(values));
  for (int j = 0; j < kN; ++j) {
    for (int r = 0; r < kMeterRowCount; ++r) g_ctl->setParamNormalized(kMeterRows[r].id, values[(j + r) % kN]);
    if (j == 1) ASSERT_TRUE(litLeds(EditorTest::bar(ed, 0)) == want[0]);   // only flagged values: the timer applies them
    EditorTest::tick(ed);
    for (int r = 0; r < kMeterRowCount; ++r) {
      const int got = litLeds(EditorTest::bar(ed, r));
      if (got != want[(j + r) % kN]) std::fprintf(stderr, "  row %d step %d: %d lit (expected %d)\n", r, j, got, want[(j + r) % kN]);
      ASSERT_TRUE(got == want[(j + r) % kN]);
    }
  }
  resetDisplay(g_ctl);
  EditorTest::tick(ed);
  for (int r = 0; r < kMeterRowCount; ++r) ASSERT_TRUE(litLeds(EditorTest::bar(ed, r)) == 0);
  EditorTest::destroy(ed, root);
}

// The GR row is amber with the last four LEDs red (preview: i > 10 red); the level rows go green to red. Pixels.
void test_gr_row_amber_with_red_tail() {
  setResourcePath(false);
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  const MeterRow& gr = kMeterRows[4];
  ASSERT_TRUE(gr.id == kDispGr && gr.gainReduction);
  g_ctl->setParamNormalized(kDispGr, 1.0);
  g_ctl->setParamNormalized(kDispInL, 1.0);
  EditorTest::tick(ed);
  {
    auto bmp = drawOffscreen(root);
    ASSERT_TRUE(bmp != nullptr);
    const Pixels px = pixelsOf(bmp);
    for (int i = 0; i < kMeterLeds; ++i) {
      const VSTGUI::CColor c = ledPixel(px, gr, i);
      if (i <= 10) ASSERT_TRUE(isAmber(c));
      else ASSERT_TRUE(isRed(c));
    }
    ASSERT_TRUE(isGreen(ledPixel(px, kMeterRows[0], 0)) && isRed(ledPixel(px, kMeterRows[0], 14)));
    ASSERT_TRUE(isOff(ledPixel(px, kMeterRows[1], 0)));   // In R stays at 0
  }
  g_ctl->setParamNormalized(kDispGr, 0.5);   // 10.5 dB: 8 LEDs
  EditorTest::tick(ed);
  {
    auto bmp = drawOffscreen(root);
    const Pixels px = pixelsOf(bmp);
    for (int i = 0; i < kMeterLeds; ++i) {
      const VSTGUI::CColor c = ledPixel(px, gr, i);
      if (i < 8) ASSERT_TRUE(isAmber(c));
      else ASSERT_TRUE(isOff(c));
    }
  }
  resetDisplay(g_ctl);
  EditorTest::destroy(ed, root);
}

// The held peak of a level row stays for the hold time after the level falls, then falls (the timer passes its period).
void test_meter_peak_hold_falls_after_hold() {
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  FairyTapes::Ui::MeterBar* bar = EditorTest::bar(ed, 2);   // Out L
  ASSERT_TRUE(bar != nullptr && kMeterRows[2].id == kDispOutL);
  g_ctl->setParamNormalized(kDispOutL, 0.9);
  EditorTest::tick(ed);
  // the processor keeps writing (every 16 ms): one write per timer run
  auto run = [&](int n) {
    for (int t = 0; t < n; ++t) {
      g_ctl->setParamNormalized(kDispOutL, 0.1);
      EditorTest::tick(ed);
    }
  };
  run(40);   // 1.2 s < 1.5 s hold
  ASSERT_TRUE(near(bar->level(), 0.1) && near(bar->hold(), 0.9));
  run(40);   // 2.4 s: falling at 20 dB/s
  ASSERT_TRUE(bar->hold() < 0.85 && bar->hold() > 0.1);
  run(200);
  ASSERT_TRUE(near(bar->hold(), 0.1));
  resetDisplay(g_ctl);
  EditorTest::destroy(ed, root);
}

// Each clip LED follows its own parameter; a left click on either writes kClearClips = 1 through the host handler
// exactly once (begin, perform, end); the processor's answer (flags and trigger back to 0) turns both off.
void test_clip_led_follows_param_and_click_clears_via_trigger() {
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  FairyTapes::Ui::ClipLed* in = EditorTest::clip(ed, 0);
  FairyTapes::Ui::ClipLed* out = EditorTest::clip(ed, 1);
  ASSERT_TRUE(in && out && kClips[0].id == kDispClipIn && kClips[1].id == kDispClipOut);
  g_ctl->setParamNormalized(kDispClipIn, 1.0);
  EditorTest::tick(ed);
  ASSERT_TRUE(in->isLit() && !out->isLit());
  g_ctl->setParamNormalized(kDispClipIn, 0.0);
  g_ctl->setParamNormalized(kDispClipOut, 1.0);
  EditorTest::tick(ed);
  ASSERT_TRUE(!in->isLit() && out->isLit());
  g_ctl->setParamNormalized(kDispClipIn, 1.0);
  EditorTest::tick(ed);
  ASSERT_TRUE(in->isLit() && out->isLit());

  g_ctl->setComponentHandler(&g_host);
  for (int k = 0; k < 2; ++k) {
    g_host.clear();
    VSTGUI::CPoint where(kClips[k].cx, kClipRowY);
    FairyTapes::Ui::ClipLed* led = k == 0 ? in : out;
    ASSERT_TRUE(led->onMouseDown(where, VSTGUI::CButtonState(VSTGUI::kLButton)) == VSTGUI::kMouseEventHandled);
    ASSERT_TRUE(g_host.clearBegins == 1 && g_host.clearPerforms == 1 && g_host.clearEnds == 1);
    ASSERT_TRUE(g_host.clearLast == 1.0 && g_host.total() == 3);   // nothing else is sent
    ASSERT_TRUE(g_ctl->getParamNormalized(kClearClips) == 1.0);
    ASSERT_TRUE(in->isLit() && out->isLit());   // until the processor answers
    processorAcknowledgesClear();
    EditorTest::tick(ed);
    ASSERT_TRUE(!in->isLit() && !out->isLit());
    ASSERT_TRUE(g_ctl->getParamNormalized(kClearClips) == 0.0);
    ASSERT_TRUE(g_host.total() == 3);   // the answer is not echoed
    g_ctl->setParamNormalized(kDispClipIn, 1.0);
    g_ctl->setParamNormalized(kDispClipOut, 1.0);
    EditorTest::tick(ed);
  }
  g_host.clear();
  VSTGUI::CPoint where(kClips[0].cx, kClipRowY);
  ASSERT_TRUE(in->onMouseDown(where, VSTGUI::CButtonState(VSTGUI::kRButton)) == VSTGUI::kMouseEventNotHandled);
  ASSERT_TRUE(g_host.total() == 0);   // a right click clears nothing
  g_ctl->setComponentHandler(nullptr);
  resetDisplay(g_ctl);
  EditorTest::destroy(ed, root);
}

// One SCOPE point per timer run: the history grows to 292 points, then the oldest goes first (after 400 runs the oldest
// is run 108, the newest run 399).
void test_scope_history_grows_to_292() {
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  ScopeView* scope = EditorTest::scope(ed);
  ASSERT_TRUE(scope != nullptr && ScopeView::kPoints == 292);
  const int start = scope->history().size();   // the runs of build(): none
  ASSERT_TRUE(start == 0);
  auto voiceOf = [](int k) { return static_cast<float>(k / 1000.0); };
  auto riderOf = [](int k) { return static_cast<float>((k % 97) / 100.0); };
  for (int k = 0; k < 400; ++k) {
    g_ctl->setParamNormalized(kDispVoice, k / 1000.0);
    g_ctl->setParamNormalized(kDispRider, (k % 97) / 100.0);
    EditorTest::tick(ed);
    if (k == 99) {
      ASSERT_TRUE(scope->history().size() == 100);
      ASSERT_TRUE(scope->history().at(0).voice == voiceOf(0) && scope->history().at(99).voice == voiceOf(99));
    }
  }
  const auto& h = scope->history();
  ASSERT_TRUE(h.size() == 292);
  ASSERT_TRUE(h.at(0).voice == voiceOf(108) && h.at(0).rider == riderOf(108));
  ASSERT_TRUE(h.at(291).voice == voiceOf(399) && h.at(291).rider == riderOf(399));
  for (int i = 0; i < 292; ++i) ASSERT_TRUE(h.at(i).voice == voiceOf(108 + i));
  resetDisplay(g_ctl);
  EditorTest::destroy(ed, root);
}

// Voice, Rider gain and breath of each run land in their own trace (the newest column, at the right edge); a breath
// above 0.5 paints the red band over the full height of its columns, nothing elsewhere.
void test_scope_columns_follow_display_params() {
  setResourcePath(false);
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  ScopeView* scope = EditorTest::scope(ed);
  ASSERT_TRUE(scope != nullptr);
  const ScopePoint a{0.7f, 0.25f, 0.9f}, b{0.1f, 0.8f, 0.2f};
  for (const ScopePoint& p : {a, b}) {
    g_ctl->setParamNormalized(kDispVoice, p.voice);
    g_ctl->setParamNormalized(kDispRider, p.rider);
    g_ctl->setParamNormalized(kDispBreath, p.breath);
    EditorTest::tick(ed);
  }
  auto cols = scope->columns();
  ASSERT_TRUE(cols.size() == 2);
  const ScopeColumn ca = scopeColumnOf(a, kScopeRect), cb = scopeColumnOf(b, kScopeRect);
  ASSERT_TRUE(cols[0].voiceTop == ca.voiceTop && cols[0].riderY == ca.riderY && cols[0].breath);
  ASSERT_TRUE(cols[1].voiceTop == cb.voiceTop && cols[1].riderY == cb.riderY && !cols[1].breath);
  ASSERT_TRUE(ca.voiceTop != cb.voiceTop && ca.riderY != cb.riderY);
  ASSERT_TRUE(near(scope->columnX(1), kScopeRect.x + kScopeRect.w) && scope->columnX(0) < scope->columnX(1));

  // A full history, breath only in runs 100..149: the band shows there (red over the black), not at run 250.
  for (int k = 0; k < ScopeView::kPoints; ++k) {
    g_ctl->setParamNormalized(kDispVoice, 0.3);
    g_ctl->setParamNormalized(kDispRider, 0.5);
    g_ctl->setParamNormalized(kDispBreath, (k >= 100 && k < 150) ? 0.9 : 0.1);
    EditorTest::tick(ed);
  }
  cols = scope->columns();
  ASSERT_TRUE(static_cast<int>(cols.size()) == ScopeView::kPoints && cols[125].breath && !cols[250].breath && !cols[99].breath);
  auto bmp = drawOffscreen(root);
  ASSERT_TRUE(bmp != nullptr);
  const Pixels px = pixelsOf(bmp);
  const int y = static_cast<int>(kScopeRect.y + 6);   // above the traces (voice -40 dB, gain 0 dB in the middle)
  const VSTGUI::CColor inBand = px.at(static_cast<int>(scope->columnX(125)), y);
  const VSTGUI::CColor outBand = px.at(static_cast<int>(scope->columnX(250)), y);
  ASSERT_TRUE(inBand.red > 0x30 && inBand.red > 2 * inBand.green);
  ASSERT_TRUE(brightness(outBand) < 0x18);
  resetDisplay(g_ctl);
  EditorTest::destroy(ed, root);
}

// The BREATH lamp lights while the latest breath probability is above 0.5 (0.5 itself and NaN: off), and draws red.
void test_breath_lamp_lights_above_half() {
  setResourcePath(false);
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  ReadoutView* r = EditorTest::lamp(ed);
  ASSERT_TRUE(r != nullptr && !r->lampLit());
  const double nan = std::numeric_limits<double>::quiet_NaN();
  const struct { double p; bool lit; } cases[] = {{0.4, false}, {0.6, true}, {0.5, false}, {1.0, true}, {nan, false}, {0.51, true}, {0.0, false}};
  for (const auto& c : cases) {
    g_ctl->setParamNormalized(kDispBreath, c.p);
    EditorTest::tick(ed);
    ASSERT_TRUE(r->lampLit() == c.lit);
  }
  g_ctl->setParamNormalized(kDispBreath, 0.9);
  EditorTest::tick(ed);
  auto lampColour = [&]() {
    auto bmp = drawOffscreen(root);
    return pixelsOf(bmp).at(static_cast<int>(kBreathLamp.cx), static_cast<int>(kBreathLamp.cy));
  };
  ASSERT_TRUE(isRed(lampColour()));
  g_ctl->setParamNormalized(kDispBreath, 0.1);
  EditorTest::tick(ed);
  const VSTGUI::CColor off = lampColour();
  ASSERT_TRUE(off.red < 0x50 && off.green < 0x20);   // #3a1010
  resetDisplay(g_ctl);
  EditorTest::destroy(ed, root);
}

// SCOPE and LEVEL dim only with the global Bypass: the module INs off leave them lit; Bypass dims the scope, the GR row
// and its texts but not the IN / OUT rows nor the clip LEDs.
void test_scope_and_level_dim_only_on_bypass() {
  setResourcePath(false);
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  ScopeView* scope = EditorTest::scope(ed);
  PanelView* panel = EditorTest::panel(ed);
  ASSERT_TRUE(scope && panel);
  for (Steinberg::Vst::ParamID id = kMeterBase; id < kNumDisplayIDs; ++id) g_ctl->setParamNormalized(id, 1.0);
  const ParamID ins[] = {kRiderIn, kBreathIn, kEqIn, kDeEssIn, kCompIn, kToneIn};
  auto check = [&](bool bypass) {
    EditorTest::tick(ed);
    if (scope->dimmed() != bypass) return false;
    auto bmp = drawOffscreen(root);
    if (!bmp) return false;
    const Pixels px = pixelsOf(bmp);
    for (int r = 0; r < kMeterRowCount; ++r) {
      if (bypass && kMeterRows[r].gainReduction) {   // no gain reduction while bypassed: the row is empty
        if (litLeds(EditorTest::bar(ed, r)) != 0) return false;
        continue;
      }
      const bool dim = bypass && !kMeterRows[r].alwaysLit;
      const int lit = brightness(ledPixel(px, kMeterRows[r], 0));
      if (dim ? lit > 0x80 : lit < 0xc0) {
        std::fprintf(stderr, "  row %d brightness %d (bypass %d)\n", r, lit, (int)bypass);
        return false;
      }
    }
    for (const ClipSpec& c : kClips)
      if (!isRed(px.at(static_cast<int>(c.cx), static_cast<int>(kClipRowY)))) return false;
    for (std::size_t i = 0; i < kNumPanelTexts; ++i)
      if (!std::strcmp(kPanelTexts[i].text, "GR") && panel->textDimmed(i) != bypass) return false;
    return true;
  };
  ASSERT_TRUE(kMeterRows[4].id == kDispGr && !kMeterRows[4].alwaysLit);
  ASSERT_TRUE(check(false));
  for (ParamID id : ins) g_ctl->setParamNormalized(id, 0.0);
  ASSERT_TRUE(check(false));   // every IN off: no dimming here
  g_ctl->setParamNormalized(kBypass, 1.0);
  ASSERT_TRUE(check(true));
  for (ParamID id : ins) g_ctl->setParamNormalized(id, 1.0);
  ASSERT_TRUE(check(true));
  g_ctl->setParamNormalized(kBypass, 0.0);
  ASSERT_TRUE(check(false));
  resetParams(g_ctl);
  resetDisplay(g_ctl);
  EditorTest::destroy(ed, root);
}

// As the preview: a breath is shown (lamp, scope band) only while Breath IN is on and the plugin is not bypassed, and
// the GR row is empty while bypassed (Comp IN off already reads 0 from the engine). The display values stay as written.
void test_breath_and_gr_gated_by_in_and_bypass() {
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  ReadoutView* lamp = EditorTest::lamp(ed);
  ScopeView* scope = EditorTest::scope(ed);
  FairyTapes::Ui::MeterBar* gr = EditorTest::bar(ed, 4);
  ASSERT_TRUE(lamp && scope && gr && kMeterRows[4].id == kDispGr);
  g_ctl->setParamNormalized(kDispBreath, 0.9);
  g_ctl->setParamNormalized(kDispGr, 1.0);
  auto state = [&](bool breath, int grLit) {
    EditorTest::tick(ed);
    const auto cols = scope->columns();
    return !cols.empty() && lamp->lampLit() == breath && cols.back().breath == breath &&
           (scope->history().at(scope->history().size() - 1).breath > 0.f) == breath && litLeds(gr) == grLit;
  };
  ASSERT_TRUE(state(true, 15));
  g_ctl->setParamNormalized(kBreathIn, 0.0);
  ASSERT_TRUE(state(false, 15));   // Breath IN off: no breath shown, GR as it is
  g_ctl->setParamNormalized(kBreathIn, 1.0);
  ASSERT_TRUE(state(true, 15));
  g_ctl->setParamNormalized(kBypass, 1.0);
  ASSERT_TRUE(state(false, 0));    // Bypass: no breath, no gain reduction
  g_ctl->setParamNormalized(kCompIn, 0.0);
  g_ctl->setParamNormalized(kBypass, 0.0);
  ASSERT_TRUE(state(true, 15));    // Comp IN off is the engine's job (it reports 0): the editor shows what it gets
  ASSERT_TRUE(near(g_ctl->getParamNormalized(kDispBreath), 0.9) && near(g_ctl->getParamNormalized(kDispGr), 1.0));
  resetParams(g_ctl);
  resetDisplay(g_ctl);
  EditorTest::destroy(ed, root);
}

// As the preview: the Rider gain line of the SCOPE sits on 0 dB (the dashed middle, 0.5) while the global Bypass is on or
// RIDER IN is off, whatever the engine reports (it keeps riding under Bypass); otherwise it shows kDispRider.
void test_rider_line_at_zero_under_bypass_or_rider_off() {
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  ScopeView* scope = EditorTest::scope(ed);
  ASSERT_TRUE(scope != nullptr);
  auto rider = [&]() {
    g_ctl->setParamNormalized(kDispRider, 0.9);
    EditorTest::tick(ed);
    return scope->history().at(scope->history().size() - 1).rider;
  };
  ASSERT_TRUE(near(rider(), 0.9));
  g_ctl->setParamNormalized(kBypass, 1.0);
  ASSERT_TRUE(rider() == 0.5f);
  g_ctl->setParamNormalized(kBypass, 0.0);
  ASSERT_TRUE(near(rider(), 0.9));
  g_ctl->setParamNormalized(kRiderIn, 0.0);
  ASSERT_TRUE(rider() == 0.5f);
  g_ctl->setParamNormalized(kBreathIn, 0.0);   // another module's IN changes nothing
  g_ctl->setParamNormalized(kRiderIn, 1.0);
  ASSERT_TRUE(near(rider(), 0.9));
  ASSERT_TRUE(near(g_ctl->getParamNormalized(kDispRider), 0.9));   // the display value stays as written
  resetParams(g_ctl);
  resetDisplay(g_ctl);
  EditorTest::destroy(ed, root);
}

// Processing stops (the host deactivates the plug-in or stops calling process): the display values stop arriving and
// would stay frozen. After Editor::kDisplayStaleRuns timer runs with no display value from the host the editor shows
// neutral values: LEVEL rows falling to empty, clip LEDs and the BREATH lamp off, SCOPE points of silence with the Rider
// line on 0 dB. The controller counts every display value the host writes (the same value again too), so a steady
// signal never looks stopped; the first value that arrives again is shown at once.
void test_displays_go_neutral_when_processing_stops() {
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  ScopeView* scope = EditorTest::scope(ed);
  ReadoutView* lamp = EditorTest::lamp(ed);
  ASSERT_TRUE(scope && lamp && Editor::kDisplayStaleRuns >= 10 && Editor::kDisplayStaleRuns <= 34);   // 0.3..1 s
  auto write = [&]() {
    for (int r = 0; r < kMeterRowCount; ++r) g_ctl->setParamNormalized(kMeterRows[r].id, 1.0);
    g_ctl->setParamNormalized(kDispClipIn, 1.0);
    g_ctl->setParamNormalized(kDispClipOut, 1.0);
    g_ctl->setParamNormalized(kDispBreath, 0.9);
    g_ctl->setParamNormalized(kDispVoice, 0.8);
    g_ctl->setParamNormalized(kDispRider, 0.9);
  };
  auto live = [&]() {
    const ScopePoint& p = scope->history().at(scope->history().size() - 1);
    return litLeds(EditorTest::bar(ed, 0)) == 15 && EditorTest::clip(ed, 0)->isLit() && EditorTest::clip(ed, 1)->isLit() &&
           lamp->lampLit() && near(p.voice, 0.8) && near(p.rider, 0.9) && p.breath > 0.5f;
  };
  auto neutral = [&]() {
    const ScopePoint& p = scope->history().at(scope->history().size() - 1);
    return !EditorTest::clip(ed, 0)->isLit() && !EditorTest::clip(ed, 1)->isLit() && !lamp->lampLit() && p.voice == 0.f &&
           p.rider == 0.5f && p.breath == 0.f && litLeds(EditorTest::bar(ed, 4)) == 0;
  };
  for (int i = 0; i < 50; ++i) {   // the same values over and over: a steady signal, never stale
    write();
    EditorTest::tick(ed);
    ASSERT_TRUE(live());
  }
  for (int i = 0; i < Editor::kDisplayStaleRuns - 1; ++i) {
    EditorTest::tick(ed);
    ASSERT_TRUE(live());   // not yet: a few missed writes are normal
  }
  EditorTest::tick(ed);
  ASSERT_TRUE(neutral());
  for (int i = 0; i < 200; ++i) EditorTest::tick(ed);   // the level rows fall to empty, the peak hold with them
  ASSERT_TRUE(neutral() && litLeds(EditorTest::bar(ed, 0)) == 0 && EditorTest::bar(ed, 0)->hold() < 0.01);
  ASSERT_TRUE(near(g_ctl->getParamNormalized(kDispInL), 1.0));   // the controller's values are left alone
  write();
  EditorTest::tick(ed);
  ASSERT_TRUE(live());   // processing again
  resetDisplay(g_ctl);
  EditorTest::destroy(ed, root);
}

// No flash of old values: an editor opened on a stopped plug-in (display values written long ago) shows neutral values
// from its first timer run, and the first real write still shows at once. The clear trigger the editor itself writes on a
// clip click (kClearClips) is not a display value from the processor: it never makes stopped displays look live.
void test_stopped_displays_neutral_from_open_and_clear_click() {
  for (int r = 0; r < kMeterRowCount; ++r) g_ctl->setParamNormalized(kMeterRows[r].id, 1.0);
  g_ctl->setParamNormalized(kDispClipIn, 1.0);
  g_ctl->setParamNormalized(kDispBreath, 0.9);
  g_ctl->setParamNormalized(kDispVoice, 0.8);
  const uint32_t beat = g_ctl->displayBeat();
  g_ctl->setParamNormalized(kClearClips, 1.0);
  g_ctl->setParamNormalized(kClearClips, 0.0);
  ASSERT_TRUE(g_ctl->displayBeat() == beat);   // the editor's own trigger is not counted
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  ScopeView* scope = EditorTest::scope(ed);
  ReadoutView* lamp = EditorTest::lamp(ed);
  ASSERT_TRUE(scope && lamp);
  EditorTest::tick(ed);
  const ScopePoint& p = scope->history().at(scope->history().size() - 1);
  ASSERT_TRUE(p.voice == 0.f && p.breath == 0.f && !EditorTest::clip(ed, 0)->isLit() && !lamp->lampLit());
  ASSERT_TRUE(litLeds(EditorTest::bar(ed, 0)) == 0);
  // a click on a clip LED while stopped: still neutral
  VSTGUI::CPoint where(kClips[0].cx, kClipRowY);
  ASSERT_TRUE(EditorTest::clip(ed, 0)->onMouseDown(where, VSTGUI::CButtonState(VSTGUI::kLButton)) == VSTGUI::kMouseEventHandled);
  EditorTest::tick(ed);
  ASSERT_TRUE(!EditorTest::clip(ed, 0)->isLit() && litLeds(EditorTest::bar(ed, 0)) == 0);
  // processing again: the first write shows at once
  g_ctl->setParamNormalized(kDispInL, 1.0);
  EditorTest::tick(ed);
  ASSERT_TRUE(litLeds(EditorTest::bar(ed, 0)) == 15 && near(scope->history().at(scope->history().size() - 1).voice, 0.8));
  resetDisplay(g_ctl);
  EditorTest::destroy(ed, root);
}

// Open / close 50 times (the editor from createView) with timer runs in between: after close() no timer is left and a
// timer run touches none of the old views (meters, clips, scope keep their state while the display values move on).
void test_editor_timer_stops_on_close() {
  for (int i = 0; i < 50; ++i) {
    Steinberg::IPlugView* view = g_ctl->createView(Steinberg::Vst::ViewType::kEditor);
    ASSERT_TRUE(view != nullptr);
    auto* ed = dynamic_cast<Editor*>(view);
    ASSERT_TRUE(ed != nullptr);
    auto root = EditorTest::build(*ed);
    auto* bar = EditorTest::bar(*ed, 0);
    auto* clip = EditorTest::clip(*ed, 0);
    ScopeView* scope = EditorTest::scope(*ed);
    ASSERT_TRUE(bar && clip && scope);
    bar->remember();
    clip->remember();
    scope->remember();
    g_ctl->setParamNormalized(kDispInL, (i % 10) / 10.0 + 0.05);
    g_ctl->setParamNormalized(kDispClipIn, (i & 1) ? 1.0 : 0.0);
    EditorTest::tick(*ed);
    EditorTest::tick(*ed);
    const double level = bar->level();
    const bool lit = clip->isLit();
    const int points = scope->history().size();
    ASSERT_TRUE(points == 2 && lit == ((i & 1) != 0));
    EditorTest::destroy(*ed, root);
    ed->close();   // no frame: the timer and the view pointers
    ASSERT_TRUE(!EditorTest::timerRunning(*ed) && !EditorTest::bar(*ed, 0) && !EditorTest::clip(*ed, 0) && !EditorTest::scope(*ed));
    g_ctl->setParamNormalized(kDispInL, 0.99);
    g_ctl->setParamNormalized(kDispClipIn, (i & 1) ? 0.0 : 1.0);
    EditorTest::tick(*ed);
    EditorTest::tick(*ed);
    ASSERT_TRUE(bar->level() == level && clip->isLit() == lit && scope->history().size() == points);
    ASSERT_TRUE(bar->getNbReference() == 1 && clip->getNbReference() == 1 && scope->getNbReference() == 1);
    bar->forget();
    clip->forget();
    scope->forget();
    ASSERT_TRUE(view->release() == 0);
  }
  resetDisplay(g_ctl);
}


// ---- Wear, paper tapes, screws and preferences (Task 10) -----------------------------------------------------------

using FairyTapes::Ui::WearLevel;

const Rect kPanelRect{0.f, 0.f, static_cast<float>(kEditorWidth), static_cast<float>(kEditorHeight)};

// Index of `v` among the children of `root` (-1 when it is not one).
int childIndex(VSTGUI::CViewContainer* root, const VSTGUI::CView* v) {
  for (uint32_t i = 0; i < root->getNbViews(); ++i)
    if (root->getView(i) == v) return static_cast<int>(i);
  return -1;
}
int countTapeChildren(VSTGUI::CViewContainer* root) {
  int n = 0;
  for (uint32_t i = 0; i < root->getNbViews(); ++i) n += dynamic_cast<TapeView*>(root->getView(i)) ? 1 : 0;
  return n;
}
// The decor back to blank tapes and unturned screws (the seed is kept).
void clearDecor() { g_ctl->editDecor(Decor{}); }

// Light (the default) shows marks and 1-2 tapes; Off: no wear mark and no tape view (the four screws stay).
void test_wear_off_has_no_marks_and_no_tapes() {
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  ASSERT_TRUE(ed.wearLevel() == WearLevel::Light);
  auto* wear = EditorTest::wear(ed);
  ASSERT_TRUE(wear != nullptr && root->isChild(wear));
  ASSERT_TRUE(!wear->marks().empty());
  const std::size_t light = layoutFromSeed(ed.wearSeed(), WearLevel::Light, kPanelRect).tapes.size();
  ASSERT_TRUE(light >= 1 && EditorTest::tapes(ed).size() == light && countTapeChildren(root) == static_cast<int>(light));
  ed.setWearLevel(WearLevel::Off);
  ASSERT_TRUE(EditorTest::wear(ed) == wear && wear->marks().empty());
  ASSERT_TRUE(EditorTest::tapes(ed).empty() && countTapeChildren(root) == 0);
  for (int i = 0; i < 4; ++i) ASSERT_TRUE(EditorTest::screw(ed, i) != nullptr && root->isChild(EditorTest::screw(ed, i)));
  EditorTest::destroy(ed, root);
}

// Pixels of `v` drawn alone that differ from `ref` inside the view's rectangle.
int changedPixels(VSTGUI::CView* v, const Pixels& ref) {
  auto bmp = drawOffscreen(v);
  const Pixels now = pixelsOf(bmp);
  const VSTGUI::CRect r = v->getViewSize();
  int n = 0;
  for (int y = static_cast<int>(r.top); y < static_cast<int>(r.bottom); ++y)
    for (int x = static_cast<int>(r.left); x < static_cast<int>(r.right); ++x) {
      const VSTGUI::CColor a = now.at(x, y), b = ref.at(x, y);
      n += (a.red != b.red || a.green != b.green || a.blue != b.blue) ? 1 : 0;
    }
  return n;
}

// Every knob and button gets its own wear (caps and faces, DESIGN_SYSTEM "Materiale e texture"), as in Pillow Talk: from
// the instance seed, at the panel's level, on every kind of control the editor uses (RackKnob, RackToggle, RackLitChoice,
// RackCycle); none at Off; another seed (re-roll, state recall) gives other marks.
void test_controls_wear_follows_level_and_seed() {
  setResourcePath(false);
  clearDecor();
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  const ParamID ids[] = {kInput, kTone, kBypass, kRiderIn, kMode, kCompRatio};   // knob x2, toggle x2, lit choice, cycle
  std::vector<VSTGUI::CView*> views;
  for (ParamID id : ids) views.push_back(EditorTest::control(ed, id));
  for (VSTGUI::CView* v : views) ASSERT_TRUE(v != nullptr);
  ASSERT_TRUE(dynamic_cast<FairyTapes::Ui::RackLitChoice*>(views[4]) && dynamic_cast<FairyTapes::Ui::RackCycle*>(views[5]));
  ASSERT_TRUE(ed.wearLevel() == WearLevel::Light);
  std::vector<VSTGUI::SharedPointer<VSTGUI::CBitmap>> atOpen;   // as built: the default Light wear is already there
  for (VSTGUI::CView* v : views) atOpen.push_back(drawOffscreen(v));
  ed.setWearLevel(WearLevel::Off);
  std::vector<VSTGUI::SharedPointer<VSTGUI::CBitmap>> clean;
  for (std::size_t k = 0; k < views.size(); ++k) {
    ASSERT_TRUE(changedPixels(views[k], pixelsOf(atOpen[k])) > 0);
    clean.push_back(drawOffscreen(views[k]));
  }
  ed.setWearLevel(WearLevel::Heavy);
  std::vector<VSTGUI::SharedPointer<VSTGUI::CBitmap>> heavy;
  for (std::size_t k = 0; k < views.size(); ++k) {
    const int changed = changedPixels(views[k], pixelsOf(clean[k]));
    if (changed == 0) std::fprintf(stderr, "  no wear on control %u\n", static_cast<unsigned>(ids[k]));
    ASSERT_TRUE(changed > 0);
    heavy.push_back(drawOffscreen(views[k]));
  }
  // Re-roll: another seed, other marks on the controls too.
  const uint32_t seed = ed.wearSeed();
  ed.reroll();
  ASSERT_TRUE(ed.wearSeed() != seed);
  ASSERT_TRUE(changedPixels(views[0], pixelsOf(heavy[0])) > 0);
  ed.setWearLevel(WearLevel::Off);
  for (std::size_t k = 0; k < views.size(); ++k) ASSERT_TRUE(changedPixels(views[k], pixelsOf(clean[k])) == 0);
  ed.setWearLevel(WearLevel::Light);
  EditorTest::destroy(ed, root);
  Decor d = g_ctl->decor();
  d.seed = 0x51u;   // the fixed seed of the other tests
  g_ctl->editDecor(d);
  clearDecor();
}

// Wear Light -> Heavy -> Light: the same views (panel, wear, controls, screws), new marks and tapes for the level, tapes
// drawn in the 4 px box of the decor model, every decor layer between the silkscreen and the controls.
void test_wear_level_change_redraws_without_rebuild() {
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  auto* wear = EditorTest::wear(ed);
  ASSERT_TRUE(wear != nullptr);
  std::vector<VSTGUI::CView*> before;
  for (Steinberg::Vst::ParamID id = 0; id < kNumParams; ++id) before.push_back(EditorTest::control(ed, static_cast<ParamID>(id)));
  for (int i = 0; i < 4; ++i) before.push_back(EditorTest::screw(ed, i));
  before.push_back(EditorTest::panel(ed));
  const uint32_t seed = ed.wearSeed();
  for (WearLevel level : {WearLevel::Heavy, WearLevel::Light, WearLevel::Heavy}) {
    ed.setWearLevel(level);
      ASSERT_TRUE(ed.wearLevel() == level && EditorTest::wear(ed) == wear);
    ASSERT_TRUE(wear->marks().size() == FairyTapes::Ui::generateWear(seed, level, kEditorWidth, kEditorHeight).size());
    std::vector<VSTGUI::CView*> now;
    for (Steinberg::Vst::ParamID id = 0; id < kNumParams; ++id) now.push_back(EditorTest::control(ed, static_cast<ParamID>(id)));
    for (int i = 0; i < 4; ++i) now.push_back(EditorTest::screw(ed, i));
    now.push_back(EditorTest::panel(ed));
    ASSERT_TRUE(now == before);
    const WearLayout layout = layoutFromSeed(seed, level, kPanelRect);
    const auto& tapes = EditorTest::tapes(ed);
    ASSERT_TRUE(tapes.size() == layout.tapes.size() && countTapeChildren(root) == static_cast<int>(tapes.size()));
    for (std::size_t k = 0; k < tapes.size(); ++k) {
      const TapePlacement& p = layout.tapes[k];
      const auto b = FairyTapes::Ui::tapeBounds(p.cx, p.cy, p.w, p.h, p.rotDeg, FairyTapes::Ui::kTapeRaggedX + 1);
      const VSTGUI::CRect v = tapes[k]->getViewSize();
      ASSERT_TRUE(tapes[k]->slot() == p.slot);
      ASSERT_TRUE(std::fabs(v.left - b.left) < 1e-6 && std::fabs(v.right - b.right) < 1e-6 &&
                  std::fabs(v.top - b.top) < 1e-6 && std::fabs(v.bottom - b.bottom) < 1e-6);
    }
    // Layers: silkscreen and read-outs < wear < tapes < screws < SCOPE and controls.
    const int iWear = childIndex(root, wear);
    ASSERT_TRUE(childIndex(root, EditorTest::readouts(ed)) < iWear);
    int lastTape = iWear;
    for (TapeView* t : tapes) {
      ASSERT_TRUE(childIndex(root, t) > iWear);
      lastTape = std::max(lastTape, childIndex(root, t));
    }
    int firstControl = 1 << 30;
    for (Steinberg::Vst::ParamID id = 0; id < kNumParams; ++id) firstControl = std::min(firstControl, childIndex(root, EditorTest::control(ed, static_cast<ParamID>(id))));
    for (int i = 0; i < 4; ++i) {
      const int s = childIndex(root, EditorTest::screw(ed, i));
      ASSERT_TRUE(s > lastTape && s < childIndex(root, EditorTest::scope(ed)) && s < firstControl);
      ASSERT_TRUE(s < childIndex(root, EditorTest::lamp(ed)));   // the BREATH lamp is an LED: over the decor
    }
  }
  ed.setWearLevel(WearLevel::Light);
  EditorTest::destroy(ed, root);
}

// A click on a tape opens a field that stops at 14 characters; of 40 typed characters (some not ASCII) the first 14 are
// kept and stored as printable ASCII through one editDecor; Escape stores nothing.
void test_tape_text_edit_goes_to_decor() {
  clearDecor();
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  ed.setWearLevel(WearLevel::Heavy);
  ASSERT_TRUE(!EditorTest::tapes(ed).empty());
  TapeView* tape = EditorTest::tapes(ed)[0];
  const int slot = tape->slot();
  VSTGUI::CPoint at = tape->tapeRect().getCenter();
  const uint32_t rev0 = g_ctl->decorRevision();
  ASSERT_TRUE(tape->onMouseDown(at, VSTGUI::CButtonState(VSTGUI::kLButton)) == VSTGUI::kMouseEventHandled);
  VSTGUI::CTextEdit* field = EditorTest::tapeEdit(ed);
  ASSERT_TRUE(field != nullptr && root->isChild(field));
  const std::string typed = "  Lead vox \xC3\xA9 take 3 - keep it, sure!!!!";   // 40 bytes, two of them not ASCII
  ASSERT_TRUE(typed.size() == 40);
  // the field stops at 14 characters (code points) while typing
  auto* limited = dynamic_cast<FairyTapes::Ui::LimitedTextEdit*>(field);
  ASSERT_TRUE(limited != nullptr && limited->maxChars() == FairyTapes::Ui::kTapeTextMaxChars);
  field->setText(typed.c_str());
  const std::string kept = FairyTapes::Ui::utf8Prefix(typed, FairyTapes::Ui::kTapeTextMaxChars);
  ASSERT_TRUE(field->getText() == kept.c_str() && FairyTapes::Ui::utf8Length(kept) == 14);
  ed.valueChanged(field);   // Enter
  EditorTest::closeTapeEdit(ed, true);
  ASSERT_TRUE(EditorTest::tapeEdit(ed) == nullptr && !root->isChild(field));
  ASSERT_TRUE(g_ctl->decorRevision() == rev0 + 1);   // one editDecor
  const std::string stored = tapeTextFor(g_ctl->decor(), slot);
  ASSERT_TRUE(stored == sanitizeTapeText(kept) && !stored.empty() && stored.size() <= 14);
  for (char c : stored) ASSERT_TRUE(c >= 0x20 && c <= 0x7E);
  ASSERT_TRUE(tape->text() == stored);
  // Escape: nothing stored
  ASSERT_TRUE(tape->onMouseDown(at, VSTGUI::CButtonState(VSTGUI::kLButton)) == VSTGUI::kMouseEventHandled);
  field = EditorTest::tapeEdit(ed);
  ASSERT_TRUE(field != nullptr && field->getText() == stored.c_str());
  field->setText("other");
  VSTGUI::KeyboardEvent esc;
  esc.type = VSTGUI::EventType::KeyDown;
  esc.virt = VSTGUI::VirtualKey::Escape;
  field->onKeyboardEvent(esc);
  ed.valueChanged(field);
  EditorTest::closeTapeEdit(ed, false);
  ASSERT_TRUE(g_ctl->decorRevision() == rev0 + 1 && tapeTextFor(g_ctl->decor(), slot) == stored && tape->text() == stored);
  EditorTest::destroy(ed, root);
  clearDecor();
}

// A drag of a screw: no decor edit while it moves, exactly one at the end with the user's rotation; the timer keeps the
// shown angle.
void test_screw_drag_stores_angle_once() {
  clearDecor();
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  for (int i = 0; i < 4; ++i) ASSERT_TRUE(EditorTest::screw(ed, i) != nullptr);
  int index = -1;
  for (int i = 0; i < 4 && index < 0; ++i)
    if (!EditorTest::screw(ed, i)->spec().missing) index = i;
  ASSERT_TRUE(index >= 0);
  FairyTapes::Ui::ScrewView* screw = EditorTest::screw(ed, index);
  const double initial = screw->spec().initialAngle;
  ASSERT_TRUE(std::fabs(screw->angle() - FairyTapes::Ui::normalizeScrewAngle(initial)) < 1e-6);
  const uint32_t rev0 = g_ctl->decorRevision();
  VSTGUI::CPoint p(screw->spec().x, screw->spec().y);
  ASSERT_TRUE(screw->onMouseDown(p, VSTGUI::CButtonState(VSTGUI::kLButton)) == VSTGUI::kMouseEventHandled);
  for (int k = 1; k <= 4; ++k) {
    VSTGUI::CPoint q(screw->spec().x + 8 * k, screw->spec().y - 4 * k);
    screw->onMouseMoved(q, VSTGUI::CButtonState(VSTGUI::kLButton));
    ASSERT_TRUE(g_ctl->decorRevision() == rev0);
  }
  VSTGUI::CPoint end(screw->spec().x + 32, screw->spec().y - 16);
  screw->onMouseUp(end, VSTGUI::CButtonState(VSTGUI::kLButton));
  ASSERT_TRUE(g_ctl->decorRevision() == rev0 + 1);
  const double shown = screw->angle();
  ASSERT_TRUE(std::fabs(shown - FairyTapes::Ui::normalizeScrewAngle(initial)) > 1.0);   // it turned
  const float stored = g_ctl->decor().screwAngles[index];
  ASSERT_TRUE(std::fabs(stored - userScrewAngle(shown, initial)) < 1e-4 && stored != 0.f);
  for (int i = 0; i < 4; ++i)
    if (i != index) ASSERT_TRUE(g_ctl->decor().screwAngles[i] == 0.f);
  EditorTest::tick(ed);
  ASSERT_TRUE(std::fabs(screw->angle() - shown) < 1e-4 && g_ctl->decorRevision() == rev0 + 1);
  EditorTest::destroy(ed, root);
  clearDecor();
}

// RE-ROLL: a new non-zero seed in the decor, rotations back to 0, tapes blank; wear, tapes and screws follow the new seed.
void test_reroll_changes_seed_and_clears_decor() {
  Decor d = g_ctl->decor();
  d.screwAngles[0] = 45.f;
  d.screwAngles[3] = 90.f;
  d.tapeTexts.assign(kNumTapeSlots, "WRITTEN");
  g_ctl->editDecor(d);
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  ed.setWearLevel(WearLevel::Heavy);
  const uint32_t seed0 = ed.wearSeed();
  ASSERT_TRUE(seed0 != 0 && seed0 == g_ctl->decor().seed);
  ASSERT_TRUE(!EditorTest::tapes(ed).empty() && EditorTest::tapes(ed)[0]->text() == "WRITTEN");
  ed.reroll();
  const Decor r = g_ctl->decor();
  ASSERT_TRUE(r.seed != 0 && r.seed != seed0 && ed.wearSeed() == r.seed);
  for (float a : r.screwAngles) ASSERT_TRUE(a == 0.f);
  for (const std::string& t : r.tapeTexts) ASSERT_TRUE(t.empty());
  const auto& tapes = EditorTest::tapes(ed);
  const WearLayout layout = layoutFromSeed(r.seed, WearLevel::Heavy, kPanelRect);
  ASSERT_TRUE(tapes.size() == layout.tapes.size());
  for (std::size_t k = 0; k < tapes.size(); ++k) ASSERT_TRUE(tapes[k]->text().empty() && tapes[k]->slot() == layout.tapes[k].slot);
  const auto specs = screwSpecs(r.seed);
  for (int i = 0; i < 4; ++i) {
    const auto* s = EditorTest::screw(ed, i);
    ASSERT_TRUE(s != nullptr);
    ASSERT_TRUE(s->spec().cross == specs[static_cast<std::size_t>(i)].cross && s->spec().missing == specs[static_cast<std::size_t>(i)].missing &&
                s->spec().initialAngle == specs[static_cast<std::size_t>(i)].initialAngle);
    ASSERT_TRUE(std::fabs(s->angle() - FairyTapes::Ui::normalizeScrewAngle(specs[static_cast<std::size_t>(i)].initialAngle)) < 1e-6);
  }
  ASSERT_TRUE(EditorTest::wear(ed) && EditorTest::wear(ed)->marks().size() ==
              FairyTapes::Ui::generateWear(r.seed, WearLevel::Heavy, kEditorWidth, kEditorHeight).size());
  ed.setWearLevel(WearLevel::Light);
  EditorTest::destroy(ed, root);
}

// The timer applies a decor changed elsewhere (state recall, undo) on its next run, and only then; with the same
// revision nothing is rebuilt.
void test_decor_change_applied_on_tick() {
  clearDecor();
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  ed.setWearLevel(WearLevel::Heavy);
  const std::vector<TapeView*> tapes = EditorTest::tapes(ed);
  ASSERT_TRUE(!tapes.empty());
  EditorTest::tick(ed);
  ASSERT_TRUE(EditorTest::tapes(ed) == tapes);
  Decor d = g_ctl->decor();
  d = withTapeText(d, tapes[0]->slot(), "FROM HOST");
  d.screwAngles[1] = 30.f;
  g_ctl->editDecor(d);
  ASSERT_TRUE(tapes[0]->text().empty());   // not before the timer
  EditorTest::tick(ed);
  ASSERT_TRUE(EditorTest::tapes(ed) == tapes && tapes[0]->text() == "FROM HOST");   // same seed: texts only
  const auto* s = EditorTest::screw(ed, 1);
  ASSERT_TRUE(s != nullptr && std::fabs(s->angle() - shownScrewAngle(s->spec().initialAngle, 30.f)) < 1e-4);
  ed.setWearLevel(WearLevel::Light);
  EditorTest::destroy(ed, root);
  clearDecor();
}

// Preferences: a valid Common.prefs is applied (Heavy, Rock Salt, plain values); a missing file or a corrupt one gives the
// defaults (Light, Zeyada, values in the tape font) and the editor still has all its views.
void test_prefs_missing_file_opens_with_defaults() {
  namespace fs = std::filesystem;
  const fs::path missing = g_prefsHome / "nowhere" / "FairyTapes" / "Common.prefs";   // no such folder
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  auto isDefault = [&]() {
    return ed.wearLevel() == WearLevel::Light && ed.tapeFont() == TapeFont::Zeyada && ed.valuesHandwritten() &&
           EditorTest::valuesFont(ed) == FairyTapes::Ui::TapeFontId::Zeyada &&
           EditorTest::tapes(ed).size() == layoutFromSeed(ed.wearSeed(), WearLevel::Light, kPanelRect).tapes.size();
  };
  auto applyCustom = [&]() {
    writeCommon("wear=Heavy\ntapeFont=RockSalt\nvaluesFont=Standard\n");
    EditorTest::reloadAppearanceOnOpen(ed);
    return ed.wearLevel() == WearLevel::Heavy && ed.tapeFont() == TapeFont::RockSalt && !ed.valuesHandwritten() &&
           EditorTest::valuesFont(ed) == FairyTapes::Ui::TapeFontId::RockSalt &&
           EditorTest::wear(ed) && EditorTest::wear(ed)->marks().size() ==
               FairyTapes::Ui::generateWear(ed.wearSeed(), WearLevel::Heavy, kEditorWidth, kEditorHeight).size();
  };
  ASSERT_TRUE(applyCustom());
  FairyTapes::Ui::setCommonPrefsPathOverride(missing);
  EditorTest::reloadAppearanceOnOpen(ed);
  FairyTapes::Ui::setCommonPrefsPathOverride({});
  ASSERT_TRUE(isDefault());
  ASSERT_TRUE(applyCustom());
  {
    std::ofstream out(commonFile(), std::ios::binary | std::ios::trunc);
    const char junk[] = {'\x00', '\xff', '\x13', 'w', 'e', 'a', 'r', '\x00', '=', '\x7f', '\xfe'};
    out.write(junk, sizeof junk);
  }
  FairyTapes::Ui::invalidateCommonPrefsCache();
  EditorTest::reloadAppearanceOnOpen(ed);
  ASSERT_TRUE(isDefault());
  for (Steinberg::Vst::ParamID id = 0; id < kNumParams; ++id) ASSERT_TRUE(EditorTest::control(ed, static_cast<ParamID>(id)) != nullptr);
  EditorTest::destroy(ed, root);
  resetCommon();
}

// No grain asset: the editor with its wear, tapes and screws draws without crashing and, with Wear Off, the panel is
// plain (a blank row of the margin is one colour).
void test_missing_grain_asset_draws_plain_panel() {
  setResourcePath(false);
  Editor ed(g_ctl);
  auto root = EditorTest::build(ed);
  ed.setWearLevel(WearLevel::Heavy);
  ASSERT_TRUE(drawOffscreen(root) != nullptr);
  ed.setWearLevel(WearLevel::Off);
  auto bmp = drawOffscreen(root);
  ASSERT_TRUE(bmp != nullptr);
  const Pixels px = pixelsOf(bmp);
  int lo = 255, hi = 0;
  for (int x = 6; x <= 20; ++x)
    for (int y = 280; y <= 320; y += 10) {
      lo = std::min<int>(lo, px.at(x, y).red);
      hi = std::max<int>(hi, px.at(x, y).red);
    }
  ASSERT_TRUE(hi - lo <= 2 && brightness(px.at(10, 300)) >= 0x08);
  ed.setWearLevel(WearLevel::Light);
  EditorTest::destroy(ed, root);
}


// ---- Back of the panel (Task 11) ------------------------------------------------------------------------------------
VSTGUI::CRect boxRect(const FairyTapes::Ui::BackBox& b) { return VSTGUI::CRect(b.x, b.y, b.x + b.w, b.y + b.h); }

// The child of `c` of type T whose rectangle is `r` (nullptr when there is none).
template <class T>
T* childAt(VSTGUI::CViewContainer* c, const VSTGUI::CRect& r) {
  T* found = nullptr;
  c->forEachChild([&](VSTGUI::CView* v) {
    if (auto* t = dynamic_cast<T*>(v); t && !found && v->getViewSize() == r) found = t;
  });
  return found;
}

bool leftClick(VSTGUI::CView* v, VSTGUI::CPoint p) {
  return v && v->onMouseDown(p, VSTGUI::CButtonState(VSTGUI::kLButton)) == VSTGUI::kMouseEventHandled;
}

// The widget of SETTINGS item `key` on the back (nullptr when there is none).
template <class T>
T* settingWidget(FairyTapes::Ui::BackView* back, int key) {
  const auto& items = back->content().items;
  const int i = FairyTapes::Ui::findItem(back->content(), key);
  if (i < 0) return nullptr;
  const auto box = FairyTapes::Ui::itemControlBox(items[static_cast<std::size_t>(i)],
                                                  FairyTapes::Ui::itemRow(items, static_cast<std::size_t>(i)), back->layout());
  return childAt<T>(back, boxRect(box));
}

// A click on option `index` of a SETTINGS choice row.
bool chooseOption(FairyTapes::Ui::BackView* back, int key, int index) {
  auto* row = settingWidget<FairyTapes::Ui::SegmentRow>(back, key);
  if (!row) return false;
  const VSTGUI::CRect r = row->getViewSize();
  const int n = static_cast<int>(back->content().items[static_cast<std::size_t>(FairyTapes::Ui::findItem(back->content(), key))].options.size());
  return leftClick(row, VSTGUI::CPoint(r.left + r.getWidth() * (index + 0.5) / n, r.getCenter().y));
}

// A folder for one test inside this run's own scratch folder (made by mkdtemp in main, removed at the end).
std::filesystem::path scratchPrefsDir(const char* name) { return g_prefsHome / name; }

// "BACK ->" in the header turns the panel (the timer runs the turn, about 0.8 s); a text field open on a tape is
// confirmed first; "<- BACK" turns it again.
void test_flip_roundtrip_and_text_edit_confirmed_first() {
  clearDecor();
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  ed.setWearLevel(WearLevel::Heavy);
  VSTGUI::CViewContainer* front = EditorTest::front(ed);
  FairyTapes::Ui::BackView* back = EditorTest::back(ed);
  ASSERT_TRUE(front != nullptr && back != nullptr && root->isChild(front) && root->isChild(back));
  ASSERT_TRUE(front->isVisible() && !back->isVisible());
  ASSERT_TRUE(EditorTest::panel(ed) != nullptr && front->isChild(EditorTest::panel(ed)));   // the front views are in the front side
  ASSERT_TRUE(back->getViewSize() == VSTGUI::CRect(0, 0, Editor::kWidth, Editor::kHeight));
  FairyTapes::Ui::TextLink* link = EditorTest::backLink(ed);
  ASSERT_TRUE(link != nullptr && front->isChild(link) && link->getViewSize() == boxRect(FairyTapes::Ui::frontBackLinkBox()));
  // a tape field left open with a text typed in
  ASSERT_TRUE(!EditorTest::tapes(ed).empty());
  TapeView* tape = EditorTest::tapes(ed)[0];
  const int slot = tape->slot();
  const uint32_t rev0 = g_ctl->decorRevision();
  ASSERT_TRUE(leftClick(tape, tape->tapeRect().getCenter()));
  VSTGUI::CTextEdit* field = EditorTest::tapeEdit(ed);
  ASSERT_TRUE(field != nullptr);
  field->setText("TAKE 2");
  ASSERT_TRUE(leftClick(link, link->getViewSize().getCenter()));
  ASSERT_TRUE(EditorTest::tapeEdit(ed) == nullptr && !front->isChild(field) && !root->isChild(field));
  ASSERT_TRUE(g_ctl->decorRevision() == rev0 + 1 && tapeTextFor(g_ctl->decor(), slot) == "TAKE 2" && tape->text() == "TAKE 2");
  // the turn runs on the timer and ends with the back shown
  ASSERT_TRUE(EditorTest::flip(ed).running() && EditorTest::flip(ed).showingBack());
  ASSERT_TRUE(!front->isVisible() && !back->isVisible());
  EditorTest::tick(ed);
  ASSERT_TRUE(EditorTest::flip(ed).running());   // not over after one timer run
  std::this_thread::sleep_for(std::chrono::milliseconds(900));
  EditorTest::tick(ed);
  ASSERT_TRUE(!EditorTest::flip(ed).running() && back->isVisible() && !front->isVisible());
  // "<- BACK" at the top right of the back
  auto* home = childAt<FairyTapes::Ui::TextLink>(back, boxRect(FairyTapes::Ui::backLinkBox()));
  ASSERT_TRUE(home != nullptr && leftClick(home, home->getViewSize().getCenter()));
  ASSERT_TRUE(EditorTest::flip(ed).running() && !EditorTest::flip(ed).showingBack());
  EditorTest::flip(ed).finish();
  ASSERT_TRUE(front->isVisible() && !back->isVisible());
  ASSERT_TRUE(g_ctl->decorRevision() == rev0 + 1);   // nothing else written
  ed.setWearLevel(WearLevel::Light);
  EditorTest::destroy(ed, root);
  clearDecor();
}

// WEAR on the back: the front changes at once (marks and tapes for the level, no rebuild), the choice is saved in the
// common preferences without touching the other fields (or DeepThroat.prefs), and the back shows it.
void test_settings_apply_wear_at_once() {
  writeCommon("tapeFont=HomemadeApple\nnotes=Hide\n");
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  FairyTapes::Ui::BackView* back = EditorTest::back(ed);
  ASSERT_TRUE(back != nullptr && back->tab() == kTabSettings);
  ASSERT_TRUE(back->selected(kSetWear) == 1 && back->selected(kSetTapeFont) == 2 && back->selected(kSetValuesFont) == 1);
  auto* wear = EditorTest::wear(ed);
  const uint32_t seed = ed.wearSeed();
  for (int level : {2, 0, 1}) {
    ASSERT_TRUE(chooseOption(back, kSetWear, level));
    const auto w = static_cast<WearLevel>(level);
    ASSERT_TRUE(ed.wearLevel() == w && EditorTest::wear(ed) == wear);
    ASSERT_TRUE(wear->marks().size() == FairyTapes::Ui::generateWear(seed, w, kEditorWidth, kEditorHeight).size());
    ASSERT_TRUE(EditorTest::tapes(ed).size() == layoutFromSeed(seed, w, kPanelRect).tapes.size());
    ASSERT_TRUE(back->selected(kSetWear) == level);
    const FairyTapes::Ui::CommonPrefs saved = FairyTapes::Ui::loadCommonPrefs(commonFile());
    ASSERT_TRUE(saved.wear == w && saved.tapeFont == TapeFont::HomemadeApple && saved.handwrittenValues && !saved.notesShown);
  }
  ASSERT_TRUE(ed.wearSeed() == seed);   // the seed belongs to the instance: not touched by WEAR
  EditorTest::destroy(ed, root);
  resetCommon();
}

// TAPE FONT, VALUES FONT and RE-ROLL on the back: applied at once, the fonts saved in the common preferences, RE-ROLL a new
// seed for the instance.
void test_settings_fonts_and_reroll_apply() {
  Editor ed(g_ctl);   // no file yet: the defaults
  auto root = EditorTest::buildSides(ed);
  FairyTapes::Ui::BackView* back = EditorTest::back(ed);
  ASSERT_TRUE(back != nullptr);
  auto saved = []() { return FairyTapes::Ui::loadCommonPrefs(commonFile()); };
  auto* stepper = settingWidget<FairyTapes::Ui::OptionStepper>(back, kSetTapeFont);
  ASSERT_TRUE(stepper != nullptr);
  const VSTGUI::CRect r = stepper->getViewSize();
  ASSERT_TRUE(leftClick(stepper, VSTGUI::CPoint(r.right - 4, r.getCenter().y)));   // ">"
  ASSERT_TRUE(ed.tapeFont() == TapeFont::RockSalt && EditorTest::valuesFont(ed) == FairyTapes::Ui::TapeFontId::RockSalt);
  ASSERT_TRUE(saved().tapeFont == TapeFont::RockSalt && back->selected(kSetTapeFont) == 1);
  ASSERT_TRUE(leftClick(stepper, VSTGUI::CPoint(r.left + 4, r.getCenter().y)));    // "<"
  ASSERT_TRUE(leftClick(stepper, VSTGUI::CPoint(r.left + 4, r.getCenter().y)));    // "<" wraps around
  ASSERT_TRUE(ed.tapeFont() == TapeFont::HomemadeApple && saved().tapeFont == TapeFont::HomemadeApple);
  ASSERT_TRUE(chooseOption(back, kSetValuesFont, 0));
  ASSERT_TRUE(!ed.valuesHandwritten() && !saved().handwrittenValues && saved().tapeFont == TapeFont::HomemadeApple);
  ASSERT_TRUE(chooseOption(back, kSetValuesFont, 1));
  ASSERT_TRUE(ed.valuesHandwritten() && saved().handwrittenValues);
  const uint32_t seed0 = ed.wearSeed();
  auto* reroll = settingWidget<FairyTapes::Ui::PushButton>(back, kSetLook);
  ASSERT_TRUE(reroll != nullptr && leftClick(reroll, reroll->getViewSize().getCenter()));
  ASSERT_TRUE(ed.wearSeed() != seed0 && ed.wearSeed() == g_ctl->decor().seed);
  ASSERT_TRUE(saved().tapeFont == TapeFont::HomemadeApple);   // RE-ROLL is not a preference
  EditorTest::destroy(ed, root);
  ed.setTapeFont(TapeFont::Zeyada);
  resetCommon();
}

// The preferences folder cannot be written (a file where a folder should be): the editor goes on, the choice applies
// for the session and the back shows it.
void test_settings_failed_write_is_ignored() {
  namespace fs = std::filesystem;
  const fs::path dir = scratchPrefsDir("dt_settings_ro");
  const RemoveOnExit cleanup(dir);
  fs::create_directories(dir);
  { std::ofstream(dir / "blocker") << "x"; }
  const fs::path file = dir / "blocker" / "FairyTapes" / "Common.prefs";
  const CommonPathOverride unwritable(file);
  ASSERT_TRUE(!FairyTapes::Ui::updateCommonPrefs(file, [](FairyTapes::Ui::CommonPrefs&) {}));   // the write really fails
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  FairyTapes::Ui::BackView* back = EditorTest::back(ed);
  ASSERT_TRUE(back != nullptr && ed.wearLevel() == WearLevel::Light);
  ASSERT_TRUE(chooseOption(back, kSetWear, 2));
  ASSERT_TRUE(ed.wearLevel() == WearLevel::Heavy && back->selected(kSetWear) == 2 && EditorTest::common(ed).wear == WearLevel::Heavy);
  ASSERT_TRUE(EditorTest::wear(ed)->marks().size() ==
              FairyTapes::Ui::generateWear(ed.wearSeed(), WearLevel::Heavy, kEditorWidth, kEditorHeight).size());
  ASSERT_TRUE(chooseOption(back, kSetValuesFont, 0));
  ASSERT_TRUE(!ed.valuesHandwritten() && ed.wearLevel() == WearLevel::Heavy);   // the earlier choice stays
  ASSERT_TRUE(!fs::exists(file) && fs::is_regular_file(dir / "blocker"));
  EditorTest::tick(ed);
  ASSERT_TRUE(ed.wearLevel() == WearLevel::Heavy && !ed.valuesHandwritten());
  EditorTest::destroy(ed, root);
  ed.setWearLevel(WearLevel::Light);
  ed.setValuesFont(true);
}

// The tab links, left to right: SETTINGS, MODES, ROUTING, CREDITS; a click shows the tab (its name is the big title)
// and the editor remembers it while it lives; the SETTINGS widgets show only on SETTINGS.
void test_tab_links_order() {
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  FairyTapes::Ui::BackView* back = EditorTest::back(ed);
  ASSERT_TRUE(back != nullptr);
  const auto& c = back->content();
  ASSERT_TRUE(c.headerLine == "DEEP THROAT  \xC2\xB7  VOCAL CHANNEL STRIP VST3");
  const char* labels[] = {"SETTINGS", "MODES", "ROUTING", "CREDITS"};
  const FairyTapes::Ui::BackTabKind kinds[] = {FairyTapes::Ui::BackTabKind::Settings, FairyTapes::Ui::BackTabKind::Custom,
                                               FairyTapes::Ui::BackTabKind::Routing, FairyTapes::Ui::BackTabKind::Credits};
  ASSERT_TRUE(c.tabs.size() == 4);
  double lastX = -1;
  auto* wearRow = settingWidget<FairyTapes::Ui::SegmentRow>(back, kSetWear);
  ASSERT_TRUE(wearRow != nullptr);
  for (int i = 0; i < 4; ++i) {
    ASSERT_TRUE(c.tabs[static_cast<std::size_t>(i)].label == labels[i] && c.tabs[static_cast<std::size_t>(i)].kind == kinds[i]);
    const auto box = FairyTapes::Ui::tabLinkBox(i, 4);
    ASSERT_TRUE(box.x > lastX);
    lastX = box.x;
    auto* link = childAt<FairyTapes::Ui::TextLink>(back, boxRect(box));
    ASSERT_TRUE(link != nullptr && leftClick(link, link->getViewSize().getCenter()));
    ASSERT_TRUE(back->tab() == i && link->active() && wearRow->isVisible() == (i == kTabSettings));
  }
  EditorTest::destroy(ed, root);
  root = EditorTest::buildSides(ed);   // the same editor opened again: the last tab
  ASSERT_TRUE(EditorTest::back(ed) != nullptr && EditorTest::back(ed)->tab() == kTabCredits);
  EditorTest::destroy(ed, root);
}

// Yellow text pixels (the MODES active column, #f2c21b) in the band of column `j` of the table (heads and rows).
int modesYellowPixels(const VSTGUI::CBitmap* bmp, int j) {
  const Pixels p = pixelsOf(const_cast<VSTGUI::CBitmap*>(bmp));
  const int cx = static_cast<int>(ModesTab::kColumnX[j]);
  int n = 0;
  for (int y = 180; y < 492; ++y)
    for (int x = cx - 70; x <= cx + 70; ++x) {
      const VSTGUI::CColor c = p.at(x, y);
      n += c.red > 190 && c.green > 140 && c.green < 215 && c.blue < 90 && c.red - c.blue > 120 ? 1 : 0;
    }
  return n;
}

// The MODES tab draws the table with the column of the current Mode in yellow, and follows the parameter while the
// back is open; ROUTING and CREDITS come filled (backContent).
void test_modes_tab_follows_mode() {
  Editor ed(g_ctl);
  ed.setWearLevel(WearLevel::Off);
  auto root = EditorTest::buildSides(ed);
  FairyTapes::Ui::BackView* back = EditorTest::back(ed);
  ASSERT_TRUE(back != nullptr);
  ASSERT_TRUE(back->content().credits.entries.size() == 5 && !back->content().routing.flow.empty());
  back->setVisible(true);
  back->setTab(kTabModes);
  for (int i : {1, 2, 0}) {
    g_ctl->setParamNormalized(kMode, i / 2.0);
    EditorTest::tick(ed);
    auto bmp = drawOffscreen(back);
    ASSERT_TRUE(bmp != nullptr);
    int counts[3];
    for (int j = 0; j < 3; ++j) counts[j] = modesYellowPixels(bmp, j);
    // Subpixel antialiasing (Ubuntu's default) leaves a few yellowish fringes on the white columns: compare, do not expect 0.
    const bool only = counts[(i + 1) % 3] * 10 < counts[i] && counts[(i + 2) % 3] * 10 < counts[i];
    if (counts[i] < 200 || !only) std::fprintf(stderr, "  mode %d: yellow pixels %d %d %d\n", i, counts[0], counts[1], counts[2]);
    ASSERT_TRUE(counts[i] >= 200 && only);
  }
  // the other tabs have no yellow there
  back->setTab(kTabCredits);
  auto credits = drawOffscreen(back);
  ASSERT_TRUE(credits != nullptr && modesYellowPixels(credits, 0) < 100);   // fringes only, a yellow column is ~1000
  back->setVisible(false);
  EditorTest::destroy(ed, root);
}

// ---- SIZE (Task 14): the window is 1000 x 614 x the host factor x the SIZE of the preferences ---------------------------

// The plug-in's preferences file in the scratch folder.
std::filesystem::path userPrefsFile() { return g_prefsHome / "FairyTapes" / "DeepThroat.prefs"; }
void writePrefs(const std::filesystem::path& file, const std::string& text) {
  std::filesystem::create_directories(file.parent_path());
  std::ofstream(file, std::ios::binary | std::ios::trunc) << text;
}
std::string fileText(const std::filesystem::path& file) {
  std::ifstream in(file, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}
// The window size the editor reports to the host.
Steinberg::ViewRect windowOf(Editor& ed) {
  Steinberg::ViewRect r{};
  ed.getSize(&r);
  return r;
}

// The host's side of the view: records every resize request and accepts or refuses it.
class FakePlugFrame : public Steinberg::IPlugFrame {
public:
  bool accept = true;
  std::vector<Steinberg::ViewRect> requests;
  int refs = 0;
  Steinberg::tresult PLUGIN_API resizeView(Steinberg::IPlugView*, Steinberg::ViewRect* r) override {
    if (r) requests.push_back(*r);
    return accept ? Steinberg::kResultTrue : Steinberg::kResultFalse;
  }
  Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID iid, void** obj) override {
    QUERY_INTERFACE(iid, obj, Steinberg::FUnknown::iid, Steinberg::IPlugFrame)
    QUERY_INTERFACE(iid, obj, Steinberg::IPlugFrame::iid, Steinberg::IPlugFrame)
    *obj = nullptr;
    return Steinberg::kNoInterface;
  }
  Steinberg::uint32 PLUGIN_API addRef() override { return static_cast<Steinberg::uint32>(++refs); }
  Steinberg::uint32 PLUGIN_API release() override { return static_cast<Steinberg::uint32>(--refs); }
};

// SIZE 90 gives 900 x 553 (614 x 0.9 = 552.6), times a host factor of 2 gives 1800 x 1105; the size constraint answers
// only that size. A missing file gives SIZE 100.
void test_window_size_from_prefs_and_host_factor() {
  const auto file = g_prefsHome / "size90" / "DeepThroat.prefs";
  writePrefs(file, "size=90\n");
  Editor ed(g_ctl);
  EditorTest::loadAppearance(ed, file);
  ASSERT_TRUE(EditorTest::prefs(ed).size == EditorSize::S90);
  ASSERT_TRUE(windowOf(ed).getWidth() == 900 && windowOf(ed).getHeight() == 553);
  ASSERT_TRUE(ed.setContentScaleFactor(2.0f) == Steinberg::kResultTrue);
  ASSERT_TRUE(windowOf(ed).getWidth() == 1800 && windowOf(ed).getHeight() == 1105);
  Steinberg::ViewRect asked(0, 0, 1000, 614);
  ASSERT_TRUE(ed.checkSizeConstraint(&asked) == Steinberg::kResultTrue);
  ASSERT_TRUE(asked.getWidth() == 1800 && asked.getHeight() == 1105);
  EditorTest::loadAppearance(ed, g_prefsHome / "missing" / "DeepThroat.prefs");
  ASSERT_TRUE(EditorTest::prefs(ed).size == EditorSize::S100);
  ASSERT_TRUE(windowOf(ed).getWidth() == 2000 && windowOf(ed).getHeight() == 1228);
}

// The editor made through the controller reads the SIZE of the user's preferences file (here the scratch one), so the
// host's first getSize is the window it will open.
void test_created_view_reads_size() {
  writePrefs(userPrefsFile(), "size=125\n");
  Steinberg::IPlugView* view = g_ctl->createView(Steinberg::Vst::ViewType::kEditor);
  std::filesystem::remove(userPrefsFile());
  ASSERT_TRUE(view != nullptr);
  Steinberg::ViewRect r{};
  const bool ok = view->getSize(&r) == Steinberg::kResultOk;
  const int refs = static_cast<int>(view->release());
  ASSERT_TRUE(ok && r.getWidth() == 1250 && r.getHeight() == 768);   // 614 x 1.25 = 767.5, rounded
  ASSERT_TRUE(refs == 0);
}

// SIZE on the back reaches the window at once: the host is asked (IPlugFrame::resizeView) for the new size, the frame's
// zoom follows, size= is written to the plug-in's own file; the host factor multiplies; the same choice asks nothing.
void test_size_change_resizes_window() {
  namespace fs = std::filesystem;
  const fs::path dir = g_prefsHome / "dt_size_ok";
  const fs::path file = dir / "FairyTapes" / "DeepThroat.prefs";
  fs::remove_all(dir);
  FakePlugFrame host;
  {
    Editor ed(g_ctl);
    EditorTest::loadAppearance(ed, file);   // no file: 100 %
    ASSERT_TRUE(EditorTest::setPlugFrame(ed, &host) == Steinberg::kResultTrue);
    auto root = EditorTest::buildSides(ed);
    auto* frame = new VSTGUI::CFrame(VSTGUI::CRect(0, 0, 1000, 614), &ed);
    EditorTest::setFrame(ed, frame);
    FairyTapes::Ui::BackView* back = EditorTest::back(ed);
    ASSERT_TRUE(back != nullptr && back->selected(kSetSize) == 2 && windowOf(ed).getWidth() == 1000);
    ASSERT_TRUE(chooseOption(back, kSetSize, 1));   // 90 %
    ASSERT_TRUE(host.requests.size() == 1 && host.requests[0].getWidth() == 900 && host.requests[0].getHeight() == 553);
    ASSERT_TRUE(windowOf(ed).getWidth() == 900 && windowOf(ed).getHeight() == 553);
    Steinberg::ViewRect asked{};
    ASSERT_TRUE(ed.checkSizeConstraint(&asked) == Steinberg::kResultTrue && asked.getWidth() == 900 && asked.getHeight() == 553);
    ASSERT_TRUE(std::fabs(frame->getTransform().m11 - 0.9) < 1e-9 && std::fabs(frame->getWidth() - 900) < 1e-6);
    ASSERT_TRUE(EditorTest::appliedSize(ed) == EditorSize::S90 && back->selected(kSetSize) == 1);
    ASSERT_TRUE(loadPrefs(file).size == EditorSize::S90 && fileText(file).find("size=90") != std::string::npos);
    ASSERT_TRUE(ed.setContentScaleFactor(1.5f) == Steinberg::kResultTrue);   // the host factor and SIZE multiply
    ASSERT_TRUE(host.requests.size() == 2 && host.requests[1].getWidth() == 1350 && host.requests[1].getHeight() == 829);
    ASSERT_TRUE(chooseOption(back, kSetSize, 3));   // 125 %
    ASSERT_TRUE(host.requests.size() == 3 && host.requests[2].getWidth() == 1875 && host.requests[2].getHeight() == 1151);
    ASSERT_TRUE(std::fabs(frame->getTransform().m11 - 1.875) < 1e-9 && fileText(file).find("size=125") != std::string::npos);
    ASSERT_TRUE(chooseOption(back, kSetSize, 3) && host.requests.size() == 3);   // the same choice again asks nothing
    EditorTest::destroy(ed, root);
    EditorTest::setFrame(ed, nullptr);
    frame->forget();
    ASSERT_TRUE(EditorTest::setPlugFrame(ed, nullptr) == Steinberg::kResultTrue);
  }
  ASSERT_TRUE(host.refs == 0);
  std::error_code ec;
  fs::remove_all(dir, ec);
}

// The host refuses the new size: the window keeps its size and its frame zoom, the choice is still saved (the next editor
// opens with it), another setting does not ask again, and a later request the host accepts goes through.
void test_size_change_refused_by_host() {
  namespace fs = std::filesystem;
  const fs::path dir = g_prefsHome / "dt_size_refused";
  const fs::path file = dir / "FairyTapes" / "DeepThroat.prefs";
  fs::remove_all(dir);
  FakePlugFrame host;
  host.accept = false;
  {
    Editor ed(g_ctl);
    EditorTest::loadAppearance(ed, file);
    ASSERT_TRUE(EditorTest::setPlugFrame(ed, &host) == Steinberg::kResultTrue);
    auto root = EditorTest::buildSides(ed);
    auto* frame = new VSTGUI::CFrame(VSTGUI::CRect(0, 0, 1000, 614), &ed);
    EditorTest::setFrame(ed, frame);
    FairyTapes::Ui::BackView* back = EditorTest::back(ed);
    ASSERT_TRUE(back != nullptr);
    ASSERT_TRUE(chooseOption(back, kSetSize, 3));   // 125 %: the host says no
    ASSERT_TRUE(host.requests.size() == 1 && host.requests[0].getWidth() == 1250 && host.requests[0].getHeight() == 768);
    ASSERT_TRUE(windowOf(ed).getWidth() == 1000 && windowOf(ed).getHeight() == 614);
    Steinberg::ViewRect asked{};
    ASSERT_TRUE(ed.checkSizeConstraint(&asked) == Steinberg::kResultTrue && asked.getWidth() == 1000 && asked.getHeight() == 614);
    ASSERT_TRUE(std::fabs(frame->getTransform().m11 - 1.0) < 1e-9 && std::fabs(frame->getWidth() - 1000) < 1e-6);
    ASSERT_TRUE(EditorTest::appliedSize(ed) == EditorSize::S100);
    ASSERT_TRUE(EditorTest::prefs(ed).size == EditorSize::S125 && back->selected(kSetSize) == 3);   // the choice stands
    ASSERT_TRUE(loadPrefs(file).size == EditorSize::S125);
    EditorTest::tick(ed);
    ASSERT_TRUE(chooseOption(back, kSetWear, back->selected(kSetWear) == 0 ? 1 : 0));   // another setting: not asked again
    ASSERT_TRUE(host.requests.size() == 1 && loadPrefs(file).size == EditorSize::S125);
    ASSERT_TRUE(ed.setContentScaleFactor(2.0f) == Steinberg::kResultTrue);   // a refused host factor: the window stays
    ASSERT_TRUE(host.requests.size() == 2 && windowOf(ed).getWidth() == 1000 && std::fabs(frame->getTransform().m11 - 1.0) < 1e-9);
    Editor next(g_ctl);   // the next editor opens with the saved size
    EditorTest::loadAppearance(next, file);
    ASSERT_TRUE(windowOf(next).getWidth() == 1250 && EditorTest::appliedSize(next) == EditorSize::S125);
    host.accept = true;
    ASSERT_TRUE(chooseOption(back, kSetSize, 1));   // 90 %, accepted
    ASSERT_TRUE(host.requests.size() == 3 && host.requests[2].getWidth() == 900);
    ASSERT_TRUE(windowOf(ed).getWidth() == 900 && std::fabs(frame->getTransform().m11 - 0.9) < 1e-9 && loadPrefs(file).size == EditorSize::S90);
    ed.setWearLevel(WearLevel::Light);
    EditorTest::destroy(ed, root);
    EditorTest::setFrame(ed, nullptr);
    frame->forget();
    ASSERT_TRUE(EditorTest::setPlugFrame(ed, nullptr) == Steinberg::kResultTrue);
  }
  ASSERT_TRUE(host.refs == 0);
  std::error_code ec;
  fs::remove_all(dir, ec);
}

// open() reads the common preferences again but never SIZE: the window was fixed when the editor was made (the host knows
// it).
void test_open_does_not_reread_size() {
  std::filesystem::remove(userPrefsFile());
  resetCommon();
  Editor ed(g_ctl);
  ASSERT_TRUE(windowOf(ed).getWidth() == 1000 && EditorTest::appliedSize(ed) == EditorSize::S100);
  writePrefs(userPrefsFile(), "size=125\n");
  writeCommon("wear=Heavy\n");
  EditorTest::reloadAppearanceOnOpen(ed);
  std::filesystem::remove(userPrefsFile());
  resetCommon();
  ASSERT_TRUE(windowOf(ed).getWidth() == 1000 && windowOf(ed).getHeight() == 614);
  ASSERT_TRUE(EditorTest::appliedSize(ed) == EditorSize::S100 && EditorTest::prefs(ed).size == EditorSize::S100);
  ASSERT_TRUE(ed.wearLevel() == WearLevel::Heavy);   // the common preferences are read again
}
} // namespace

// LATENCY on the back (spec 9b): the BEHAVIOUR row shows the instance's setting; a choice goes to the controller's decor
// (saved with the project, sent to the processor), asks the host to re-read the latency once per change, and the front
// shows "LEVEL DETECTOR . LIVE" in amber in MODE and LEVEL as the BREATH tag in every mode (MIX: no text, the mode's
// tag). A setting that arrives from the host (state recall, another editor) is applied on the next tick, on both sides.
void test_latency_setting_on_back_and_front() {
  clearDecor();
  g_host.clear();
  g_ctl->setComponentHandler(&g_host);
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  FairyTapes::Ui::BackView* back = EditorTest::back(ed);
  ASSERT_TRUE(back != nullptr && back->selected(kSetLatency) == 0);
  ASSERT_TRUE(readout(ed, ReadoutId::LiveDetector).empty() && dynamicTextsMatch(ed));
  const uint32_t seed = ed.wearSeed();
  ASSERT_TRUE(chooseOption(back, kSetLatency, 1));
  ASSERT_TRUE(g_ctl->decor().behaviour.latency == LatencyMode::Live && g_host.latencyRestarts == 1);
  ASSERT_TRUE(back->selected(kSetLatency) == 1);
  ASSERT_TRUE(readout(ed, ReadoutId::LiveDetector) == "LEVEL DETECTOR \xC2\xB7 LIVE");
  ASSERT_TRUE(EditorTest::tag(ed, kTagBreath) && EditorTest::tag(ed, kTagBreath)->text == "LEVEL");
  ASSERT_TRUE(dynamicTextsMatch(ed) && ed.wearSeed() == seed && g_ctl->decor().seed == seed);   // the decor is kept
  EditorTest::tick(ed);
  ASSERT_TRUE(g_host.latencyRestarts == 1 && back->selected(kSetLatency) == 1);
  for (int i : {2, 1, 0}) {   // every mode: the same LIVE text
    g_ctl->setParamNormalized(kMode, i / 2.0);
    EditorTest::tick(ed);
    ASSERT_TRUE(dynamicTextsMatch(ed) && readout(ed, ReadoutId::LiveDetector) == "LEVEL DETECTOR \xC2\xB7 LIVE");
  }
  ASSERT_TRUE(chooseOption(back, kSetLatency, 1));   // the same choice again: nothing to restart
  ASSERT_TRUE(g_host.latencyRestarts == 1);
  ASSERT_TRUE(chooseOption(back, kSetLatency, 0));
  ASSERT_TRUE(g_ctl->decor().behaviour.latency == LatencyMode::Mix && g_host.latencyRestarts == 2);
  ASSERT_TRUE(readout(ed, ReadoutId::LiveDetector).empty() && dynamicTextsMatch(ed));
  ASSERT_TRUE(EditorTest::tag(ed, kTagBreath)->text == detectorTag(Mode::Speak));
  // From the host side: applied on the tick.
  Decor d = g_ctl->decor();
  d.behaviour.latency = LatencyMode::Live;
  g_ctl->editDecor(d);
  ASSERT_TRUE(g_host.latencyRestarts == 3);
  ASSERT_TRUE(readout(ed, ReadoutId::LiveDetector).empty());   // not before the timer
  EditorTest::tick(ed);
  ASSERT_TRUE(back->selected(kSetLatency) == 1 && readout(ed, ReadoutId::LiveDetector) == "LEVEL DETECTOR \xC2\xB7 LIVE");
  ASSERT_TRUE(dynamicTextsMatch(ed));
  // It never dims (MODE), not even with the global Bypass.
  g_ctl->setParamNormalized(kBreathIn, 0.0);
  g_ctl->setParamNormalized(kBypass, 1.0);
  EditorTest::tick(ed);
  ASSERT_TRUE(!EditorTest::readouts(ed)->dimmed(ReadoutId::LiveDetector));
  resetParams(g_ctl);
  EditorTest::destroy(ed, root);
  clearDecor();   // back to MIX
  ASSERT_TRUE(g_host.latencyRestarts == 4);
  g_ctl->setComponentHandler(nullptr);
}

// ---- Recall marks (shared fairy_ui/recall_marks.h, 2026-12-04) -----------------------------------------------------
// The decor of the controller with no recall marks, Auto (a fresh instance); the parameters at their defaults.
void resetRecall() {
  Decor d = g_ctl->decor();
  d.recall = {};
  d.behaviour.recallMode = 0;
  g_ctl->editDecor(d);
  resetParams(g_ctl);
}

// The pen marks on the front: none on a fresh instance; MARK NOW (back, BEHAVIOUR) marks the current values; a knob moved
// away shows its mark (2 % of the travel); knobs only (not the buttons, MODE or the cycle buttons); NOTES LAYER HIDE
// hides them all.
void test_recall_marks_on_the_front() {
  resetRecall();
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  EditorTest::syncAll(ed);
  FairyTapes::Ui::RecallMarksView* marks = EditorTest::recallView(ed);
  FairyTapes::Ui::BackView* back = EditorTest::back(ed);
  ASSERT_TRUE(marks != nullptr && back != nullptr && marks->isVisible());   // NOTES LAYER: SHOW by default
  int knobs = 0;
  for (const ControlSpec& c : kControls) {
    bool listed = false;
    for (const auto& k : marks->knobs()) {
      if (k.id != static_cast<int>(c.id)) continue;
      listed = true;
      ASSERT_TRUE(k.cx == knobCentreX(c) && k.cy == knobCentreY(c) && k.capRadius == c.capRadius);   // on the cap's scale
    }
    ASSERT_TRUE(listed == (c.kind == Kind::Knob));   // knobs only
    if (c.kind == Kind::Knob) ++knobs;
  }
  ASSERT_TRUE(static_cast<int>(marks->knobs().size()) == knobs && knobs == 12);

  g_ctl->setParamNormalized(kTone, 0.3);
  EditorTest::syncAll(ed);
  ASSERT_TRUE(!marks->markShown(kTone));   // a fresh instance has no marks
  const int mark = FairyTapes::Ui::findItem(back->content(), kSetMarkNow);
  ASSERT_TRUE(mark >= 0 && back->content().items[static_cast<std::size_t>(mark)].onPress);
  const uint32_t seed = ed.wearSeed();
  back->content().items[static_cast<std::size_t>(mark)].onPress();   // MARK NOW (not RE-ROLL)
  ASSERT_TRUE(ed.wearSeed() == seed && g_ctl->decor().seed == seed);
  ASSERT_TRUE(g_ctl->decor().recall.valid && g_ctl->decor().recall.values[kTone] == 0.3);
  ASSERT_TRUE(!marks->markShown(kTone));
  g_ctl->setParamNormalized(kTone, 0.31);   // under 2 %
  EditorTest::syncAll(ed);
  ASSERT_TRUE(!marks->markShown(kTone));
  g_ctl->setParamNormalized(kTone, 0.6);
  g_ctl->setParamNormalized(kToneIn, 0.0);      // a button: never a mark
  g_ctl->setParamNormalized(kCompRatio, 1.0);   // a cycle button: never a mark
  g_ctl->setParamNormalized(kMode, 1.0);        // MODE: never a mark
  EditorTest::syncAll(ed);
  ASSERT_TRUE(marks->markShown(kTone) && !marks->markShown(kToneIn) && !marks->markShown(kCompRatio) && !marks->markShown(kMode));

  // Alt/Ctrl + double click: back to the mark while it shows, else the plain double click
  auto* knob = dynamic_cast<FairyTapes::Ui::RackKnob*>(EditorTest::control(ed, kTone));
  ASSERT_TRUE(knob != nullptr && knob->altDoubleClickTarget);
  float v = -1.f;
  ASSERT_TRUE(knob->altDoubleClickTarget(v) && std::fabs(v - 0.3f) < 1e-6f);
  auto* still = dynamic_cast<FairyTapes::Ui::RackKnob*>(EditorTest::control(ed, kCompAmount));
  ASSERT_TRUE(still != nullptr && still->altDoubleClickTarget && !still->altDoubleClickTarget(v));

  // a user edit through the knob (valueChanged) updates the mark at once
  knob->setValueNormalized(0.3f);
  ed.valueChanged(knob);
  ASSERT_TRUE(!marks->markShown(kTone));

  // NOTES LAYER: HIDE hides the marks, SHOW brings them back (a preference, saved in the common file)
  ASSERT_TRUE(chooseOption(back, kSetNotes, 0));
  ASSERT_TRUE(!marks->isVisible() && !EditorTest::common(ed).notesShown && back->selected(kSetNotes) == 0);
  ASSERT_TRUE(chooseOption(back, kSetNotes, 1));
  ASSERT_TRUE(marks->isVisible() && EditorTest::common(ed).notesShown);
  EditorTest::destroy(ed, root);
  resetCommon();
  resetRecall();
}

// Marks changed elsewhere (a state, the processor) reach the front on the timer; the mode stored in the instance decor
// (a state, an undo) does not move the RECALL MARKS row, which shows the common preference.
void test_recall_mode_and_marks_from_the_controller() {
  resetRecall();
  g_host.clear();
  g_ctl->setComponentHandler(&g_host);
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  EditorTest::syncAll(ed);
  FairyTapes::Ui::BackView* back = EditorTest::back(ed);
  FairyTapes::Ui::RecallMarksView* marks = EditorTest::recallView(ed);
  ASSERT_TRUE(back != nullptr && marks != nullptr && back->selected(kSetRecallMode) == 0);
  Decor d = g_ctl->decor();
  d.recall.valid = true;
  d.recall.values.fill(0.0);
  d.behaviour.recallMode = 1;   // a state saved in MANUAL: not the user's choice any more
  g_ctl->editDecor(d);
  EditorTest::tick(ed);
  ASSERT_TRUE(marks->markShown(kInput));   // INPUT at its default (0.5) now sits away from its mark
  ASSERT_TRUE(back->selected(kSetRecallMode) == 0 && g_host.latencyRestarts == 0);
  EditorTest::destroy(ed, root);
  g_ctl->setComponentHandler(nullptr);
  resetRecall();
}

// RECALL MARKS on the back reads and writes Common.prefs: the instance decor is not touched (no project change, no
// restart of the processor) and the next project load uses the new mode.
void test_recall_row_reads_common() {
  resetRecall();
  g_host.clear();
  g_ctl->setComponentHandler(&g_host);
  writeCommon("recallMarks=Manual\n");
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  FairyTapes::Ui::BackView* back = EditorTest::back(ed);
  ASSERT_TRUE(back != nullptr && back->selected(kSetRecallMode) == 1);
  resetCommon();
  EditorTest::pollCommon(ed);
  ASSERT_TRUE(back->selected(kSetRecallMode) == 0);
  const uint32_t revision = g_ctl->decorRevision();
  ASSERT_TRUE(chooseOption(back, kSetRecallMode, 1));
  ASSERT_TRUE(fileText(commonFile()).find("recallMarks=Manual") != std::string::npos && back->selected(kSetRecallMode) == 1);
  ASSERT_TRUE(g_ctl->decorRevision() == revision && g_ctl->decor().behaviour.recallMode == 0);   // the instance is untouched
  ASSERT_TRUE(g_host.latencyRestarts == 0 && FairyTapes::Ui::commonRecallMode() == FairyTapes::Ui::RecallMode::Manual);
  ASSERT_TRUE(chooseOption(back, kSetRecallMode, 0));
  ASSERT_TRUE(g_ctl->decorRevision() == revision && FairyTapes::Ui::commonRecallMode() == FairyTapes::Ui::RecallMode::Auto);
  EditorTest::destroy(ed, root);
  g_ctl->setComponentHandler(nullptr);
  resetCommon();
  resetRecall();
}

// The controller's load rule (setComponentState): the RECALL MARKS mode of Common.prefs decides, the mode saved in the
// state is ignored (and replaced by the common one): Auto marks the values just loaded, Manual keeps the saved marks.
void test_controller_marks_at_project_load() {
  Controller ctl;
  ctl.initialize(nullptr);
  double values[kNumParams];
  loadDefaults(values);
  values[kTone] = 0.2;
  Decor s;
  s.seed = 5;
  s.recall.valid = true;
  s.recall.values.fill(0.7);
  for (uint32_t mode : {0u, 1u}) {
    writeCommon(mode == 1 ? "recallMarks=Manual\n" : "recallMarks=Auto\n");
    s.behaviour.recallMode = 1u - mode;   // the state says the other mode
    std::vector<uint8_t> bytes;
    serializeState(values, s, bytes);
    auto* stream = new Steinberg::MemoryStream(bytes.data(), static_cast<Steinberg::TSize>(bytes.size()));
    ASSERT_TRUE(ctl.setComponentState(stream) == Steinberg::kResultOk);
    stream->release();
    const Decor d = ctl.decor();
    ASSERT_TRUE(d.recall.valid && d.behaviour.recallMode == mode);
    ASSERT_TRUE(d.recall.values[kTone] == (mode == 0 ? 0.2 : 0.7));
  }
  resetCommon();   // no file: Auto
  s.behaviour.recallMode = 1;
  std::vector<uint8_t> bytes;
  serializeState(values, s, bytes);
  auto* stream = new Steinberg::MemoryStream(bytes.data(), static_cast<Steinberg::TSize>(bytes.size()));
  ASSERT_TRUE(ctl.setComponentState(stream) == Steinberg::kResultOk);
  stream->release();
  ASSERT_TRUE(ctl.decor().recall.values[kTone] == 0.2 && ctl.decor().behaviour.recallMode == 0);
  ctl.terminate();
}

// The state a processor writes (getState), read back.
bool processorState(Processor& proc, double* values, Decor& out) {
  auto* stream = new Steinberg::MemoryStream();
  const bool ok = proc.getState(stream) == Steinberg::kResultOk;
  out = Decor{};
  const bool read = ok && deserializeState(reinterpret_cast<const uint8_t*>(stream->getData()),
                                           static_cast<size_t>(stream->getSize()), values, out);
  stream->release();
  return read;
}
// Loads a state into the processor (setState).
bool loadProcessor(Processor& proc, const double* values, const Decor& d) {
  std::vector<uint8_t> bytes;
  serializeState(values, d, bytes);
  auto* stream = new Steinberg::MemoryStream(bytes.data(), static_cast<Steinberg::TSize>(bytes.size()));
  const bool ok = proc.setState(stream) == Steinberg::kResultOk;
  stream->release();
  return ok;
}

// The processor's load rule (setState) is the controller's: the mode of Common.prefs, not the one in the state. Manual
// keeps the saved marks; Auto, and a missing file, mark the values just loaded.
void test_load_uses_common_recall_mode() {
  double values[kNumParams];
  loadDefaults(values);
  values[kTone] = 0.2;
  Decor s;
  s.seed = 9;
  s.recall.valid = true;
  s.recall.values.fill(0.7);
  s.behaviour.recallMode = 0;   // saved in AUTO
  {
    writeCommon("recallMarks=Manual\n");
    Processor proc;
    ASSERT_TRUE(loadProcessor(proc, values, s));
    double out[kNumParams];
    Decor d;
    ASSERT_TRUE(processorState(proc, out, d));
    ASSERT_TRUE(d.recall.valid && d.recall.values[kTone] == 0.7 && out[kTone] == 0.2);   // kept
  }
  s.behaviour.recallMode = 1;   // saved in MANUAL
  for (const char* text : {"recallMarks=Auto\n", static_cast<const char*>(nullptr)}) {
    if (text) writeCommon(text);
    else resetCommon();   // no file: Auto
    Processor proc;
    ASSERT_TRUE(loadProcessor(proc, values, s));
    double out[kNumParams];
    Decor d;
    ASSERT_TRUE(processorState(proc, out, d));
    ASSERT_TRUE(d.recall.valid && d.recall.values[kTone] == 0.2);   // the values just loaded
  }
  resetCommon();
}

// getState writes the common mode into the saved state (the format is unchanged, an older version reads it), whatever the
// instance had: here the instance was loaded in Auto and the user then chose MANUAL in another plug-in.
void test_get_state_writes_common_recall_mode() {
  double values[kNumParams];
  loadDefaults(values);
  Decor s;
  s.seed = 9;
  Processor proc;
  ASSERT_TRUE(loadProcessor(proc, values, s));
  double out[kNumParams];
  Decor d;
  ASSERT_TRUE(processorState(proc, out, d) && d.behaviour.recallMode == 0);
  ASSERT_TRUE(FairyTapes::Ui::updateCommonPrefs(commonFile(), [](FairyTapes::Ui::CommonPrefs& c) {
    c.recallMarks = FairyTapes::Ui::RecallMode::Manual;
  }));
  ASSERT_TRUE(processorState(proc, out, d) && d.behaviour.recallMode == 1);
  resetCommon();
  ASSERT_TRUE(processorState(proc, out, d) && d.behaviour.recallMode == 0);
}

// WEAR on the back writes Common.prefs (only its own key) and never DeepThroat.prefs; the other appearance rows too.
void test_wear_change_writes_common_file() {
  std::filesystem::remove(userPrefsFile());
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  FairyTapes::Ui::BackView* back = EditorTest::back(ed);
  ASSERT_TRUE(back != nullptr);
  ASSERT_TRUE(chooseOption(back, kSetWear, 2));
  ASSERT_TRUE(ed.wearLevel() == WearLevel::Heavy && back->selected(kSetWear) == 2);
  ASSERT_TRUE(FairyTapes::Ui::loadCommonPrefs(commonFile()).wear == WearLevel::Heavy);
  ASSERT_TRUE(fileText(commonFile()).find("notes=") == std::string::npos);   // the keys never chosen are not written
  ASSERT_TRUE(!std::filesystem::exists(userPrefsFile()));                    // the plug-in's own file is not written
  EditorTest::changeSetting(ed, kSetTapeFont, 2);
  ASSERT_TRUE(chooseOption(back, kSetValuesFont, 0) && chooseOption(back, kSetNotes, 0));
  const FairyTapes::Ui::CommonPrefs c = FairyTapes::Ui::loadCommonPrefs(commonFile());
  ASSERT_TRUE(c.tapeFont == TapeFont::HomemadeApple && !c.handwrittenValues && !c.notesShown);
  ASSERT_TRUE(ed.tapeFont() == TapeFont::HomemadeApple && !ed.valuesHandwritten());
  ASSERT_TRUE(!std::filesystem::exists(userPrefsFile()));
  EditorTest::destroy(ed, root);
}

// An editor opens with what Common.prefs says (written by another plug-in): the tape font is used and its row selected.
void test_editor_opens_with_common_values() {
  Editor ed(g_ctl);
  ASSERT_TRUE(ed.tapeFont() == TapeFont::Zeyada);
  writeCommon("tapeFont=RockSalt\nsomeday=kept\n");
  EditorTest::reloadAppearanceOnOpen(ed);
  ASSERT_TRUE(ed.tapeFont() == TapeFont::RockSalt);
  auto root = EditorTest::buildSides(ed);
  ASSERT_TRUE(EditorTest::back(ed) != nullptr && EditorTest::back(ed)->selected(kSetTapeFont) == 1);
  EditorTest::changeSetting(ed, kSetWear, 0);   // a later choice keeps the line of a newer version
  ASSERT_TRUE(fileText(commonFile()).find("someday=kept") != std::string::npos);
  EditorTest::destroy(ed, root);
}

// Two editors (two instances, or two plug-ins): a choice in one reaches the other at its next poll, the timer polls about
// once a second (Editor::kCommonPollTicks ticks), and two choices of different rows made without a poll in between both
// stay in the file.
void test_editor_follows_the_file() {
  Editor first(g_ctl), second(g_ctl);
  auto rootA = EditorTest::buildSides(first);
  auto rootB = EditorTest::buildSides(second);
  EditorTest::pollCommon(second);   // nothing changed yet: nothing happens
  ASSERT_TRUE(second.wearLevel() == WearLevel::Light);
  EditorTest::changeSetting(first, kSetWear, 2);
  EditorTest::pollCommon(second);
  ASSERT_TRUE(second.wearLevel() == WearLevel::Heavy && EditorTest::back(second)->selected(kSetWear) == 2);
  EditorTest::changeSetting(second, kSetNotes, 0);   // the second writes another row before the first has polled
  const FairyTapes::Ui::CommonPrefs c = FairyTapes::Ui::loadCommonPrefs(commonFile());
  ASSERT_TRUE(c.wear == WearLevel::Heavy && !c.notesShown);
  EditorTest::pollCommon(first);
  ASSERT_TRUE(!EditorTest::common(first).notesShown && EditorTest::back(first)->selected(kSetNotes) == 0);
  ASSERT_TRUE(EditorTest::recallView(first) != nullptr && !EditorTest::recallView(first)->isVisible());
  EditorTest::changeSetting(first, kSetValuesFont, 0);   // the timer: a poll every kCommonPollTicks ticks
  for (int i = 0; i < 2 * Editor::kCommonPollTicks && second.valuesHandwritten(); ++i) EditorTest::tick(second);
  ASSERT_TRUE(!second.valuesHandwritten() && Editor::kCommonPollTicks == 33);
  EditorTest::destroy(first, rootA);
  EditorTest::destroy(second, rootB);
}

// Two plug-ins change different keys almost together: B writes, A has not polled since (its view of the file is stale) and
// writes another key. A's write changes only its own key, so B's choice stays in the file, and A shows it as soon as it
// has written. Two variants: two appearance keys, then the tape font and the RECALL MARKS mode.
void test_stale_editor_does_not_overwrite_another_plugin_change() {
  using FairyTapes::Ui::loadCommonPrefs;
  {
    Editor a(g_ctl), b(g_ctl);
    EditorTest::changeSetting(b, kSetWear, 2);    // B: HEAVY
    EditorTest::changeSetting(a, kSetNotes, 0);   // A, not polled since B wrote
    ASSERT_TRUE(EditorTest::common(a).wear == FairyTapes::Ui::WearLevel::Heavy);   // shown at once: the file as written
    const FairyTapes::Ui::CommonPrefs c = loadCommonPrefs(commonFile());
    ASSERT_TRUE(c.wear == WearLevel::Heavy && !c.notesShown);
    EditorTest::pollCommon(a);
    ASSERT_TRUE(a.wearLevel() == WearLevel::Heavy && !EditorTest::common(a).notesShown);
  }
  resetCommon();
  {
    Editor a(g_ctl), b(g_ctl);
    EditorTest::changeSetting(b, kSetTapeFont, 1);     // B: Rock Salt
    EditorTest::changeSetting(a, kSetRecallMode, 1);   // A, not polled since B wrote
    ASSERT_TRUE(EditorTest::common(a).tapeFont == FairyTapes::Ui::TapeFontId::RockSalt);   // shown at once
    const FairyTapes::Ui::CommonPrefs c = loadCommonPrefs(commonFile());
    ASSERT_TRUE(c.tapeFont == TapeFont::RockSalt && c.recallMarks == FairyTapes::Ui::RecallMode::Manual);
    EditorTest::pollCommon(a);
    ASSERT_TRUE(a.tapeFont() == TapeFont::RockSalt && EditorTest::common(a).recallMarks == FairyTapes::Ui::RecallMode::Manual);
  }
  resetCommon();
}

// The user deletes Common.prefs while an editor is open: the next poll gives the defaults.
void test_poll_applies_removal() {
  writeCommon("wear=Heavy\nnotes=Hide\n");
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  ASSERT_TRUE(ed.wearLevel() == WearLevel::Heavy && !EditorTest::recallView(ed)->isVisible());
  resetCommon();
  EditorTest::pollCommon(ed);
  ASSERT_TRUE(ed.wearLevel() == WearLevel::Light && EditorTest::back(ed)->selected(kSetWear) == 1);
  ASSERT_TRUE(EditorTest::recallView(ed)->isVisible());
  EditorTest::destroy(ed, root);
}

// The preferences folder is not usable (here its parent is a file, so nothing can be written): the choice still applies
// to this editor, without an exception, and a poll does not take it back.
void test_unknown_folder_still_applies() {
  const auto blocker = g_prefsHome / "blocker";
  const RemoveOnExit cleanup(blocker);
  writePrefs(blocker, "a file, not a folder");
  const CommonPathOverride unwritable(blocker / "FairyTapes" / "Common.prefs");
  {
    Editor ed(g_ctl);
    auto root = EditorTest::buildSides(ed);
    EditorTest::changeSetting(ed, kSetWear, 2);
    ASSERT_TRUE(ed.wearLevel() == WearLevel::Heavy && EditorTest::back(ed)->selected(kSetWear) == 2);
    EditorTest::pollCommon(ed);
    ASSERT_TRUE(ed.wearLevel() == WearLevel::Heavy);
    EditorTest::changeSetting(ed, kSetRecallMode, 1);
    ASSERT_TRUE(EditorTest::back(ed)->selected(kSetRecallMode) == 1);
    EditorTest::destroy(ed, root);
  }
}

// An old DeepThroat.prefs with appearance choices and no Common.prefs (a user coming from a version before the common
// preferences): an editor that opens shows the old choices, Common.prefs now holds them, and the plug-in's file is left as
// it was.
void test_open_migrates_old_plugin_file() {
  resetCommon();
  const std::string old = "size=90\nwear=Heavy\ntapeFont=RockSalt\nnotes=Hide\n";
  const RemoveOnExit cleanup(userPrefsFile());
  writePrefs(userPrefsFile(), old);
  {
    Editor ed(g_ctl);
    auto root = EditorTest::buildSides(ed);
    ASSERT_TRUE(ed.wearLevel() == WearLevel::Heavy && ed.tapeFont() == TapeFont::RockSalt && !EditorTest::common(ed).notesShown);
    ASSERT_TRUE(EditorTest::back(ed)->selected(kSetWear) == 2 && EditorTest::back(ed)->selected(kSetTapeFont) == 1 &&
                EditorTest::back(ed)->selected(kSetNotes) == 0);
    const FairyTapes::Ui::CommonPrefs file = FairyTapes::Ui::loadCommonPrefs(commonFile());
    ASSERT_TRUE(file.wear == WearLevel::Heavy && file.tapeFont == TapeFont::RockSalt && !file.notesShown);
    ASSERT_TRUE(EditorTest::common(ed) == file);
    for (int i = 0; i < 3; ++i) EditorTest::pollCommon(ed);
    ASSERT_TRUE(EditorTest::common(ed) == file);
    EditorTest::destroy(ed, root);
  }
  ASSERT_TRUE(fileText(userPrefsFile()) == old);
  resetCommon();
}

// SETTINGS: every label (13 px) and hint (10 px, bold Arial as BackView draws them) ends before its row's control.
void test_settings_text_fits_the_label_column() {
  const auto content = backContent(FairyTapes::Ui::CommonPrefs{}, Prefs{}, Behaviour{});
  const auto& L = FairyTapes::Ui::backLayoutFor(kEditorHeight);
  auto ctx = VSTGUI::COffscreenContext::create(VSTGUI::CPoint(100, 100), 1.0);
  ASSERT_TRUE(ctx != nullptr);
  ctx->beginDraw();
  bool fits = true;
  for (std::size_t i = 0; i < content.items.size(); ++i) {
    const auto& it = content.items[i];
    const double x0 = FairyTapes::Ui::labelX(it.column, L);
    const auto box = FairyTapes::Ui::itemControlBox(it, FairyTapes::Ui::itemRow(content.items, i), L);
    ctx->setFont(VSTGUI::makeOwned<VSTGUI::CFontDesc>("Arial", 13, VSTGUI::kBoldFace));
    const double label = ctx->getStringWidth(it.label.c_str());
    ctx->setFont(VSTGUI::makeOwned<VSTGUI::CFontDesc>("Arial", 10, VSTGUI::kBoldFace));
    const double hint = it.hint.empty() ? 0.0 : ctx->getStringWidth(it.hint.c_str());
    if (x0 + std::max(label, hint) + 6 > box.x) {
      std::fprintf(stderr, "  %s: label %.0f px, hint \"%s\" %.0f px, room %.0f px\n", it.label.c_str(), label, it.hint.c_str(),
                   hint, box.x - x0 - 6);
      fits = false;
    }
  }
  // every NOTES line (12 px bold) inside the NOTES box, with the label inset on both sides
  ctx->setFont(VSTGUI::makeOwned<VSTGUI::CFontDesc>("Arial", 12, VSTGUI::kBoldFace));
  for (const std::string& note : content.notes) {
    const double room = L.notes.w - 2 * FairyTapes::Ui::Back::kLabelInset, w = ctx->getStringWidth(note.c_str());
    if (w > room) {
      std::fprintf(stderr, "  note %.0f px, room %.0f px: %s\n", w, room, note.c_str());
      fits = false;
    }
  }
  ctx->endDraw();
  ASSERT_TRUE(fits);
}

int main() {
  // The editor reads its SIZE (and the rest of the preferences) when it is made: a scratch folder, never the user's.
  char scratch[] = "/tmp/deep_throat_editor_XXXXXX";
  if (!mkdtemp(scratch)) {
    std::fprintf(stderr, "mkdtemp failed\n");
    return 1;
  }
  g_prefsHome = scratch;
  setenv("XDG_CONFIG_HOME", scratch, 1);
  VSTGUI::init(nullptr);
  setResourcePath(false);
  Controller ctl;
  ctl.initialize(nullptr);
  {
    Decor d;
    d.seed = 0x51u;   // a fixed instance seed: the same wear, tapes and screws on every run
    ctl.editDecor(d);
  }
  g_ctl = &ctl;
  RUN_TEST(test_panel_layer_built);
  RUN_TEST(test_panel_texts_from_layout);
  RUN_TEST(test_panel_dims_only_flagged_texts);
  RUN_TEST(test_tick_applies_controller_dimming);
  RUN_TEST(test_editor_open_close_repeatedly);
  RUN_TEST(test_render_smoke);
  RUN_TEST(test_title_text_is_drawn);
  RUN_TEST(test_panel_grain_when_asset_found);
  RUN_TEST(test_value_text_matches_controller);
  RUN_TEST(test_every_param_has_exactly_one_control_view);
  RUN_TEST(test_editor_controls_follow_host);
  RUN_TEST(test_user_edit_reaches_host_once);
  RUN_TEST(test_double_click_resets_default);
  RUN_TEST(test_wheel_turns_every_knob);
  RUN_TEST(test_mode_change_updates_dynamic_texts);
  RUN_TEST(test_in_off_dims_module_controls);
  RUN_TEST(test_listen_dims_with_its_module);
  RUN_TEST(test_bypass_dims_everything_but_itself);
  RUN_TEST(test_typed_value_goes_through_the_controller);
  RUN_TEST(test_values_handwritten_by_default);
  RUN_TEST(test_stepped_controls_show_the_dsp_step);
  RUN_TEST(test_meters_follow_display_params);
  RUN_TEST(test_gr_row_amber_with_red_tail);
  RUN_TEST(test_meter_peak_hold_falls_after_hold);
  RUN_TEST(test_clip_led_follows_param_and_click_clears_via_trigger);
  RUN_TEST(test_scope_history_grows_to_292);
  RUN_TEST(test_scope_columns_follow_display_params);
  RUN_TEST(test_breath_lamp_lights_above_half);
  RUN_TEST(test_scope_and_level_dim_only_on_bypass);
  RUN_TEST(test_editor_timer_stops_on_close);
  RUN_TEST(test_breath_and_gr_gated_by_in_and_bypass);
  RUN_TEST(test_rider_line_at_zero_under_bypass_or_rider_off);
  RUN_TEST(test_displays_go_neutral_when_processing_stops);
  RUN_TEST(test_stopped_displays_neutral_from_open_and_clear_click);
  RUN_TEST(test_wear_off_has_no_marks_and_no_tapes);
  RUN_TEST(test_controls_wear_follows_level_and_seed);
  RUN_TEST(test_wear_level_change_redraws_without_rebuild);
  RUN_TEST(test_tape_text_edit_goes_to_decor);
  RUN_TEST(test_screw_drag_stores_angle_once);
  RUN_TEST(test_reroll_changes_seed_and_clears_decor);
  RUN_TEST(test_decor_change_applied_on_tick);
  RUN_TEST(test_prefs_missing_file_opens_with_defaults);
  RUN_TEST(test_missing_grain_asset_draws_plain_panel);
  RUN_TEST(test_flip_roundtrip_and_text_edit_confirmed_first);
  RUN_TEST(test_settings_apply_wear_at_once);
  RUN_TEST(test_settings_fonts_and_reroll_apply);
  RUN_TEST(test_settings_failed_write_is_ignored);
  RUN_TEST(test_tab_links_order);
  RUN_TEST(test_modes_tab_follows_mode);
  RUN_TEST(test_latency_setting_on_back_and_front);
  RUN_TEST(test_recall_marks_on_the_front);
  RUN_TEST(test_recall_mode_and_marks_from_the_controller);
  RUN_TEST(test_controller_marks_at_project_load);
  RUN_TEST(test_load_uses_common_recall_mode);
  RUN_TEST(test_get_state_writes_common_recall_mode);
  RUN_TEST(test_recall_row_reads_common);
  RUN_TEST(test_wear_change_writes_common_file);
  RUN_TEST(test_editor_opens_with_common_values);
  RUN_TEST(test_editor_follows_the_file);
  RUN_TEST(test_stale_editor_does_not_overwrite_another_plugin_change);
  RUN_TEST(test_poll_applies_removal);
  RUN_TEST(test_unknown_folder_still_applies);
  RUN_TEST(test_open_migrates_old_plugin_file);
  RUN_TEST(test_settings_text_fits_the_label_column);
  RUN_TEST(test_window_size_from_prefs_and_host_factor);
  RUN_TEST(test_created_view_reads_size);
  RUN_TEST(test_size_change_resizes_window);
  RUN_TEST(test_size_change_refused_by_host);
  RUN_TEST(test_open_does_not_reread_size);
  ctl.terminate();
  g_ctl = nullptr;
  VSTGUI::exit();
  std::error_code ec;
  std::filesystem::remove_all(g_prefsHome, ec);
  std::printf("deep_throat_editor_tests: %d passed, %d failed\n", g_passed, g_failed);
  return g_failed ? 1 : 0;
}
