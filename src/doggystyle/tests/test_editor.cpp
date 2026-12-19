/**
 * Fairy Tapes · Doggystyle — editor behaviour without a window (build target: doggystyle_editor_tests). A real Controller
 * is the host; EditorTest (a friend of Editor) builds both sides of the panel in a container instead of a frame. The
 * preferences (the plug-in's own and the suite's Common.prefs) live in a scratch $XDG_CONFIG_HOME, never the user's. Models:
 * Hotline's and Deep Throat's tests/test_editor.cpp.
 *
 * Covered: one control per parameter (kind, place, default), host values reaching the controls on the timer and user
 * gestures reaching the host once, the Slap Ratio faces (DSP step, 14 px faces at a 16 px pitch, printed value), the NAM IN
 * button as the inverse of NAM Bypass, the LEVEL meters, the reduction rows and the clip LEDs from the display parameters,
 * neutral displays when processing stops (Controller::displayBeat), dimming under BYPASS and with NAM IN off, the clip
 * clear trigger, the model strip (no model, loading, loaded, error) and the model browser it opens, open / close
 * reference counts, wear and tapes from the level and the seed, recall marks and MARK NOW, SIZE and a host that refuses
 * it, the 14-character tape field, typed values, the mouse wheel (knobs and Slap Ratio), the hidden display parameters,
 * the panel readouts against the controller's strings, and the SETTINGS labels in their column. The common preferences
 * (Common.prefs): wear, notes layer, fonts, RECALL MARKS and the NAM model folders are read when an editor is made, followed
 * about once a second, written one key at a time (a stale editor never overwrites another plug-in's choice), and the RECALL
 * MARKS mode of a project load (processor setState, controller setComponentState) comes from there.
 */
#include "controller.h"
#include "messages.h"
#include "params.h"
#include "processor.h"
#include "state.h"
#include "ui/back_layout.h"
#include "ui/back_settings.h"
#include "ui/decor.h"
#include "ui/editor.h"
#include "ui/editor_size.h"
#include "ui/layout.h"
#include "ui/model_strip.h"
#include "ui/panel_view.h"
#include "ui/prefs.h"
#include "ui/screw_angles.h"
#include "ui/tape_view.h"
#include "ui/tapes.h"

#include "fairy_ui/back_view.h"
#include "fairy_ui/back_widgets.h"
#include "fairy_ui/common_prefs.h"
#include "fairy_ui/flip_view.h"
#include "fairy_ui/knob_math.h"
#include "fairy_ui/limited_text_edit.h"
#include "fairy_ui/meters.h"
#include "fairy_ui/model_browser.h"
#include "fairy_ui/model_scan.h"
#include "fairy_ui/rack_controls.h"
#include "fairy_ui/recall_marks_view.h"
#include "fairy_ui/screw_view.h"
#include "fairy_ui/silkscreen_view.h"
#include "fairy_ui/wear_view.h"

#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "vstgui/lib/cfont.h"
#include "vstgui/lib/coffscreencontext.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "public.sdk/source/common/memorystream.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/ctextedit.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/lib/events.h"
#include "vstgui/lib/platform/platformfactory.h"
#include "vstgui/lib/vstguiinit.h"
#if SMTG_OS_LINUX
#include "vstgui/lib/platform/linux/linuxfactory.h"
#include "vstgui/lib/platform/platform_linux.h"
#endif

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <set>
#include <string>
#include <vector>

// The SDK's VSTGUI init hook asks the module for its factory; there is none in this test.
extern "C" Steinberg::IPluginFactory* GetPluginFactory() { return nullptr; }
void* moduleHandle = nullptr;   // normally set by the platform module entry point

namespace FairyTapes::Doggystyle::Ui {

// What the tests may reach inside the editor.
struct EditorTest {
  // What open() does without the platform window: the editor's own frame with both sides (the parameters are watched from
  // here on) and the UI timer (registered with the test's run loop, which never fires it: tick() runs it). The frame is the
  // editor's; it goes with the real close().
  static VSTGUI::CViewContainer* buildSides(Editor& ed) {
    ed.refreshDecor();
    ed.buildFrame();
    ed.startTimer();
    return ed.frame;
  }
  // The real Editor::close() (`root` is the frame buildSides returned).
  static void destroy(Editor& ed, VSTGUI::CViewContainer* root) {
    (void)root;
    ed.close();
  }
  static VSTGUI::CFrame* frame(const Editor& ed) { return ed.frame; }
  static bool hasTimer(const Editor& ed) { return ed.timer_ != nullptr; }
  static uint32_t pendingParams(const Editor& ed) { return ed.pending_.load(); }
  static bool watching(const Editor& ed) {
    for (const auto& p : ed.watched_)
      if (p) return true;
    return false;
  }
  static VSTGUI::CViewContainer* front(const Editor& ed) { return ed.front_; }
  static FairyTapes::Ui::BackView* back(const Editor& ed) { return ed.back_; }
  static const Prefs& prefs(const Editor& ed) { return ed.prefs_; }
  static const FairyTapes::Ui::CommonPrefs& common(const Editor& ed) { return ed.common_; }
  // What the timer does about once a second: the common preferences file again, what changed applied.
  static void pollCommon(Editor& ed) { ed.pollCommon(); }
  // A choice on the back, as its row reports it (also for the TAPE FONT stepper, which chooseOption cannot click).
  static void changeSetting(Editor& ed, int key, int index) { ed.changeSetting(key, index); }
  static void tick(Editor& ed) { ed.onTimer(); }
  static void loadAppearance(Editor& ed, const std::filesystem::path& file) { ed.loadAppearance(file); }
  static void reloadAppearanceOnOpen(Editor& ed) { ed.reloadAppearanceOnOpen(); }
  static EditorSize appliedSize(const Editor& ed) { return ed.size_; }
  static Steinberg::tresult setPlugFrame(Editor& ed, Steinberg::IPlugFrame* frame) {
    return static_cast<Steinberg::IPlugView&>(ed).setFrame(frame);
  }
  static FairyTapes::Ui::RecallMarksView* recallView(const Editor& ed) { return ed.recallView_; }
  static FairyTapes::Ui::NormalizedControl* control(const Editor& ed, Steinberg::Vst::ParamID id) {
    return id < kNumParams ? ed.controls_[id] : nullptr;
  }
  static void syncAll(Editor& ed) {
    for (Steinberg::Vst::ParamID id = 0; id < kNumParams; ++id) ed.syncFromController(id);
  }
  static PanelView* panel(const Editor& ed) { return ed.panel_; }
  static FairyTapes::Ui::MeterBar* bar(const Editor& ed, int i) { return ed.bars_[static_cast<std::size_t>(i)]; }
  static FairyTapes::Ui::MeterBar* grBar(const Editor& ed, int i) { return ed.grBars_[static_cast<std::size_t>(i)]; }
  static FairyTapes::Ui::ClipLed* clip(const Editor& ed, int i) { return ed.clips_[static_cast<std::size_t>(i)]; }
  static ModelStrip* strip(const Editor& ed) { return ed.strip_; }
  static FairyTapes::Ui::ModelBrowser* browser(const Editor& ed) { return ed.browser_; }
  // The browser as the strip or FOLDERS... open it: with NAM unavailable (kNamEnabled) neither does, so the tests of the
  // browser itself (lifetime, scan thread, LOAD) open it here.
  static void openBrowser(Editor& ed) { ed.openBrowser(); }
  static FairyTapes::Ui::WearView* wear(const Editor& ed) { return ed.wear_; }
  static const std::vector<TapeView*>& tapes(const Editor& ed) { return ed.tapes_; }
  static FairyTapes::Ui::ScrewView* screw(const Editor& ed, int i) { return ed.screws_[static_cast<std::size_t>(i)]; }
  static VSTGUI::CTextEdit* tapeEdit(const Editor& ed) { return ed.tapeEdit_; }
  static void closeTapeEdit(Editor& ed, bool confirm) { ed.closeTapeEdit(confirm); }
  static VSTGUI::CTextEdit* valueEdit(const Editor& ed) { return ed.valueEdit_; }
  static void closeValueEdit(Editor& ed, bool confirm) { ed.closeValueEdit(confirm); }
  static const FairyTapes::Ui::SilkscreenModel* silk(const Editor& ed) { return ed.silk_ ? &ed.silk_->model() : nullptr; }
  // The printed value of `id` ("" when none): the first item that has one.
  static std::string silkValue(const Editor& ed, int id) {
    if (const auto* m = silk(ed))
      for (std::size_t i = 0; i < m->size(); ++i)
        if (m->item(i).id == id && !m->value(i).empty()) return m->value(i);
    return {};
  }
  // Where the value of `id` is printed: the baseline and centre of the first value text (false when none).
  static bool silkValueAt(const Editor& ed, int id, double& x, double& y) {
    if (const auto* m = silk(ed))
      for (std::size_t i = 0; i < m->size(); ++i) {
        if (m->item(i).id != id) continue;
        for (const auto& t : m->parts(i).texts)
          if (t.role == FairyTapes::Ui::TextRole::Value) {
            x = t.x;
            y = t.y;
            return true;
          }
      }
    return false;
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
  static bool tagDimmed(const Editor& ed, int key) {
    if (const auto* m = silk(ed))
      for (const auto& t : m->tags())
        if (t.slot.key == key) return t.dimmed;
    return false;
  }
  static std::string tagText(const Editor& ed, int key) {
    if (const auto* m = silk(ed))
      for (const auto& t : m->tags())
        if (t.slot.key == key) return t.text;
    return {};
  }
};

} // namespace FairyTapes::Doggystyle::Ui

using namespace FairyTapes::Doggystyle;
using namespace FairyTapes::Doggystyle::Ui;
using VstId = Steinberg::Vst::ParamID;

// Counts the edits the editor sends to the host through the controller, per parameter.
struct EditCounter : Steinberg::Vst::IComponentHandler {
  int begins = 0, performs = 0, ends = 0;
  VstId lastId = 0xffffffffu;
  double lastValue = -1;
  void reset() {
    begins = performs = ends = 0;
    lastId = 0xffffffffu;
    lastValue = -1;
  }
  int total() const { return begins + performs + ends; }
  Steinberg::tresult PLUGIN_API beginEdit(VstId) override { ++begins; return Steinberg::kResultOk; }
  Steinberg::tresult PLUGIN_API performEdit(VstId id, Steinberg::Vst::ParamValue v) override {
    ++performs;
    lastId = id;
    lastValue = v;
    return Steinberg::kResultOk;
  }
  Steinberg::tresult PLUGIN_API endEdit(VstId) override { ++ends; return Steinberg::kResultOk; }
  Steinberg::tresult PLUGIN_API restartComponent(Steinberg::int32) override { return Steinberg::kResultOk; }
  Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID iid, void** obj) override {
    QUERY_INTERFACE(iid, obj, Steinberg::FUnknown::iid, Steinberg::Vst::IComponentHandler)
    QUERY_INTERFACE(iid, obj, Steinberg::Vst::IComponentHandler::iid, Steinberg::Vst::IComponentHandler)
    *obj = nullptr;
    return Steinberg::kNoInterface;
  }
  Steinberg::uint32 PLUGIN_API addRef() override { return 1000; }
  Steinberg::uint32 PLUGIN_API release() override { return 1000; }
};

// The host's run loop without a window system: it only keeps the timers registered with it (the editor's UI timer) and
// never fires them (the tests run the timer with EditorTest::tick).
class TimerOnlyRunLoop : public VSTGUI::IRunLoop, public VSTGUI::AtomicReferenceCounted {
public:
  bool registerEventHandler(int, VSTGUI::IEventHandler*) override { return false; }
  bool unregisterEventHandler(VSTGUI::IEventHandler*) override { return false; }
  bool registerTimer(uint64_t, VSTGUI::ITimerHandler* h) override { return timers_.insert(h).second; }
  bool unregisterTimer(VSTGUI::ITimerHandler* h) override { return timers_.erase(h) > 0; }
  std::size_t timers() const { return timers_.size(); }

private:
  std::set<VSTGUI::ITimerHandler*> timers_;
};

namespace {
int g_failed = 0, g_passed = 0;
Controller* g_ctl = nullptr;
TimerOnlyRunLoop* g_runLoop = nullptr;
std::filesystem::path g_prefsHome;   // the scratch $XDG_CONFIG_HOME: an editor made here never reads the user's file

// The suite's common preferences file in the scratch folder (what commonPrefsPath() gives with the scratch $XDG_CONFIG_HOME).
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
#define RUN_TEST(fn) do { resetCommon(); const int before = g_failed; fn(); if (g_failed == before) ++g_passed; else std::fprintf(stderr, "  in %s\n", #fn); } while(0)

bool near(double a, double b, double eps = 1e-6) { return std::fabs(a - b) < eps; }

double defaultOf(VstId id) {
  const auto* p = g_ctl->getParameterObject(id);
  return p ? p->getInfo().defaultNormalizedValue : -1.0;
}

// The parameters at their defaults, the display values at 0, no recall marks, RECALL MARKS Auto.
void resetAll() {
  Decor d = g_ctl->decor();
  d.recall = {};
  d.behaviour.recallMode = 0;
  g_ctl->editDecor(d);
  double p[kNumParams];
  fillDefaultParams(p);
  for (int i = 0; i < kNumParams; ++i) g_ctl->setParamNormalized(static_cast<VstId>(i), p[i]);
  for (VstId id = kMeterBase; id < kNumDisplayIDs; ++id) g_ctl->setParamNormalized(id, 0.0);
}

std::filesystem::path userPrefsFile() { return g_prefsHome / "FairyTapes" / "Doggystyle.prefs"; }
void writePrefs(const std::filesystem::path& file, const std::string& text) {
  std::filesystem::create_directories(file.parent_path());
  std::ofstream(file, std::ios::binary | std::ios::trunc) << text;
}
std::string fileText(const std::filesystem::path& file) {
  std::ifstream in(file, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}
Steinberg::ViewRect windowOf(Editor& ed) {
  Steinberg::ViewRect r{};
  ed.getSize(&r);
  return r;
}

VSTGUI::CRect boxRect(const FairyTapes::Ui::BackBox& b) { return VSTGUI::CRect(b.x, b.y, b.x + b.w, b.y + b.h); }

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

FairyTapes::Ui::SegmentRow* settingRow(FairyTapes::Ui::BackView* back, int key) {
  const auto& items = back->content().items;
  const int i = FairyTapes::Ui::findItem(back->content(), key);
  if (i < 0) return nullptr;
  const auto box = FairyTapes::Ui::itemControlBox(items[static_cast<std::size_t>(i)],
                                                  FairyTapes::Ui::itemRow(items, static_cast<std::size_t>(i)), back->layout());
  return childAt<FairyTapes::Ui::SegmentRow>(back, boxRect(box));
}

bool chooseOption(FairyTapes::Ui::BackView* back, int key, int index) {
  auto* row = settingRow(back, key);
  if (!row) return false;
  const VSTGUI::CRect r = row->getViewSize();
  const int n = static_cast<int>(back->content().items[static_cast<std::size_t>(FairyTapes::Ui::findItem(back->content(), key))].options.size());
  return leftClick(row, VSTGUI::CPoint(r.left + r.getWidth() * (index + 0.5) / n, r.getCenter().y));
}

// The processor's model status, as notify() receives it.
void sendStatus(const ModelStatus& st) {
  auto* m = new Steinberg::Vst::HostMessage;
  encodeStatusMessage(m, st);
  g_ctl->notify(m);
  m->release();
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

const char* const kRatioNames[] = {"4", "8", "12", "20", "All"};

// ---- Parameters and controls ----------------------------------------------------------------------------------------

// One control view per parameter, of the kind and at the place of its ControlSpec, with the parameter's default (the
// NAM IN button: its inverse); nothing else on the front carries a parameter tag. The Slap Ratio faces are 44 x 14 at a
// 16 px pitch, the first centred on (149, 296).
void test_every_param_bound_to_one_control() {
  resetAll();
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  VSTGUI::CViewContainer* front = EditorTest::front(ed);
  ASSERT_TRUE(front != nullptr);
  int count[kNumParams] = {};
  front->forEachChild([&](VSTGUI::CView* v) {
    if (auto* c = dynamic_cast<VSTGUI::CControl*>(v))
      if (c->getTag() >= 0 && c->getTag() < kNumParams) ++count[c->getTag()];
  });
  for (const ControlSpec& spec : kControls) {
    ASSERT_TRUE(count[spec.id] == 1);
    FairyTapes::Ui::NormalizedControl* v = EditorTest::control(ed, spec.id);
    ASSERT_TRUE(v != nullptr && v->getTag() == static_cast<int32_t>(spec.id) && front->isChild(v));
    switch (spec.kind) {
    case Kind::Knob: ASSERT_TRUE(dynamic_cast<FairyTapes::Ui::RackKnob*>(v) != nullptr); break;
    case Kind::Toggle: ASSERT_TRUE(dynamic_cast<FairyTapes::Ui::RackToggle*>(v) != nullptr); break;
    case Kind::LitChoice: ASSERT_TRUE(dynamic_cast<FairyTapes::Ui::RackLitChoice*>(v) != nullptr); break;
    }
    const VSTGUI::CRect r = v->getViewSize();
    const Rect want = viewRect(spec);
    ASSERT_TRUE(near(r.left, want.x) && near(r.top, want.y) && near(r.getWidth(), want.w) && near(r.getHeight(), want.h));
    const double def = spec.id == kNamBypass ? (namStageOn(defaultOf(spec.id)) ? 1.0 : 0.0) : defaultOf(spec.id);
    ASSERT_TRUE(near(v->getDefaultValue(), def));
  }
  auto* ratio = dynamic_cast<FairyTapes::Ui::RackLitChoice*>(EditorTest::control(ed, kSlapRatio));
  ASSERT_TRUE(ratio != nullptr && ratio->count() == kNumSlapRatios);
  for (int i = 0; i < kNumSlapRatios; ++i) {
    const VSTGUI::CRect f = ratio->faceRect(i);
    ASSERT_TRUE(near(f.getWidth(), kRatioFaceW) && near(f.getHeight(), kRatioFaceH));
    ASSERT_TRUE(near(f.getCenter().x, kRatioCx) && near(f.getCenter().y, kRatioFace0Y + kRatioPitch * i));
  }
  EditorTest::destroy(ed, root);
  for (const ControlSpec& spec : kControls) ASSERT_TRUE(EditorTest::control(ed, spec.id) == nullptr);
}

// A host change (automation, preset, undo) on any parameter reaches its control on the next timer run, not before, with
// its printed value; nothing goes back to the host.
void test_controls_follow_host_values() {
  resetAll();
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  EditCounter host;
  g_ctl->setComponentHandler(&host);
  for (const ControlSpec& spec : kControls) {
    FairyTapes::Ui::NormalizedControl* v = EditorTest::control(ed, spec.id);
    ASSERT_TRUE(v != nullptr);
    const double cur = g_ctl->getParamNormalized(spec.id);
    const double target = spec.kind == Kind::Knob ? (cur < 0.5 ? 0.8 : 0.2) : (cur < 0.5 ? 1.0 : 0.0);
    const float before = v->getValueNormalized();
    g_ctl->setParamNormalized(spec.id, target);
    ASSERT_TRUE(v->getValueNormalized() == before);   // only flagged: the timer applies it
    EditorTest::tick(ed);
    const double shown = spec.id == kNamBypass ? (namStageOn(target) ? 1.0 : 0.0) : target;   // NAM IN: off while unavailable
    if (!near(v->getValueNormalized(), shown)) std::fprintf(stderr, "  param %u did not follow\n", (unsigned)spec.id);
    ASSERT_TRUE(near(v->getValueNormalized(), shown));
    if (spec.kind != Kind::Toggle) ASSERT_TRUE(EditorTest::silkValue(ed, static_cast<int>(spec.id)) == panelValueText(spec.id, target));
  }
  ASSERT_TRUE(host.total() == 0);   // no echo
  resetAll();
  EditorTest::tick(ed);
  for (const ControlSpec& spec : kControls) {
    const double def = spec.id == kNamBypass ? (namStageOn(defaultOf(spec.id)) ? 1.0 : 0.0) : defaultOf(spec.id);
    ASSERT_TRUE(near(EditorTest::control(ed, spec.id)->getValueNormalized(), def));
  }
  ASSERT_TRUE(host.total() == 0);
  g_ctl->setComponentHandler(nullptr);
  EditorTest::destroy(ed, root);
}

// A user gesture (begin, one value, end) reaches the host as exactly one beginEdit / performEdit / endEdit with the
// parameter's value (NAM IN: the inverse), and the timer runs that follow do not send it back.
void test_user_edit_calls_begin_perform_end() {
  resetAll();
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  EditCounter host;
  g_ctl->setComponentHandler(&host);
  struct Case {
    VstId id;
    float value;     // the control's
    double param;    // what the host gets
  };
  for (const Case& k : {Case{kInput, 0.75f, 0.75}, Case{kSlapRatio, 1.f, 1.0}, Case{kBypass, 1.f, 1.0}, Case{kNamBypass, 1.f, 0.0},
                        Case{kBlend, 0.25f, 0.25}}) {
    if (k.id == kNamBypass && !kNamEnabled) continue;   // NAM IN ignores gestures while NAM is unavailable: test_nam_in_is_inert
    host.reset();
    FairyTapes::Ui::NormalizedControl* v = EditorTest::control(ed, k.id);
    ASSERT_TRUE(v != nullptr);
    v->beginEdit();
    v->setValueNormalized(k.value);
    v->valueChanged();
    v->endEdit();
    ASSERT_TRUE(host.begins == 1 && host.performs == 1 && host.ends == 1 && host.lastId == k.id);
    ASSERT_TRUE(near(host.lastValue, k.param) && near(g_ctl->getParamNormalized(k.id), k.param));
    for (int t = 0; t < 3; ++t) EditorTest::tick(ed);
    ASSERT_TRUE(host.total() == 3);   // no echo
    ASSERT_TRUE(near(v->getValueNormalized(), k.value));
  }
  ASSERT_TRUE(EditorTest::silkValue(ed, kInput) == "+6.0 dB" && EditorTest::silkValue(ed, kSlapRatio) == "All");
  ASSERT_TRUE(EditorTest::silkValue(ed, kBlend) == "25 %");
  g_ctl->setComponentHandler(nullptr);
  resetAll();
  EditorTest::destroy(ed, root);
}

// The Slap Ratio shows the DSP's step (slapRatioIndexFromNorm) for any host value, its value printed under RATIO at
// (kRatioCx, kRatioValueY); a click on a face sets that step.
void test_slap_ratio_faces_follow_steps() {
  resetAll();
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  auto* ratio = dynamic_cast<FairyTapes::Ui::RackLitChoice*>(EditorTest::control(ed, kSlapRatio));
  ASSERT_TRUE(ratio != nullptr);
  ASSERT_TRUE(ratio->selectedIndex() == kSlapRatioDefaultFace && EditorTest::silkValue(ed, kSlapRatio) == "12");
  double x = 0, y = 0;
  ASSERT_TRUE(EditorTest::silkValueAt(ed, kSlapRatio, x, y) && near(x, kRatioCx) && near(y, kRatioValueY));
  for (double n : {0.0, 0.1, 0.19, 0.2, 0.25, 0.39, 0.45, 0.5, 0.6, 0.62, 0.75, 0.79, 0.81, 0.95, 1.0}) {
    g_ctl->setParamNormalized(kSlapRatio, n);
    EditorTest::tick(ed);
    const int dsp = slapRatioIndexFromNorm(n);
    if (ratio->selectedIndex() != dsp) std::fprintf(stderr, "  ratio %.2f: face %d, dsp %d\n", n, ratio->selectedIndex(), dsp);
    ASSERT_TRUE(ratio->selectedIndex() == dsp);
    ASSERT_TRUE(EditorTest::silkValue(ed, kSlapRatio) == kRatioNames[dsp]);
  }
  EditCounter host;
  g_ctl->setComponentHandler(&host);
  for (int i = 0; i < kNumSlapRatios; ++i) {
    VSTGUI::CPoint p = ratio->faceRect(i).getCenter();
    if (i == ratio->selectedIndex()) continue;
    host.reset();
    ASSERT_TRUE(ratio->onMouseDown(p, VSTGUI::CButtonState(VSTGUI::kLButton)) != VSTGUI::kMouseEventNotHandled);
    ASSERT_TRUE(host.performs == 1 && slapRatioIndexFromNorm(g_ctl->getParamNormalized(kSlapRatio)) == i);
    ASSERT_TRUE(EditorTest::silkValue(ed, kSlapRatio) == kRatioNames[i]);
  }
  g_ctl->setComponentHandler(nullptr);
  resetAll();
  EditorTest::destroy(ed, root);
}

// NAM IN is lit when the NAM stage runs, i.e. NAM Bypass = 0 (off by default); a click on it writes the inverse. Only while
// NAM is available (kNamEnabled): otherwise test_nam_in_is_inert.
void test_nam_in_is_inverse_of_nam_bypass() {
  if constexpr (!kNamEnabled) {
    std::printf("  SKIP test_nam_in_is_inverse_of_nam_bypass: only with NAM available (kNamEnabled false); see test_nam_in_is_inert\n");
    return;
  }
  resetAll();
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  auto* in = dynamic_cast<FairyTapes::Ui::RackToggle*>(EditorTest::control(ed, kNamBypass));
  ASSERT_TRUE(in != nullptr);
  ASSERT_TRUE(near(g_ctl->getParamNormalized(kNamBypass), 1.0) && in->getValueNormalized() == 0.f);   // default: off
  g_ctl->setParamNormalized(kNamBypass, 0.0);
  EditorTest::tick(ed);
  ASSERT_TRUE(in->getValueNormalized() == 1.f);
  g_ctl->setParamNormalized(kNamBypass, 1.0);
  EditorTest::tick(ed);
  ASSERT_TRUE(in->getValueNormalized() == 0.f);
  EditCounter host;
  g_ctl->setComponentHandler(&host);
  VSTGUI::CPoint p(in->getViewSize().left + 12, in->getViewSize().top + 11);   // the face
  ASSERT_TRUE(in->onMouseDown(p, VSTGUI::CButtonState(VSTGUI::kLButton)) != VSTGUI::kMouseEventNotHandled);
  ASSERT_TRUE(host.performs == 1 && host.lastId == kNamBypass && near(host.lastValue, 0.0));
  ASSERT_TRUE(near(g_ctl->getParamNormalized(kNamBypass), 0.0) && in->getValueNormalized() == 1.f);
  ASSERT_TRUE(in->onMouseDown(p, VSTGUI::CButtonState(VSTGUI::kLButton)) != VSTGUI::kMouseEventNotHandled);
  ASSERT_TRUE(host.performs == 2 && near(host.lastValue, 1.0) && near(g_ctl->getParamNormalized(kNamBypass), 1.0));
  g_ctl->setComponentHandler(nullptr);
  resetAll();
  EditorTest::destroy(ed, root);
}

// NAM unavailable for now (kNamEnabled false, 2026-12-19): the IN button is drawn off and dimmed whatever NAM Bypass says (the
// default, a host change, a project saved with NAM on), it takes no mouse, and a click that still reaches it sends nothing
// and leaves the parameter alone. The NAM box (Drive, the model strip, its tag) stays dimmed.
void test_nam_in_is_inert() {
  if constexpr (kNamEnabled) {
    std::printf("  SKIP test_nam_in_is_inert: only with NAM unavailable (kNamEnabled true)\n");
    return;
  }
  resetAll();
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  auto* in = dynamic_cast<FairyTapes::Ui::RackToggle*>(EditorTest::control(ed, kNamBypass));
  ModelStrip* strip = EditorTest::strip(ed);
  ASSERT_TRUE(in != nullptr && strip != nullptr);
  ASSERT_TRUE(!in->getMouseEnabled() && in->getValueNormalized() == 0.f && in->isDimmed());
  g_ctl->setParamNormalized(kNamBypass, 0.0);   // a host or a saved project asks for NAM on
  EditorTest::tick(ed);
  ASSERT_TRUE(in->getValueNormalized() == 0.f && in->isDimmed() && strip->dimmed());
  ASSERT_TRUE(EditorTest::panel(ed)->moduleDimmed(Module::Nam) && EditorTest::control(ed, kNamDrive)->isDimmed());
  EditCounter host;
  g_ctl->setComponentHandler(&host);
  VSTGUI::CPoint p(in->getViewSize().left + 12, in->getViewSize().top + 11);   // the face
  in->onMouseDown(p, VSTGUI::CButtonState(VSTGUI::kLButton));
  EditorTest::tick(ed);
  ASSERT_TRUE(host.total() == 0 && near(g_ctl->getParamNormalized(kNamBypass), 0.0) && in->getValueNormalized() == 0.f);
  g_ctl->setParamNormalized(kNamBypass, 1.0);
  in->onMouseDown(p, VSTGUI::CButtonState(VSTGUI::kLButton));
  EditorTest::tick(ed);
  ASSERT_TRUE(host.total() == 0 && near(g_ctl->getParamNormalized(kNamBypass), 1.0) && in->getValueNormalized() == 0.f);
  g_ctl->setComponentHandler(nullptr);
  resetAll();
  EditorTest::destroy(ed, root);
}

// ---- Displays -------------------------------------------------------------------------------------------------------

// The LEVEL rows, the two reduction rows and the clip LEDs follow the display parameters on the timer.
void test_meters_follow_display_params() {
  resetAll();
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  const double levels[kMeterRowCount] = {1.0, 0.5, 0.25, 0.75};
  for (int i = 0; i < kMeterRowCount; ++i) g_ctl->setParamNormalized(kMeterRows[i].id, levels[i]);
  g_ctl->setParamNormalized(kReductionSlap, 0.5);
  g_ctl->setParamNormalized(kReductionThump, 0.25);
  g_ctl->setParamNormalized(kClipOut, 1.0);
  EditorTest::tick(ed);
  for (int i = 0; i < kMeterRowCount; ++i) {
    ASSERT_TRUE(EditorTest::bar(ed, i) != nullptr && near(EditorTest::bar(ed, i)->level(), levels[i]));
    const Rect want = meterBarRect(kMeterRows[i]);
    const VSTGUI::CRect r = EditorTest::bar(ed, i)->getViewSize();
    ASSERT_TRUE(near(r.left, want.x) && near(r.top, want.y) && near(r.getWidth(), want.w));
  }
  ASSERT_TRUE(near(EditorTest::grBar(ed, 0)->level(), 0.5) && near(EditorTest::grBar(ed, 1)->level(), 0.25));
  // the reduction LEDs sit where the layout has them: LED i centred on grLedX(i)
  for (int g = 0; g < kGrRowCount; ++g) {
    const VSTGUI::CRect r = EditorTest::grBar(ed, g)->getViewSize();
    const double pitch = r.getWidth() / kGrLeds;
    ASSERT_TRUE(near(r.left + pitch * 0.5, grLedX(kGrRows[g], 0)) && near(r.left + pitch * 15.5, grLedX(kGrRows[g], 15)));
    ASSERT_TRUE(near(r.getCenter().y, kGrRowY));
  }
  ASSERT_TRUE(!EditorTest::clip(ed, 0)->isLit() && EditorTest::clip(ed, 1)->isLit());
  g_ctl->setParamNormalized(kClipIn, 1.0);
  g_ctl->setParamNormalized(kClipOut, 0.0);
  EditorTest::tick(ed);
  ASSERT_TRUE(EditorTest::clip(ed, 0)->isLit() && !EditorTest::clip(ed, 1)->isLit());
  resetAll();
  EditorTest::destroy(ed, root);
}

// Processing stops: after Editor::kDisplayStaleRuns timer runs with no display value from the host the editor shows
// neutral values (rows falling to empty, clip LEDs off, reduction rows empty). The controller counts every display write
// (the same value again too), so a steady signal never looks stopped; the first value that arrives again shows at once.
// An editor opened on a stopped plug-in starts neutral, and the editor's own clear trigger never makes it look live.
void test_stale_display_goes_neutral_and_recovers() {
  resetAll();
  for (int r = 0; r < kMeterRowCount; ++r) g_ctl->setParamNormalized(kMeterRows[r].id, 1.0);   // written long ago
  g_ctl->setParamNormalized(kClipIn, 1.0);
  g_ctl->setParamNormalized(kReductionSlap, 1.0);
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  ASSERT_TRUE(Editor::kDisplayStaleRuns == 17);
  EditorTest::tick(ed);
  ASSERT_TRUE(!EditorTest::clip(ed, 0)->isLit() && EditorTest::grBar(ed, 0)->level() == 0.0 && EditorTest::bar(ed, 0)->level() == 0.0);
  const uint32_t beat = g_ctl->displayBeat();
  EditorTest::clip(ed, 0)->onClick();   // the editor's own trigger: not a display value
  ASSERT_TRUE(g_ctl->displayBeat() == beat);
  EditorTest::tick(ed);
  ASSERT_TRUE(EditorTest::bar(ed, 0)->level() == 0.0);
  auto write = [&]() {
    for (int r = 0; r < kMeterRowCount; ++r) g_ctl->setParamNormalized(kMeterRows[r].id, 1.0);
    g_ctl->setParamNormalized(kReductionSlap, 1.0);
    g_ctl->setParamNormalized(kReductionThump, 0.5);
    g_ctl->setParamNormalized(kClipIn, 1.0);
    g_ctl->setParamNormalized(kClipOut, 1.0);
  };
  auto live = [&]() {
    return near(EditorTest::bar(ed, 0)->level(), 1.0) && near(EditorTest::grBar(ed, 0)->level(), 1.0) &&
           near(EditorTest::grBar(ed, 1)->level(), 0.5) && EditorTest::clip(ed, 0)->isLit() && EditorTest::clip(ed, 1)->isLit();
  };
  auto neutral = [&]() {
    return EditorTest::bar(ed, 0)->level() == 0.0 && EditorTest::grBar(ed, 0)->level() == 0.0 && EditorTest::grBar(ed, 1)->level() == 0.0 &&
           !EditorTest::clip(ed, 0)->isLit() && !EditorTest::clip(ed, 1)->isLit();
  };
  write();
  EditorTest::tick(ed);
  ASSERT_TRUE(live());   // the first value shows at once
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
  ASSERT_TRUE(near(g_ctl->getParamNormalized(kMeterInL), 1.0));   // the controller's values are left alone
  write();
  EditorTest::tick(ed);
  ASSERT_TRUE(live());   // processing again
  resetAll();
  EditorTest::destroy(ed, root);
}

// BYPASS dims everything but itself, the LEVEL rows and the clip LEDs, and blanks the reduction rows (engine values or
// not); NAM IN off dims the NAM box (Drive, the model strip, its tag) but never the IN button itself.
void test_bypass_dims_all_but_bypass_and_io_meters() {
  resetAll();
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  PanelView* panel = EditorTest::panel(ed);
  ModelStrip* strip = EditorTest::strip(ed);
  ASSERT_TRUE(panel != nullptr && strip != nullptr);
  auto check = [&](bool bypass, bool namOn) {
    for (const ControlSpec& c : kControls) {
      const bool want = dimmedBy(c.id, bypass, namOn);
      if (EditorTest::control(ed, c.id)->isDimmed() != want) std::fprintf(stderr, "  control %u dimmed %d\n", (unsigned)c.id, !want);
      if (EditorTest::control(ed, c.id)->isDimmed() != want) return false;
      if (EditorTest::silkDimmed(ed, static_cast<int>(c.id)) != want) return false;
    }
    for (const TagSpec& t : kTags)
      if (EditorTest::tagDimmed(ed, t.slot.key) != moduleDimmed(t.module, bypass, namOn)) return false;
    for (Module m : {Module::Input, Module::Level, Module::Output, Module::Slap, Module::Blend, Module::Thump, Module::Nam})
      if (panel->moduleDimmed(m) != moduleDimmed(m, bypass, namOn)) return false;
    if (strip->dimmed() != moduleDimmed(Module::Nam, bypass, namOn)) return false;
    return true;
  };
  for (const bool bypass : {false, true})
    for (const bool namOn : {false, true}) {
      g_ctl->setParamNormalized(kBypass, bypass ? 1.0 : 0.0);
      g_ctl->setParamNormalized(kNamBypass, namParamFromIn(namOn));
      for (VstId id = kMeterBase; id < kClearClips; ++id) g_ctl->setParamNormalized(id, 1.0);
      EditorTest::tick(ed);
      const bool stageOn = namStageOn(namParamFromIn(namOn));   // never while NAM is unavailable (kNamEnabled)
      ASSERT_TRUE(check(bypass, stageOn));
      ASSERT_TRUE(EditorTest::control(ed, kBypass)->isDimmed() == false);
      ASSERT_TRUE(EditorTest::control(ed, kNamBypass)->isDimmed() == (bypass || !kNamEnabled));
      // the meters, the clip LEDs: never dimmed, always shown
      for (int i = 0; i < kMeterRowCount; ++i) ASSERT_TRUE(near(EditorTest::bar(ed, i)->level(), 1.0));
      for (int i = 0; i < kClipCount; ++i) ASSERT_TRUE(EditorTest::clip(ed, i)->isLit());
      // the reduction rows: blank under the bypass
      for (int g = 0; g < kGrRowCount; ++g) ASSERT_TRUE(near(EditorTest::grBar(ed, g)->level(), bypass ? 0.0 : 1.0));
    }
  resetAll();
  EditorTest::destroy(ed, root);
}

// One click on a clip LED sends the clear trigger (kClearClips = 1) through begin / perform / end.
void test_clip_click_sends_clear() {
  resetAll();
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  EditCounter host;
  g_ctl->setComponentHandler(&host);
  for (int i = 0; i < kClipCount; ++i) {
    host.reset();
    g_ctl->setParamNormalized(kClearClips, 0.0);
    FairyTapes::Ui::ClipLed* led = EditorTest::clip(ed, i);
    ASSERT_TRUE(led != nullptr);
    const Rect want = clipRect(kClips[i]);
    ASSERT_TRUE(near(led->getViewSize().left, want.x) && near(led->getViewSize().top, want.y));
    VSTGUI::CPoint p = led->getViewSize().getCenter();
    ASSERT_TRUE(leftClick(led, p));
    ASSERT_TRUE(host.begins == 1 && host.performs == 1 && host.ends == 1 && host.lastId == kClearClips && near(host.lastValue, 1.0));
    ASSERT_TRUE(near(g_ctl->getParamNormalized(kClearClips), 1.0));
  }
  g_ctl->setComponentHandler(nullptr);
  resetAll();
  EditorTest::destroy(ed, root);
}

// ---- NAM model ------------------------------------------------------------------------------------------------------

// The strip follows the controller's model status: no model, loading, loaded (the name without .nam), error (the
// processor's message; an overlong path the controller refused shows its error, the previous path stays the loaded one).
// A click opens the model browser over the window; LOAD goes to Controller::requestModelLoad; FOLDERS... on the back opens
// the same browser.
void test_model_strip_states() {
  resetAll();
  writeCommon("modelFolders=set\n");   // an empty folder list: the browser scans nothing of the user's
  sendStatus(ModelStatus{0, "", "", false});
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  ModelStrip* strip = EditorTest::strip(ed);
  ASSERT_TRUE(strip != nullptr);
  const VSTGUI::CRect sr = strip->getViewSize();
  ASSERT_TRUE(near(sr.left, kModelStrip.x) && near(sr.top, kModelStrip.y) && near(sr.getWidth(), kModelStrip.w) && near(sr.getHeight(), kModelStrip.h));
  EditorTest::tick(ed);
  ASSERT_TRUE(strip->kind() == ModelStrip::Kind::NoModel);
  sendStatus(ModelStatus{1, "", "", false});
  EditorTest::tick(ed);
  ASSERT_TRUE(strip->kind() == ModelStrip::Kind::Loading);
  sendStatus(ModelStatus{2, "Crunch \xC3\xA8 amp.nam", "", false});
  EditorTest::tick(ed);
  ASSERT_TRUE(strip->kind() == ModelStrip::Kind::Loaded && strip->text() == "Crunch \xC3\xA8 amp");
  sendStatus(ModelStatus{3, "", "File not found", false});
  EditorTest::tick(ed);
  ASSERT_TRUE(strip->kind() == ModelStrip::Kind::Error && strip->text() == "File not found");
  sendStatus(ModelStatus{3, "", "", false});
  EditorTest::tick(ed);
  ASSERT_TRUE(strip->kind() == ModelStrip::Kind::Error && !strip->text().empty());

  // an overlong path: refused by the controller, the error shows, the previous path is still the one the browser marks
  g_ctl->requestModelLoad("/models/amp.nam");   // no peer: nothing is sent, the path is remembered
  sendStatus(ModelStatus{2, "amp.nam", "", false});
  EditorTest::tick(ed);
  ASSERT_TRUE(strip->kind() == ModelStrip::Kind::Loaded && strip->text() == "amp");
  g_ctl->requestModelLoad(std::string(kMaxMessageString + 1, 'a'));
  EditorTest::tick(ed);
  ASSERT_TRUE(strip->kind() == ModelStrip::Kind::Error && strip->text() == g_ctl->modelError() && g_ctl->modelPath() == "/models/amp.nam");
  // the previous model keeps working: the strip says so with its name, cut by the measured width of the strip
  ASSERT_TRUE(strip->shownText() == "amp kept");   // the strip is 98 px: the full wording (165 px) does not fit
  {
    const double em = FairyTapes::Ui::normalizedFontSize(FairyTapes::Ui::TapeFontId::Zeyada, 13.0);
    ASSERT_TRUE(FairyTapes::Ui::textWidth(FairyTapes::Ui::TapeFontId::Zeyada, strip->shownText(), em) <= kModelStripMaxTextWidth + 1e-6);
  }
  g_ctl->requestModelLoad("/models/A very long model name that never fits the strip.nam");
  sendStatus(ModelStatus{2, "A very long model name that never fits the strip.nam", "", false});
  EditorTest::tick(ed);
  g_ctl->requestModelLoad(std::string(kMaxMessageString + 1, 'a'));
  EditorTest::tick(ed);
  {
    const std::string shown = strip->shownText();
    const double em = FairyTapes::Ui::normalizedFontSize(FairyTapes::Ui::TapeFontId::Zeyada, 13.0);
    ASSERT_TRUE(shown.size() > 5 && shown.compare(shown.size() - 5, 5, " kept") == 0);   // the name is cut, "kept" stays
    ASSERT_TRUE(shown.find("\xE2\x80\xA6") != std::string::npos);              // ... with an ellipsis
    ASSERT_TRUE(FairyTapes::Ui::textWidth(FairyTapes::Ui::TapeFontId::Zeyada, shown, em) <= kModelStripMaxTextWidth + 1e-6);
  }
  // the model is gone (empty path): nothing is kept, a later refusal shows the plain error
  g_ctl->requestModelLoad("");
  EditorTest::tick(ed);
  g_ctl->requestModelLoad(std::string(kMaxMessageString + 1, 'a'));
  EditorTest::tick(ed);
  ASSERT_TRUE(strip->shownText() == "Path too long");
  sendStatus(ModelStatus{2, "amp.nam", "", false});
  EditorTest::tick(ed);
  g_ctl->requestModelLoad("/models/amp.nam");

  // the click: the browser over the whole window (needs the frame), one at a time; LOAD asks the controller. With NAM
  // unavailable (kNamEnabled false) the strip takes no click and FOLDERS... is disabled: the browser opens from the test.
  VSTGUI::CFrame* frame = EditorTest::frame(ed);
  ASSERT_TRUE(frame != nullptr);
  VSTGUI::CPoint at = sr.getCenter();
  FairyTapes::Ui::BackView* back = EditorTest::back(ed);
  const int folders = FairyTapes::Ui::findItem(back->content(), kSetModelFolders);
  ASSERT_TRUE(folders >= 0);
  const FairyTapes::Ui::BackItem& foldersItem = back->content().items[static_cast<std::size_t>(folders)];
  if constexpr (kNamEnabled) {
    ASSERT_TRUE(strip->onMouseDown(at, VSTGUI::CButtonState(VSTGUI::kLButton)) == VSTGUI::kMouseEventHandled);
  } else {
    ASSERT_TRUE(!strip->getMouseEnabled() && !strip->onClick);
    ASSERT_TRUE(strip->onMouseDown(at, VSTGUI::CButtonState(VSTGUI::kLButton)) == VSTGUI::kMouseEventNotHandled);
    ASSERT_TRUE(EditorTest::browser(ed) == nullptr);   // the click opened nothing
    ASSERT_TRUE(!foldersItem.enabled && !foldersItem.onPress);
    EditorTest::openBrowser(ed);
  }
  FairyTapes::Ui::ModelBrowser* browser = EditorTest::browser(ed);
  ASSERT_TRUE(browser != nullptr && frame->isChild(browser) && browser->getViewSize() == VSTGUI::CRect(0, 0, Editor::kWidth, Editor::kHeight));
  EditorTest::openBrowser(ed);
  ASSERT_TRUE(EditorTest::browser(ed) == browser);   // one at a time
  ASSERT_TRUE(browser->onLoad && browser->onClose);
  browser->onLoad("/models/other.nam");
  ASSERT_TRUE(g_ctl->modelPath() == "/models/other.nam");
  browser->onClose();
  EditorTest::tick(ed);   // removed on the timer, outside the browser's own mouse handler
  ASSERT_TRUE(EditorTest::browser(ed) == nullptr);
  // FOLDERS... on the back: the same browser (only while NAM is available)
  if constexpr (kNamEnabled) {
    ASSERT_TRUE(foldersItem.onPress);
    foldersItem.onPress();
    ASSERT_TRUE(EditorTest::browser(ed) != nullptr && frame->isChild(EditorTest::browser(ed)));
  } else {
    std::printf("  SKIP test_model_strip_states, FOLDERS... opens the browser: only with NAM available (kNamEnabled false)\n");
  }
  EditorTest::destroy(ed, root);
  ASSERT_TRUE(EditorTest::browser(ed) == nullptr);
  g_ctl->requestModelLoad("");
  sendStatus(ModelStatus{0, "", "", false});
  resetCommon();
  resetAll();
}

// ---- Lifetime -------------------------------------------------------------------------------------------------------

// The editor from the controller, built and torn down again and again: every view goes with its container, the view's
// reference count ends at 0, the parameters are no longer watched.
void test_open_close_refcounts_clean() {
  std::filesystem::remove(userPrefsFile());
  for (int i = 0; i < 20; ++i) {
    Steinberg::IPlugView* view = g_ctl->createView(Steinberg::Vst::ViewType::kEditor);
    ASSERT_TRUE(view != nullptr);
    auto* ed = dynamic_cast<Editor*>(view);
    ASSERT_TRUE(ed != nullptr);
    Steinberg::ViewRect r{};
    ASSERT_TRUE(view->getSize(&r) == Steinberg::kResultOk && r.getWidth() == 1000 && r.getHeight() == 470);
    auto root = EditorTest::buildSides(*ed);
    PanelView* panel = EditorTest::panel(*ed);
    ModelStrip* strip = EditorTest::strip(*ed);
    ASSERT_TRUE(panel != nullptr && strip != nullptr);
    panel->remember();
    strip->remember();
    EditorTest::tick(*ed);
    g_ctl->setParamNormalized(kBypass, (i & 1) ? 1.0 : 0.0);
    EditorTest::tick(*ed);
    EditorTest::destroy(*ed, root);
    g_ctl->setParamNormalized(kMix, 0.1 * (i % 10));   // no longer watched: nothing reaches the gone views
    EditorTest::tick(*ed);
    const auto leftPanel = panel->getNbReference(), leftStrip = strip->getNbReference();
    panel->forget();
    strip->forget();
    ASSERT_TRUE(leftPanel == 1 && leftStrip == 1);   // only the test's reference: the frame let them go
    ASSERT_TRUE(EditorTest::frame(*ed) == nullptr && !EditorTest::hasTimer(*ed) && !EditorTest::watching(*ed));
    ASSERT_TRUE(view->release() == 0);
  }
  ASSERT_TRUE(g_ctl->createView("not an editor") == nullptr);
  ASSERT_TRUE(g_ctl->createView(nullptr) == nullptr);
  resetAll();
}

// ---- Decor ----------------------------------------------------------------------------------------------------------

// Wear: the panel marks of (seed, level), the tapes of layoutFromSeed, the four screws of the seed; a new level changes
// marks and tapes in place, a new seed (a state, another instance) on the next timer run, screws included.
void test_wear_level_and_seed_change_marks() {
  resetAll();
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  const uint32_t seed = g_ctl->decor().seed;
  ASSERT_TRUE(ed.wearSeed() == seed && seed != 0);
  const Rect panel{0.f, 0.f, 1000.f, 470.f};
  for (WearLevel level : {WearLevel::Off, WearLevel::Heavy, WearLevel::Light}) {
    ed.setWearLevel(level);
    ASSERT_TRUE(EditorTest::wear(ed)->marks().size() == panelWear(seed, level).size());
    ASSERT_TRUE(EditorTest::tapes(ed).size() == layoutFromSeed(seed, level, panel).tapes.size());
  }
  ed.setWearLevel(WearLevel::Heavy);
  const auto before = EditorTest::wear(ed)->marks();
  ASSERT_TRUE(!before.empty() && !EditorTest::tapes(ed).empty());
  for (int i = 0; i < 4; ++i) ASSERT_TRUE(EditorTest::screw(ed, i) != nullptr);
  Decor d = g_ctl->decor();
  d.seed = seed ^ 0x5a5a5a5au;
  g_ctl->editDecor(d);
  EditorTest::tick(ed);
  ASSERT_TRUE(ed.wearSeed() == d.seed);
  const auto& after = EditorTest::wear(ed)->marks();
  ASSERT_TRUE(after.size() == panelWear(d.seed, WearLevel::Heavy).size());
  bool differs = after.size() != before.size();
  for (std::size_t i = 0; !differs && i < after.size(); ++i)
    differs = after[i].pts.empty() != before[i].pts.empty() || (!after[i].pts.empty() && (after[i].pts[0].x != before[i].pts[0].x || after[i].pts[0].y != before[i].pts[0].y));
  ASSERT_TRUE(differs);
  ASSERT_TRUE(EditorTest::tapes(ed).size() == layoutFromSeed(d.seed, WearLevel::Heavy, panel).tapes.size());
  const auto specs = screwSpecs(d.seed);
  for (int i = 0; i < 4; ++i) {
    ASSERT_TRUE(EditorTest::screw(ed, i)->spec().cross == specs[static_cast<std::size_t>(i)].cross);
    ASSERT_TRUE(EditorTest::screw(ed, i)->spec().missing == specs[static_cast<std::size_t>(i)].missing);
  }
  d.seed = seed;
  g_ctl->editDecor(d);
  EditorTest::tick(ed);
  ed.setWearLevel(WearLevel::Light);
  EditorTest::destroy(ed, root);
}

// The pen marks on the knobs (knobs only, on their scale), MARK NOW from the back, a knob moved by 2 % or more shows its
// mark, Alt + double click goes back to it, NOTES LAYER hides them, RECALL MARKS is a common preference.
void test_recall_marks_and_mark_now() {
  std::filesystem::remove(userPrefsFile());
  resetCommon();
  resetAll();
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  FairyTapes::Ui::RecallMarksView* marks = EditorTest::recallView(ed);
  FairyTapes::Ui::BackView* back = EditorTest::back(ed);
  ASSERT_TRUE(marks != nullptr && back != nullptr && marks->isVisible());
  int knobs = 0;
  for (const ControlSpec& c : kControls) {
    bool listed = false;
    for (const auto& k : marks->knobs()) {
      if (k.id != static_cast<int>(c.id)) continue;
      listed = true;
      ASSERT_TRUE(k.cx == knobCentreX(c) && k.cy == knobCentreY(c) && k.capRadius == c.capRadius);
    }
    ASSERT_TRUE(listed == (c.kind == Kind::Knob));
    if (c.kind == Kind::Knob) ++knobs;
  }
  ASSERT_TRUE(static_cast<int>(marks->knobs().size()) == knobs && knobs == 12);

  g_ctl->setParamNormalized(kSlapAmount, 0.3);
  EditorTest::tick(ed);
  ASSERT_TRUE(!marks->markShown(kSlapAmount));   // a fresh instance has no marks
  const int mark = FairyTapes::Ui::findItem(back->content(), kSetMarkNow);
  ASSERT_TRUE(mark >= 0 && back->content().items[static_cast<std::size_t>(mark)].onPress);
  back->content().items[static_cast<std::size_t>(mark)].onPress();   // MARK NOW
  ASSERT_TRUE(g_ctl->decor().recall.valid && g_ctl->decor().recall.values[kSlapAmount] == 0.3);
  ASSERT_TRUE(!marks->markShown(kSlapAmount));
  g_ctl->setParamNormalized(kSlapAmount, 0.31);   // under 2 %
  EditorTest::tick(ed);
  ASSERT_TRUE(!marks->markShown(kSlapAmount));
  g_ctl->setParamNormalized(kSlapAmount, 0.6);
  g_ctl->setParamNormalized(kSlapRatio, 1.0);    // the Slap Ratio: never a mark
  g_ctl->setParamNormalized(kNamBypass, 0.0);    // a button: never a mark
  EditorTest::tick(ed);
  ASSERT_TRUE(marks->markShown(kSlapAmount) && !marks->markShown(kSlapRatio) && !marks->markShown(kNamBypass));

  auto* knob = dynamic_cast<FairyTapes::Ui::RackKnob*>(EditorTest::control(ed, kSlapAmount));
  ASSERT_TRUE(knob != nullptr && knob->altDoubleClickTarget);
  float v = -1.f;
  ASSERT_TRUE(knob->altDoubleClickTarget(v) && std::fabs(v - 0.3f) < 1e-6f);
  auto* still = dynamic_cast<FairyTapes::Ui::RackKnob*>(EditorTest::control(ed, kThumpRelease));
  ASSERT_TRUE(still != nullptr && still->altDoubleClickTarget && !still->altDoubleClickTarget(v));
  knob->setValueNormalized(0.3f);
  ed.valueChanged(knob);
  ASSERT_TRUE(!marks->markShown(kSlapAmount));

  ASSERT_TRUE(chooseOption(back, kSetNotes, 0));   // NOTES LAYER: HIDE (a common preference)
  ASSERT_TRUE(!marks->isVisible() && !EditorTest::common(ed).notesShown && fileText(commonFile()).find("notes=Hide") != std::string::npos);
  ASSERT_TRUE(chooseOption(back, kSetNotes, 1));
  ASSERT_TRUE(marks->isVisible());
  // RECALL MARKS is the user's (Common.prefs), not the instance's: the choice leaves the decor and the project alone
  const uint32_t revision = g_ctl->decorRevision();
  ASSERT_TRUE(chooseOption(back, kSetRecallMode, 1));
  ASSERT_TRUE(back->selected(kSetRecallMode) == 1 && fileText(commonFile()).find("recallMarks=Manual") != std::string::npos);
  ASSERT_TRUE(g_ctl->decorRevision() == revision && g_ctl->decor().behaviour.recallMode == 0);
  ASSERT_TRUE(FairyTapes::Ui::commonRecallMode() == FairyTapes::Ui::RecallMode::Manual);
  Decor d = g_ctl->decor();
  d.behaviour.recallMode = 0;   // a state saved in AUTO, an undo: the row keeps following the file, not the decor
  g_ctl->editDecor(d);
  EditorTest::tick(ed);
  ASSERT_TRUE(back->selected(kSetRecallMode) == 1);
  EditorTest::destroy(ed, root);
  resetCommon();
  resetAll();
}

// ---- Common preferences (Common.prefs) ----------------------------------------------------------------------------------

// The state a processor writes (getState), read back.
bool processorState(Processor& proc, PluginState& out) {
  auto* stream = new Steinberg::MemoryStream();
  const bool ok = proc.getState(stream) == Steinberg::kResultOk;
  defaultState(out);
  const bool read = ok && deserializeState(reinterpret_cast<const uint8_t*>(stream->getData()),
                                           static_cast<std::size_t>(stream->getSize()), out);
  stream->release();
  return read;
}
// Loads `s` into the processor (setState).
bool loadProcessor(Processor& proc, const PluginState& s) {
  std::vector<uint8_t> bytes;
  serializeState(s, bytes);
  auto* stream = new Steinberg::MemoryStream(bytes.data(), static_cast<Steinberg::TSize>(bytes.size()));
  const bool ok = proc.setState(stream) == Steinberg::kResultOk;
  stream->release();
  return ok;
}

// The processor's load rule (setState) is the controller's: the RECALL MARKS mode of Common.prefs, not the one in the
// state. Manual keeps the saved marks; Auto, and a missing file, mark the values just loaded.
void test_load_uses_common_recall_mode() {
  PluginState s;
  defaultState(s);
  s.decor.seed = 9;
  s.params[kMix] = 0.2;
  s.decor.recall.valid = true;
  s.decor.recall.values.fill(0.7);
  s.decor.behaviour.recallMode = 0;   // saved in AUTO
  {
    writeCommon("recallMarks=Manual\n");
    Processor proc;
    ASSERT_TRUE(loadProcessor(proc, s));
    PluginState out;
    ASSERT_TRUE(processorState(proc, out));
    ASSERT_TRUE(out.decor.recall.valid && out.decor.recall.values[kMix] == 0.7 && out.params[kMix] == 0.2);   // kept
  }
  s.decor.behaviour.recallMode = 1;   // saved in MANUAL
  for (const char* text : {"recallMarks=Auto\n", static_cast<const char*>(nullptr)}) {
    if (text) writeCommon(text);
    else resetCommon();   // no file: Auto
    Processor proc;
    ASSERT_TRUE(loadProcessor(proc, s));
    PluginState out;
    ASSERT_TRUE(processorState(proc, out));
    ASSERT_TRUE(out.decor.recall.valid && out.decor.recall.values[kMix] == 0.2);   // the values just loaded
  }
  resetCommon();
}

// getState writes the common mode into the saved state (the format is unchanged, an older version reads it), whatever the
// instance had: here the instance was loaded in Auto and the user then chose MANUAL in another plug-in.
void test_get_state_writes_common_recall_mode() {
  PluginState s;
  defaultState(s);
  s.decor.seed = 9;
  Processor proc;
  ASSERT_TRUE(loadProcessor(proc, s));
  PluginState out;
  ASSERT_TRUE(processorState(proc, out) && out.decor.behaviour.recallMode == 0);
  ASSERT_TRUE(FairyTapes::Ui::updateCommonPrefs(commonFile(), [](FairyTapes::Ui::CommonPrefs& c) {
    c.recallMarks = FairyTapes::Ui::RecallMode::Manual;
  }));
  ASSERT_TRUE(processorState(proc, out) && out.decor.behaviour.recallMode == 1);
  resetCommon();
  ASSERT_TRUE(processorState(proc, out) && out.decor.behaviour.recallMode == 0);
  ASSERT_TRUE(out.decor.seed == 9 && kStateVersion == 2);   // nothing else changed: same format, same version
}

// The controller's load rule is the processor's (the same mode of Common.prefs; test_controller.cpp covers it without an
// editor). Here the one controller the editor tests share: a state saved in the other mode still loads with the user's.
void test_controller_marks_at_project_load() {
  resetAll();
  PluginState s;
  defaultState(s);
  s.decor.seed = 5;
  s.params[kMix] = 0.2;
  s.decor.recall.valid = true;
  s.decor.recall.values.fill(0.7);
  for (int mode = 0; mode < 2; ++mode) {
    writeCommon(mode == 1 ? "recallMarks=Manual\n" : "recallMarks=Auto\n");
    s.decor.behaviour.recallMode = 1u - static_cast<uint32_t>(mode);   // the state says the other mode
    std::vector<uint8_t> bytes;
    serializeState(s, bytes);
    auto* stream = new Steinberg::MemoryStream(bytes.data(), static_cast<Steinberg::TSize>(bytes.size()));
    ASSERT_TRUE(g_ctl->setComponentState(stream) == Steinberg::kResultOk);
    stream->release();
    ASSERT_TRUE(g_ctl->decor().recall.valid && g_ctl->decor().recall.values[kMix] == (mode == 0 ? 0.2 : 0.7));
    ASSERT_TRUE(g_ctl->decor().behaviour.recallMode == static_cast<uint32_t>(mode));
  }
  resetCommon();
  resetAll();
}

// WEAR on the back writes Common.prefs (only its own key) and never Doggystyle.prefs; the other appearance rows too.
void test_wear_change_writes_common_file() {
  std::filesystem::remove(userPrefsFile());
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  FairyTapes::Ui::BackView* back = EditorTest::back(ed);
  ASSERT_TRUE(back != nullptr);
  ASSERT_TRUE(chooseOption(back, kSetWear, 2));
  ASSERT_TRUE(ed.wearLevel() == FairyTapes::Ui::WearLevel::Heavy && back->selected(kSetWear) == 2);
  ASSERT_TRUE(FairyTapes::Ui::loadCommonPrefs(commonFile()).wear == FairyTapes::Ui::WearLevel::Heavy);
  ASSERT_TRUE(fileText(commonFile()).find("notes=") == std::string::npos);   // the keys never chosen are not written
  ASSERT_TRUE(!std::filesystem::exists(userPrefsFile()));   // the plug-in's own file is not written
  EditorTest::changeSetting(ed, kSetTapeFont, 2);
  ASSERT_TRUE(chooseOption(back, kSetValuesFont, 0) && chooseOption(back, kSetNotes, 0));
  const FairyTapes::Ui::CommonPrefs c = FairyTapes::Ui::loadCommonPrefs(commonFile());
  ASSERT_TRUE(c.tapeFont == FairyTapes::Ui::TapeFontId::HomemadeApple && !c.handwrittenValues && !c.notesShown);
  ASSERT_TRUE(ed.tapeFont() == FairyTapes::Ui::TapeFontId::HomemadeApple && !ed.handwrittenValues());
  ASSERT_TRUE(!std::filesystem::exists(userPrefsFile()));
  EditorTest::destroy(ed, root);
}

// An editor opens with what Common.prefs says (written by another plug-in): the tape font is used and its row selected.
void test_editor_opens_with_common_values() {
  Editor ed(g_ctl);
  ASSERT_TRUE(ed.tapeFont() == FairyTapes::Ui::TapeFontId::Zeyada);
  writeCommon("tapeFont=RockSalt\nsomeday=kept\n");
  EditorTest::reloadAppearanceOnOpen(ed);
  ASSERT_TRUE(ed.tapeFont() == FairyTapes::Ui::TapeFontId::RockSalt);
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
  ASSERT_TRUE(second.wearLevel() == FairyTapes::Ui::WearLevel::Light);
  EditorTest::changeSetting(first, kSetWear, 2);
  EditorTest::pollCommon(second);
  ASSERT_TRUE(second.wearLevel() == FairyTapes::Ui::WearLevel::Heavy && EditorTest::back(second)->selected(kSetWear) == 2);
  EditorTest::changeSetting(second, kSetNotes, 0);   // the second writes another row before the first has polled
  const FairyTapes::Ui::CommonPrefs c = FairyTapes::Ui::loadCommonPrefs(commonFile());
  ASSERT_TRUE(c.wear == FairyTapes::Ui::WearLevel::Heavy && !c.notesShown);
  EditorTest::pollCommon(first);
  ASSERT_TRUE(!EditorTest::common(first).notesShown && EditorTest::back(first)->selected(kSetNotes) == 0);
  ASSERT_TRUE(EditorTest::recallView(first) != nullptr && !EditorTest::recallView(first)->isVisible());
  EditorTest::changeSetting(first, kSetValuesFont, 0);   // the timer: a poll every kCommonPollTicks ticks
  for (int i = 0; i < 2 * Editor::kCommonPollTicks && second.handwrittenValues(); ++i) EditorTest::tick(second);
  ASSERT_TRUE(!second.handwrittenValues() && Editor::kCommonPollTicks == 33);
  EditorTest::destroy(first, rootA);
  EditorTest::destroy(second, rootB);
}

// Two plug-ins change different keys almost together: B writes, A has not polled since (its view of the file is stale) and
// writes another key. A's write changes only its own key, so B's choice stays in the file, and A shows it as soon as it
// has written. Two variants: wear and notes layer, then the tape font and the RECALL MARKS mode.
void test_stale_editor_does_not_overwrite_another_plugin_change() {
  using FairyTapes::Ui::loadCommonPrefs;
  {
    Editor a(g_ctl), b(g_ctl);
    EditorTest::changeSetting(b, kSetWear, 2);    // B: HEAVY
    EditorTest::changeSetting(a, kSetNotes, 0);   // A, not polled since B wrote
    ASSERT_TRUE(EditorTest::common(a).wear == FairyTapes::Ui::WearLevel::Heavy);   // shown at once: the file as written
    const FairyTapes::Ui::CommonPrefs c = loadCommonPrefs(commonFile());
    ASSERT_TRUE(c.wear == FairyTapes::Ui::WearLevel::Heavy && !c.notesShown);
    EditorTest::pollCommon(a);
    ASSERT_TRUE(a.wearLevel() == FairyTapes::Ui::WearLevel::Heavy && !EditorTest::common(a).notesShown);
  }
  resetCommon();
  {
    Editor a(g_ctl), b(g_ctl);
    EditorTest::changeSetting(b, kSetTapeFont, 1);     // B: Rock Salt
    EditorTest::changeSetting(a, kSetRecallMode, 1);   // A, not polled since B wrote
    ASSERT_TRUE(EditorTest::common(a).tapeFont == FairyTapes::Ui::TapeFontId::RockSalt);   // shown at once
    const FairyTapes::Ui::CommonPrefs c = loadCommonPrefs(commonFile());
    ASSERT_TRUE(c.tapeFont == FairyTapes::Ui::TapeFontId::RockSalt && c.recallMarks == FairyTapes::Ui::RecallMode::Manual);
    EditorTest::pollCommon(a);
    ASSERT_TRUE(a.tapeFont() == FairyTapes::Ui::TapeFontId::RockSalt &&
                EditorTest::common(a).recallMarks == FairyTapes::Ui::RecallMode::Manual);
  }
}

// The user deletes Common.prefs while an editor is open: the next poll gives the defaults.
void test_poll_applies_removal() {
  writeCommon("wear=Heavy\nnotes=Hide\n");
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  ASSERT_TRUE(ed.wearLevel() == FairyTapes::Ui::WearLevel::Heavy && !EditorTest::recallView(ed)->isVisible());
  resetCommon();
  EditorTest::pollCommon(ed);
  ASSERT_TRUE(ed.wearLevel() == FairyTapes::Ui::WearLevel::Light && EditorTest::back(ed)->selected(kSetWear) == 1);
  ASSERT_TRUE(EditorTest::recallView(ed)->isVisible());
  EditorTest::destroy(ed, root);
}

// RECALL MARKS on the back reads and writes Common.prefs: the instance decor is not touched (no project change) and the
// processor's next load uses the new mode; the decor's own mode never moves the row.
void test_recall_row_reads_common() {
  resetAll();
  writeCommon("recallMarks=Manual\n");
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  FairyTapes::Ui::BackView* back = EditorTest::back(ed);
  ASSERT_TRUE(back != nullptr && back->selected(kSetRecallMode) == 1);
  resetCommon();
  EditorTest::pollCommon(ed);
  ASSERT_TRUE(back->selected(kSetRecallMode) == 0);
  Decor d = g_ctl->decor();
  d.behaviour.recallMode = 1;   // an instance saved in MANUAL: the user's AUTO still decides
  g_ctl->editDecor(d);
  EditorTest::tick(ed);
  ASSERT_TRUE(back->selected(kSetRecallMode) == 0);
  const uint32_t revision = g_ctl->decorRevision();
  ASSERT_TRUE(chooseOption(back, kSetRecallMode, 1));
  ASSERT_TRUE(fileText(commonFile()).find("recallMarks=Manual") != std::string::npos && back->selected(kSetRecallMode) == 1);
  ASSERT_TRUE(g_ctl->decorRevision() == revision && g_ctl->decor().behaviour.recallMode == 1);   // the decor is not touched
  ASSERT_TRUE(FairyTapes::Ui::commonRecallMode() == FairyTapes::Ui::RecallMode::Manual);
  EditorTest::destroy(ed, root);
  resetCommon();
  resetAll();
}

// The preferences folder is not usable (here its parent is a file, so nothing can be written): the choice still applies to
// this editor, without an exception, and a poll does not take it back.
void test_unknown_folder_still_applies() {
  const auto blocker = g_prefsHome / "blocker";
  const RemoveOnExit cleanup(blocker);
  writePrefs(blocker, "a file, not a folder");
  const CommonPathOverride guard(blocker / "FairyTapes" / "Common.prefs");
  {
    Editor ed(g_ctl);
    auto root = EditorTest::buildSides(ed);
    EditorTest::changeSetting(ed, kSetWear, 2);
    ASSERT_TRUE(ed.wearLevel() == FairyTapes::Ui::WearLevel::Heavy && EditorTest::back(ed)->selected(kSetWear) == 2);
    EditorTest::pollCommon(ed);
    ASSERT_TRUE(ed.wearLevel() == FairyTapes::Ui::WearLevel::Heavy);
    EditorTest::changeSetting(ed, kSetRecallMode, 1);
    ASSERT_TRUE(EditorTest::back(ed)->selected(kSetRecallMode) == 1);
    EditorTest::destroy(ed, root);
  }
  // the model folders: nothing to read, nothing written, no exception
  const FairyTapes::Ui::ModelFolderStore store = modelFolderStore();
  ASSERT_TRUE(!store.load().has_value());
  store.save({"/models"});
  ASSERT_TRUE(!store.load().has_value());
}

// The NAM model folders live in Common.prefs, shared with the other plug-ins: saving them from the browser writes
// modelFolders=set and one modelFolder= line per folder there (never in Doggystyle.prefs), load gives them back, and without
// folders configured load says so (the browser proposes its defaults). A configured empty list is a choice too.
void test_model_folders_live_in_common() {
  std::filesystem::remove(userPrefsFile());
  const FairyTapes::Ui::ModelFolderStore store = modelFolderStore();
  ASSERT_TRUE(store.load && store.save);
  ASSERT_TRUE(!store.load().has_value());   // no file: not configured
  writeCommon("wear=Heavy\nsomeday=kept\n");
  ASSERT_TRUE(!store.load().has_value());   // a file without the folders: not configured either
  store.save({"/home/user/Models \xC3\xA8", "/second folder"});
  const std::string text = fileText(commonFile());
  ASSERT_TRUE(text.find("modelFolders=set\n") != std::string::npos);
  ASSERT_TRUE(text.find("modelFolder=/home/user/Models \xC3\xA8\n") != std::string::npos && text.find("modelFolder=/second folder\n") != std::string::npos);
  ASSERT_TRUE(text.find("wear=Heavy") != std::string::npos && text.find("someday=kept") != std::string::npos);   // the other lines stay
  const auto loaded = store.load();
  ASSERT_TRUE(loaded.has_value() && loaded->size() == 2 && (*loaded)[0] == "/home/user/Models \xC3\xA8" && (*loaded)[1] == "/second folder");
  ASSERT_TRUE(!std::filesystem::exists(userPrefsFile()));   // the plug-in's own file was never written
  const FairyTapes::Ui::CommonPrefs c = FairyTapes::Ui::loadCommonPrefs(commonFile());
  ASSERT_TRUE(c.modelFoldersConfigured && c.modelFolders == *loaded && c.wear == FairyTapes::Ui::WearLevel::Heavy);
  store.save({});   // the user removed every folder
  const auto none = store.load();
  ASSERT_TRUE(none.has_value() && none->empty());
  ASSERT_TRUE(fileText(commonFile()).find("modelFolders=set\n") != std::string::npos &&
              fileText(commonFile()).find("modelFolder=/") == std::string::npos);
}

// The store the browser saves through keeps each folder once (the first occurrence) and at most 64, and the largest list it
// accepts (64 folders of 4096 bytes) is read back whole; the rules are the shared library's, this goes through the store.
void test_model_folder_store_applies_cap_and_dedupe() {
  std::filesystem::remove(userPrefsFile());
  const FairyTapes::Ui::ModelFolderStore store = modelFolderStore();
  store.save({"/a", "/b", "/a", "/c", "/b"});
  auto loaded = store.load();
  ASSERT_TRUE(loaded.has_value() && *loaded == (std::vector<std::string>{"/a", "/b", "/c"}));
  const std::string text = fileText(commonFile());
  ASSERT_TRUE(text.find("modelFolder=/a\n") == text.rfind("modelFolder=/a\n"));   // written once, not only deduplicated on read

  std::vector<std::string> many;
  for (int i = 0; i < 70; ++i) {
    many.push_back("/m" + std::to_string(i));
    many.push_back("/m" + std::to_string(i));   // every folder twice: duplicates must not use up the 64 places
  }
  store.save(many);
  loaded = store.load();
  ASSERT_TRUE(loaded.has_value() && loaded->size() == FairyTapes::Ui::kMaxModelFolders);
  ASSERT_TRUE(loaded->front() == "/m0" && loaded->back() == "/m63");

  std::vector<std::string> biggest;   // 64 folders of exactly 4096 bytes: about 257 KiB, over the old file limit
  for (std::size_t i = 0; i < FairyTapes::Ui::kMaxModelFolders; ++i) {
    std::string f = "/" + std::to_string(1000 + i) + "_";
    f.resize(FairyTapes::Ui::kMaxFolderBytes, 'x');
    biggest.push_back(f);
  }
  store.save(biggest);
  loaded = store.load();
  ASSERT_TRUE(loaded.has_value() && *loaded == biggest);
  Editor ed(g_ctl);
  EditorTest::changeSetting(ed, kSetWear, 2);   // and another key written later keeps the whole list
  ASSERT_TRUE(store.load().value_or(std::vector<std::string>{}) == biggest);
}

// A change of the back (here WEAR, then the other rows) never loses the model folders, whether the editor read them or
// the browser saved them after: the write changes only the key of its row, over the file as it is now.
void test_changing_a_setting_keeps_the_folders() {
  const FairyTapes::Ui::ModelFolderStore store = modelFolderStore();
  store.save({"/a", "/b"});
  Editor ed(g_ctl);   // made with the folders already in the file
  auto root = EditorTest::buildSides(ed);
  FairyTapes::Ui::BackView* back = EditorTest::back(ed);
  ASSERT_TRUE(back != nullptr);
  ASSERT_TRUE(chooseOption(back, kSetWear, 2));
  FairyTapes::Ui::CommonPrefs c = FairyTapes::Ui::loadCommonPrefs(commonFile());
  ASSERT_TRUE(c.wear == FairyTapes::Ui::WearLevel::Heavy && c.modelFoldersConfigured && c.modelFolders == (std::vector<std::string>{"/a", "/b"}));
  store.save({"/c"});   // the browser, open from this editor, changes the list; the editor has not polled yet
  EditorTest::changeSetting(ed, kSetNotes, 0);
  EditorTest::changeSetting(ed, kSetTapeFont, 1);
  EditorTest::changeSetting(ed, kSetRecallMode, 1);
  EditorTest::changeSetting(ed, kSetValuesFont, 0);
  c = FairyTapes::Ui::loadCommonPrefs(commonFile());
  ASSERT_TRUE(c.modelFoldersConfigured && c.modelFolders == (std::vector<std::string>{"/c"}));   // the browser's list, not the old one
  ASSERT_TRUE(c.wear == FairyTapes::Ui::WearLevel::Heavy && !c.notesShown && c.tapeFont == FairyTapes::Ui::TapeFontId::RockSalt &&
              c.recallMarks == FairyTapes::Ui::RecallMode::Manual && !c.handwrittenValues);
  store.save({"/c", "/d"});   // and the other way round: a folder saved after the settings keeps them
  c = FairyTapes::Ui::loadCommonPrefs(commonFile());
  ASSERT_TRUE(c.modelFolders.size() == 2 && c.wear == FairyTapes::Ui::WearLevel::Heavy && !c.notesShown);
  EditorTest::destroy(ed, root);
}

// ---- Window ---------------------------------------------------------------------------------------------------------

// SIZE from the preferences and the host factor multiply; the editor made by the controller reads it; on the back a new
// SIZE asks the host. When the host refuses: the window keeps its size and zoom, the choice stays saved (the next editor
// opens with it) and is not asked again by another setting; a later request the host accepts goes through.
void test_size_rejected_by_host_keeps_window() {
  namespace fs = std::filesystem;
  writePrefs(userPrefsFile(), "size=125\n");
  {
    Steinberg::IPlugView* view = g_ctl->createView(Steinberg::Vst::ViewType::kEditor);
    ASSERT_TRUE(view != nullptr);
    Steinberg::ViewRect r{};
    ASSERT_TRUE(view->getSize(&r) == Steinberg::kResultOk && r.getWidth() == 1250 && r.getHeight() == 588);
    ASSERT_TRUE(view->release() == 0);
  }
  std::filesystem::remove(userPrefsFile());
  const fs::path dir = g_prefsHome / "dg_size_refused";
  const fs::path file = dir / "FairyTapes" / "Doggystyle.prefs";
  fs::remove_all(dir);
  writePrefs(file, "size=90\n");
  FakePlugFrame host;
  host.accept = false;
  {
    Editor ed(g_ctl);
    EditorTest::loadAppearance(ed, file);
    ASSERT_TRUE(windowOf(ed).getWidth() == 900 && windowOf(ed).getHeight() == 423);
    ASSERT_TRUE(ed.setContentScaleFactor(2.0f) == Steinberg::kResultTrue);   // not shown yet: nothing to ask
    ASSERT_TRUE(windowOf(ed).getWidth() == 1800 && windowOf(ed).getHeight() == 846);
    ASSERT_TRUE(ed.setContentScaleFactor(1.0f) == Steinberg::kResultTrue);
    ASSERT_TRUE(EditorTest::setPlugFrame(ed, &host) == Steinberg::kResultTrue);
    auto root = EditorTest::buildSides(ed);
    VSTGUI::CFrame* frame = EditorTest::frame(ed);
    ASSERT_TRUE(frame != nullptr && std::fabs(frame->getTransform().m11 - 0.9) < 1e-9);   // SIZE 90 %
    FairyTapes::Ui::BackView* back = EditorTest::back(ed);
    ASSERT_TRUE(back != nullptr && back->selected(kSetSize) == 1);
    ASSERT_TRUE(chooseOption(back, kSetSize, 3));   // 125 %: the host says no
    ASSERT_TRUE(host.requests.size() == 1 && host.requests[0].getWidth() == 1250 && host.requests[0].getHeight() == 588);
    ASSERT_TRUE(windowOf(ed).getWidth() == 900 && windowOf(ed).getHeight() == 423);
    Steinberg::ViewRect asked{};
    ASSERT_TRUE(ed.checkSizeConstraint(&asked) == Steinberg::kResultTrue && asked.getWidth() == 900 && asked.getHeight() == 423);
    ASSERT_TRUE(std::fabs(frame->getTransform().m11 - 0.9) < 1e-9);
    ASSERT_TRUE(EditorTest::appliedSize(ed) == EditorSize::S90);
    ASSERT_TRUE(EditorTest::prefs(ed).size == EditorSize::S125 && back->selected(kSetSize) == 3);   // the choice stands
    ASSERT_TRUE(loadPrefs(file).size == EditorSize::S125);
    EditorTest::tick(ed);
    ASSERT_TRUE(chooseOption(back, kSetWear, back->selected(kSetWear) == 0 ? 1 : 0));   // another setting: not asked again
    ASSERT_TRUE(host.requests.size() == 1 && loadPrefs(file).size == EditorSize::S125);
    Editor next(g_ctl);   // the next editor opens with the saved size
    EditorTest::loadAppearance(next, file);
    ASSERT_TRUE(windowOf(next).getWidth() == 1250 && EditorTest::appliedSize(next) == EditorSize::S125);
    host.accept = true;
    ASSERT_TRUE(chooseOption(back, kSetSize, 2));   // 100 %, accepted
    ASSERT_TRUE(host.requests.size() == 2 && host.requests[1].getWidth() == 1000);
    ASSERT_TRUE(windowOf(ed).getWidth() == 1000 && std::fabs(frame->getTransform().m11 - 1.0) < 1e-9 && loadPrefs(file).size == EditorSize::S100);
    EditorTest::destroy(ed, root);
    ASSERT_TRUE(EditorTest::frame(ed) == nullptr);
    ASSERT_TRUE(EditorTest::setPlugFrame(ed, nullptr) == Steinberg::kResultTrue);
  }
  ASSERT_TRUE(host.refs == 0);
  // open() reads the common preferences (Wear, the fonts) again but never SIZE
  {
    resetCommon();
    Editor ed(g_ctl);
    ASSERT_TRUE(windowOf(ed).getWidth() == 1000);
    writePrefs(userPrefsFile(), "size=75\n");
    writeCommon("wear=Heavy\n");
    EditorTest::reloadAppearanceOnOpen(ed);
    std::filesystem::remove(userPrefsFile());
    ASSERT_TRUE(windowOf(ed).getWidth() == 1000 && EditorTest::appliedSize(ed) == EditorSize::S100);
    ASSERT_TRUE(ed.wearLevel() == WearLevel::Heavy);
  }
  std::error_code ec;
  fs::remove_all(dir, ec);
}

// ---- Text fields ----------------------------------------------------------------------------------------------------

// A click on a tape opens a field that stops at 14 characters; of 40 typed characters the first 14 are kept and stored as
// printable ASCII through one editDecor; Escape stores nothing.
void test_tape_field_stops_at_14_chars() {
  resetAll();
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  ed.setWearLevel(WearLevel::Heavy);
  ASSERT_TRUE(!EditorTest::tapes(ed).empty());
  TapeView* tape = EditorTest::tapes(ed)[0];
  const int slot = tape->slot();
  VSTGUI::CPoint at = tape->tapeRect().getCenter();
  const uint32_t rev0 = g_ctl->decorRevision();
  ASSERT_TRUE(tape->onMouseDown(at, VSTGUI::CButtonState(VSTGUI::kLButton)) == VSTGUI::kMouseEventHandled);
  VSTGUI::CTextEdit* field = EditorTest::tapeEdit(ed);
  ASSERT_TRUE(field != nullptr && EditorTest::front(ed)->isChild(field));
  const std::string typed = "  Kick room \xC3\xA9 take 3 - keep it, sure!!!!";
  auto* limited = dynamic_cast<FairyTapes::Ui::LimitedTextEdit*>(field);
  ASSERT_TRUE(limited != nullptr && limited->maxChars() == 14 && FairyTapes::Ui::kTapeTextMaxChars == 14);
  field->setText(typed.c_str());
  const std::string kept = FairyTapes::Ui::utf8Prefix(typed, 14);
  ASSERT_TRUE(field->getText() == kept.c_str());
  ed.valueChanged(field);   // Enter
  EditorTest::closeTapeEdit(ed, true);
  ASSERT_TRUE(EditorTest::tapeEdit(ed) == nullptr && !EditorTest::front(ed)->isChild(field));
  ASSERT_TRUE(g_ctl->decorRevision() == rev0 + 1);   // one editDecor
  const std::string stored = tapeTextFor(g_ctl->decor(), slot);
  ASSERT_TRUE(stored == sanitizeTapeText(kept) && !stored.empty() && stored.size() <= 14);
  for (char c : stored) ASSERT_TRUE(c >= 0x20 && c <= 0x7E);
  ASSERT_TRUE(tape->text() == stored);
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
  Decor d = g_ctl->decor();
  d.tapeTexts.clear();
  g_ctl->editDecor(d);
  ed.setWearLevel(WearLevel::Light);
  EditorTest::destroy(ed, root);
}

// A click on the value under a knob opens a field with the number; what is typed goes through the controller's own
// parsing (getParamValueByString) as one begin / perform / end; a text that is not a number is ignored.
void test_typed_value_goes_through_the_controller() {
  resetAll();
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  EditCounter host;
  g_ctl->setComponentHandler(&host);
  auto* knob = dynamic_cast<FairyTapes::Ui::RackKnob*>(EditorTest::control(ed, kInput));
  ASSERT_TRUE(knob != nullptr && knob->onValueClick);
  auto open = [&]() {
    VSTGUI::CPoint at = knob->valueArea().getCenter();
    knob->onMouseDown(at, VSTGUI::CButtonState(VSTGUI::kLButton));
    return EditorTest::valueEdit(ed);
  };
  VSTGUI::CTextEdit* field = open();
  ASSERT_TRUE(field != nullptr && EditorTest::front(ed)->isChild(field) && field->getText() == "0.0");
  ASSERT_TRUE(host.total() == 0 && open() == field);   // no drag, one field at a time
  field->setText("+6");
  ed.valueChanged(field);
  EditorTest::closeValueEdit(ed, true);
  ASSERT_TRUE(EditorTest::valueEdit(ed) == nullptr && !EditorTest::front(ed)->isChild(field));
  ASSERT_TRUE(near(g_ctl->getParamNormalized(kInput), 0.75) && near(knob->getValueNormalized(), 0.75));
  ASSERT_TRUE(host.begins == 1 && host.performs == 1 && host.ends == 1 && EditorTest::silkValue(ed, kInput) == "+6.0 dB");
  field = open();
  ASSERT_TRUE(field != nullptr && field->getText() == "+6.0");
  field->setText("loud");
  ed.valueChanged(field);
  EditorTest::closeValueEdit(ed, true);
  ASSERT_TRUE(near(g_ctl->getParamNormalized(kInput), 0.75) && host.total() == 3);
  auto* hp = dynamic_cast<FairyTapes::Ui::RackKnob*>(EditorTest::control(ed, kDetectorHp));
  VSTGUI::CPoint hpAt = hp->valueArea().getCenter();
  hp->onMouseDown(hpAt, VSTGUI::CButtonState(VSTGUI::kLButton));
  field = EditorTest::valueEdit(ed);
  ASSERT_TRUE(field != nullptr && field->getText().getString() == panelValueText(kDetectorHp, defaultOf(kDetectorHp)).substr(0, panelValueText(kDetectorHp, defaultOf(kDetectorHp)).find(' ')));
  field->setText("100");
  ed.valueChanged(field);
  EditorTest::closeValueEdit(ed, true);
  ASSERT_TRUE(near(detectorHpHzFromNorm(g_ctl->getParamNormalized(kDetectorHp)), 100.0, 1e-6) && EditorTest::silkValue(ed, kDetectorHp) == "100 Hz");
  g_ctl->setComponentHandler(nullptr);
  resetAll();
  EditorTest::destroy(ed, root);
}

// ---- Wheel ----------------------------------------------------------------------------------------------------------

// The mouse wheel through both sides of the panel, as the frame sends it: every knob moves kWheelStep per notch (Shift a
// tenth), each notch one host edit, under BYPASS too; the Slap Ratio steps one face per notch (up = the face above, as the
// preview), stops at the ends without an empty gesture.
void test_wheel_moves_knob_and_steps_ratio() {
  std::filesystem::remove(userPrefsFile());
  resetAll();
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  EditCounter host;
  g_ctl->setComponentHandler(&host);
  auto wheelAt = [&](VSTGUI::CPoint at, double notches, bool shift) {
    VSTGUI::MouseWheelEvent e;
    e.mousePosition = at;
    e.deltaY = notches;
    if (shift) e.modifiers.add(VSTGUI::ModifierKey::Shift);
    root->dispatchEvent(e);
    return e.consumed;
  };
  int knobs = 0;
  for (const bool bypass : {false, true}) {
    g_ctl->setParamNormalized(kBypass, bypass ? 1.0 : 0.0);
    for (const ControlSpec& c : kControls) {
      if (c.kind != Kind::Knob) continue;
      auto* knob = dynamic_cast<FairyTapes::Ui::RackKnob*>(EditorTest::control(ed, c.id));
      ASSERT_TRUE(knob != nullptr);
      g_ctl->setParamNormalized(c.id, 0.5);
      EditorTest::tick(ed);
      ASSERT_TRUE(knob->isDimmed() == dimmedBy(c.id, bypass, namInFromParam(g_ctl->getParamNormalized(kNamBypass))));
      if (!bypass) ++knobs;
      host.reset();
      if (!wheelAt(knob->center(), 1, false)) std::fprintf(stderr, "  knob %u: the wheel did not reach it\n", (unsigned)c.id);
      ASSERT_TRUE(host.begins == 1 && host.performs == 1 && host.ends == 1 && host.lastId == c.id);
      ASSERT_TRUE(near(g_ctl->getParamNormalized(c.id), 0.5 + FairyTapes::Ui::kWheelStep));
      ASSERT_TRUE(wheelAt(knob->center(), -1, true));
      ASSERT_TRUE(near(g_ctl->getParamNormalized(c.id), 0.5 + FairyTapes::Ui::kWheelStep * (1.0 - FairyTapes::Ui::kFineDragFactor)));
    }
  }
  ASSERT_TRUE(knobs == 12);
  g_ctl->setParamNormalized(kBypass, 0.0);
  auto* ratio = dynamic_cast<FairyTapes::Ui::RackLitChoice*>(EditorTest::control(ed, kSlapRatio));
  ASSERT_TRUE(ratio != nullptr);
  g_ctl->setParamNormalized(kSlapRatio, kDefaultSlapRatio);
  EditorTest::tick(ed);
  const VSTGUI::CPoint over = ratio->faceRect(4).getCenter();   // anywhere over the stack
  host.reset();
  ASSERT_TRUE(wheelAt(over, 1, false));   // up: the face above (8)
  ASSERT_TRUE(host.begins == 1 && host.performs == 1 && host.ends == 1 && host.lastId == kSlapRatio);
  ASSERT_TRUE(slapRatioIndexFromNorm(g_ctl->getParamNormalized(kSlapRatio)) == 1 && ratio->selectedIndex() == 1);
  ASSERT_TRUE(EditorTest::silkValue(ed, kSlapRatio) == "8");
  ASSERT_TRUE(wheelAt(over, -1, false) && wheelAt(over, -1, false));   // down twice: 20
  ASSERT_TRUE(ratio->selectedIndex() == 3 && host.performs == 3);
  ASSERT_TRUE(wheelAt(over, -0.5, false) && host.performs == 3);   // half a notch: nothing yet
  ASSERT_TRUE(wheelAt(over, -0.5, false) && ratio->selectedIndex() == 4 && host.performs == 4);   // the other half: All
  ASSERT_TRUE(wheelAt(over, -1, false) && host.performs == 4 && ratio->selectedIndex() == 4);   // at the end: no empty gesture
  g_ctl->setComponentHandler(nullptr);
  resetAll();
  EditorTest::destroy(ed, root);
}

// ---- Parameters the host sees --------------------------------------------------------------------------------------

// The display parameters are hidden and never automatable (the clear trigger the only writable one); the editor binds no
// control to them.
void test_hidden_params_not_automatable() {
  int display = 0;
  for (Steinberg::int32 i = 0; i < g_ctl->getParameterCount(); ++i) {
    Steinberg::Vst::ParameterInfo info{};
    ASSERT_TRUE(g_ctl->getParameterInfo(i, info) == Steinberg::kResultOk);
    if (info.id < kNumParams) {
      ASSERT_TRUE((info.flags & Steinberg::Vst::ParameterInfo::kCanAutomate) != 0 && (info.flags & Steinberg::Vst::ParameterInfo::kIsHidden) == 0);
      continue;
    }
    ++display;
    ASSERT_TRUE(info.id >= kMeterBase && info.id < kNumDisplayIDs);
    ASSERT_TRUE((info.flags & Steinberg::Vst::ParameterInfo::kIsHidden) != 0);
    ASSERT_TRUE((info.flags & Steinberg::Vst::ParameterInfo::kCanAutomate) == 0);
    ASSERT_TRUE(((info.flags & Steinberg::Vst::ParameterInfo::kIsReadOnly) != 0) == (info.id != kClearClips));
  }
  ASSERT_TRUE(display == static_cast<int>(kNumDisplayIDs - kMeterBase));
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  bool bound = false;
  EditorTest::front(ed)->forEachChild([&](VSTGUI::CView* v) {
    if (auto* c = dynamic_cast<VSTGUI::CControl*>(v)) bound = bound || c->getTag() >= static_cast<int32_t>(kMeterBase);
  });
  ASSERT_TRUE(!bound);
  EditorTest::destroy(ed, root);
}

// The panel readout (layout.h panelValueText: the panel's own text, with units) and the host's string (the controller's
// parameters, without units) say the same number for every knob at every value, and the Slap Ratio the same name: the
// numbers come from the same mappings (params.h); this pins that they never drift apart.
void test_panel_value_text_matches_controller() {
  int checked = 0;
  for (const ControlSpec& c : kControls) {
    if (c.kind == Kind::Toggle) continue;
    for (int k = 0; k <= 40; ++k) {
      const double n = k / 40.0;
      Steinberg::Vst::String128 s{};
      ASSERT_TRUE(g_ctl->getParamStringByValue(c.id, n, s) == Steinberg::kResultOk);
      std::string host;
      for (int i = 0; i < 127 && s[i]; ++i) host.push_back(static_cast<char>(s[i]));
      const std::string panel = panelValueText(c.id, n);
      if (c.kind == Kind::LitChoice) {
        ASSERT_TRUE(host == panel);
      } else {
        const std::string number = panel.substr(0, panel.find(' '));
        const double a = std::strtod(number.c_str(), nullptr), b = std::strtod(host.c_str(), nullptr);
        if (!near(a, b, 1e-9)) std::fprintf(stderr, "  param %u at %.3f: panel \"%s\" host \"%s\"\n", (unsigned)c.id, n, panel.c_str(), host.c_str());
        ASSERT_TRUE(near(a, b, 1e-9));
      }
      ++checked;
    }
  }
  ASSERT_TRUE(checked == 13 * 41);
}

// SETTINGS: every label (13 px) and hint (10 px, bold Arial as BackView draws them) ends before its row's control.
void test_settings_text_fits_the_label_column() {
  const auto content = backContent(FairyTapes::Ui::CommonPrefs{}, Prefs{});
  auto ctx = VSTGUI::COffscreenContext::create(VSTGUI::CPoint(100, 100), 1.0);
  ASSERT_TRUE(ctx != nullptr);
  ctx->beginDraw();
  bool fits = true;
  for (std::size_t i = 0; i < content.items.size(); ++i) {
    const auto& it = content.items[i];
    const double x0 = FairyTapes::Ui::labelX(it.column, kBackLayout);
    const auto box = FairyTapes::Ui::itemControlBox(it, FairyTapes::Ui::itemRow(content.items, i), kBackLayout);
    ctx->setFont(VSTGUI::makeOwned<VSTGUI::CFontDesc>("Arial", 13, VSTGUI::kBoldFace));
    const double label = ctx->getStringWidth(it.label.c_str());
    ctx->setFont(VSTGUI::makeOwned<VSTGUI::CFontDesc>("Arial", 10, VSTGUI::kBoldFace));
    const double hint = it.hint.empty() ? 0.0 : ctx->getStringWidth(it.hint.c_str());
    if (x0 + std::max(label, hint) + 6 > box.x) {
      std::fprintf(stderr, "  %s: label %.0f px, hint \"%s\" %.0f px, room %.0f px\n", it.label.c_str(), label, it.hint.c_str(), hint,
                   box.x - x0 - 6);
      fits = false;
    }
  }
  // every NOTES line (12 px bold) inside the NOTES box, with the label inset on both sides
  ctx->setFont(VSTGUI::makeOwned<VSTGUI::CFontDesc>("Arial", 12, VSTGUI::kBoldFace));
  for (const std::string& note : content.notes) {
    const double room = kBackLayout.notes.w - 2 * FairyTapes::Ui::Back::kLabelInset, w = ctx->getStringWidth(note.c_str());
    if (w > room) {
      std::fprintf(stderr, "  note %.0f px, room %.0f px: %s\n", w, room, note.c_str());
      fits = false;
    }
  }
  ctx->endDraw();
  ASSERT_TRUE(fits);
}

// The overlong-path error says which model still plays ("<name> kept") from the controller (keptModelName: the model
// loaded when the refusal came), not from what an editor saw: the same editor closed and opened again, and a new editor (a
// host makes one per opening), show it too. After a failed load nothing is kept.
void test_strip_kept_name_survives_reopen() {
  resetAll();
  writeCommon("modelFolders=set\n");
  g_ctl->requestModelLoad("/models/amp.nam");   // no peer: the path is remembered
  sendStatus(ModelStatus{2, "amp.nam", "", false});
  {
    Editor ed(g_ctl);
    auto root = EditorTest::buildSides(ed);
    EditorTest::tick(ed);
    ASSERT_TRUE(EditorTest::strip(ed)->kind() == ModelStrip::Kind::Loaded);
    EditorTest::destroy(ed, root);
  }
  g_ctl->requestModelLoad(std::string(kMaxMessageString + 1, 'a'));   // refused while no editor is open
  ASSERT_TRUE(g_ctl->modelState() == 3 && g_ctl->modelPath() == "/models/amp.nam");
  {
    Editor ed(g_ctl);   // opened after the refusal: it never saw the model loaded
    auto root = EditorTest::buildSides(ed);
    EditorTest::tick(ed);
    ASSERT_TRUE(EditorTest::strip(ed)->kind() == ModelStrip::Kind::Error && EditorTest::strip(ed)->shownText() == "amp kept");
    EditorTest::destroy(ed, root);
    root = EditorTest::buildSides(ed);   // the same editor closed and opened again
    EditorTest::tick(ed);
    ASSERT_TRUE(EditorTest::strip(ed)->kind() == ModelStrip::Kind::Error && EditorTest::strip(ed)->shownText() == "amp kept");
    EditorTest::destroy(ed, root);
  }
  // the model of modelPath() had failed to load: a refusal then says nothing is kept, in an open editor and after a reopen
  g_ctl->requestModelLoad("/models/missing.nam");
  sendStatus(ModelStatus{3, "", "File not found", false});
  g_ctl->requestModelLoad(std::string(kMaxMessageString + 1, 'a'));
  {
    Editor ed(g_ctl);
    auto root = EditorTest::buildSides(ed);
    EditorTest::tick(ed);
    ASSERT_TRUE(EditorTest::strip(ed)->kind() == ModelStrip::Kind::Error && EditorTest::strip(ed)->shownText() == "Path too long");
    EditorTest::destroy(ed, root);
  }
  g_ctl->requestModelLoad("");
  sendStatus(ModelStatus{0, "", "", false});
  resetCommon();
  resetAll();
}

// The real close() after the real open() steps (without the platform window): the UI timer is stopped and gone, the
// parameters are no longer watched (a host change flags nothing), the frame and the model browser are gone, and a browser
// closed from inside its own handler just before does not close the next one on the next opening.
void test_real_close_releases_timer_watchers_and_browser() {
  resetAll();
  writeCommon("modelFolders=set\n");
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  ASSERT_TRUE(g_runLoop->timers() == 1 && EditorTest::hasTimer(ed) && EditorTest::watching(ed));
  EditorTest::openBrowser(ed);   // as the strip opens it while NAM is available
  FairyTapes::Ui::ModelBrowser* browser = EditorTest::browser(ed);
  ASSERT_TRUE(browser != nullptr);
  browser->onClose();   // CANCEL pressed: removed on the next timer run, but the editor closes first
  EditorTest::destroy(ed, root);
  ASSERT_TRUE(g_runLoop->timers() == 0 && !EditorTest::hasTimer(ed));
  ASSERT_TRUE(!EditorTest::watching(ed) && EditorTest::frame(ed) == nullptr && EditorTest::browser(ed) == nullptr);
  g_ctl->setParamNormalized(kMix, 0.25);   // a host change after the close
  ASSERT_TRUE(EditorTest::pendingParams(ed) == 0);
  ASSERT_TRUE(FairyTapes::Ui::ModelScan::liveThreads() == 0);
  // opened again: the browser it opens stays open over the timer runs
  root = EditorTest::buildSides(ed);
  EditorTest::openBrowser(ed);
  ASSERT_TRUE(EditorTest::browser(ed) != nullptr);
  EditorTest::tick(ed);
  EditorTest::tick(ed);
  ASSERT_TRUE(EditorTest::browser(ed) != nullptr && EditorTest::frame(ed)->isChild(EditorTest::browser(ed)));
  EditorTest::destroy(ed, root);
  ASSERT_TRUE(g_runLoop->timers() == 0);
  // the real open() without a window to open in: it fails and closes again, nothing left behind
  ASSERT_TRUE(!ed.open(nullptr, VSTGUI::PlatformType::kDefaultNative));
  ASSERT_TRUE(EditorTest::frame(ed) == nullptr && !EditorTest::hasTimer(ed) && !EditorTest::watching(ed) && g_runLoop->timers() == 0);
  resetCommon();
  resetAll();
}

// A large model folder still being scanned when the browser goes (LOAD, CANCEL, the editor closed): the browser waits for
// its scan thread, which stops at the next entry, so it goes quickly and no thread runs the module's code afterwards.
void test_browser_gone_mid_scan_leaves_no_thread() {
  namespace fs = std::filesystem;
  const fs::path tree = g_prefsHome / "big_model_tree";
  for (int d = 0; d < 150; ++d) {
    const fs::path dir = tree / ("d" + std::to_string(d));
    fs::create_directories(dir);
    for (int f = 0; f < 200; ++f) std::ofstream(dir / ("f" + std::to_string(f) + (f % 40 == 0 ? ".nam" : ".txt")));
  }
  using Clock = std::chrono::steady_clock;
  FairyTapes::Ui::ModelFolderStore store;
  store.load = [tree]() -> std::optional<std::vector<std::string>> { return std::vector<std::string>{tree.string()}; };
  for (int round = 0; round < 3; ++round) {
    auto* browser = new FairyTapes::Ui::ModelBrowser(VSTGUI::CRect(0, 0, Editor::kWidth, Editor::kHeight), "", store);
    ASSERT_TRUE(FairyTapes::Ui::ModelScan::liveThreads() == 1);
    const auto t0 = Clock::now();
    browser->forget();
    const double ms = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
    ASSERT_TRUE(FairyTapes::Ui::ModelScan::liveThreads() == 0);
    ASSERT_TRUE(ms < 250.0);
  }
  // the same through the editor: the browser open over a scan, then the editor closed
  writeCommon("modelFolders=set\nmodelFolder=" + tree.string() + "\n");
  {
    Editor ed(g_ctl);
    auto root = EditorTest::buildSides(ed);
    EditorTest::openBrowser(ed);   // as the strip opens it while NAM is available
    ASSERT_TRUE(EditorTest::browser(ed) != nullptr && FairyTapes::Ui::ModelScan::liveThreads() == 1);
    EditorTest::destroy(ed, root);
    ASSERT_TRUE(FairyTapes::Ui::ModelScan::liveThreads() == 0);
  }
  resetCommon();
  std::error_code ec;
  fs::remove_all(tree, ec);
}

} // namespace

int main() {
  char scratch[] = "/tmp/doggystyle_editor_XXXXXX";
  if (!mkdtemp(scratch)) {
    std::fprintf(stderr, "mkdtemp failed\n");
    return 1;
  }
  g_prefsHome = scratch;
  setenv("XDG_CONFIG_HOME", scratch, 1);
  VSTGUI::init(nullptr);
#if SMTG_OS_LINUX
  auto runLoop = VSTGUI::makeOwned<TimerOnlyRunLoop>();
  g_runLoop = runLoop.get();
  if (auto* lf = VSTGUI::getPlatformFactory().asLinuxFactory()) {
    lf->setResourcePath("/nonexistent/");   // no grain tile
    lf->setRunLoop(runLoop);                // the editor's UI timer registers here
  }
#endif
  Controller ctl;
  ctl.initialize(nullptr);
  {
    Decor d;
    d.seed = 0x51u;   // a fixed instance seed
    ctl.editDecor(d);
  }
  g_ctl = &ctl;
  RUN_TEST(test_every_param_bound_to_one_control);
  RUN_TEST(test_controls_follow_host_values);
  RUN_TEST(test_user_edit_calls_begin_perform_end);
  RUN_TEST(test_slap_ratio_faces_follow_steps);
  RUN_TEST(test_nam_in_is_inverse_of_nam_bypass);
  RUN_TEST(test_nam_in_is_inert);
  RUN_TEST(test_meters_follow_display_params);
  RUN_TEST(test_stale_display_goes_neutral_and_recovers);
  RUN_TEST(test_bypass_dims_all_but_bypass_and_io_meters);
  RUN_TEST(test_clip_click_sends_clear);
  RUN_TEST(test_model_strip_states);
  RUN_TEST(test_open_close_refcounts_clean);
  RUN_TEST(test_wear_level_and_seed_change_marks);
  RUN_TEST(test_recall_marks_and_mark_now);
  RUN_TEST(test_load_uses_common_recall_mode);
  RUN_TEST(test_get_state_writes_common_recall_mode);
  RUN_TEST(test_controller_marks_at_project_load);
  RUN_TEST(test_wear_change_writes_common_file);
  RUN_TEST(test_editor_opens_with_common_values);
  RUN_TEST(test_editor_follows_the_file);
  RUN_TEST(test_stale_editor_does_not_overwrite_another_plugin_change);
  RUN_TEST(test_poll_applies_removal);
  RUN_TEST(test_recall_row_reads_common);
  RUN_TEST(test_unknown_folder_still_applies);
  RUN_TEST(test_model_folders_live_in_common);
  RUN_TEST(test_model_folder_store_applies_cap_and_dedupe);
  RUN_TEST(test_changing_a_setting_keeps_the_folders);
  RUN_TEST(test_size_rejected_by_host_keeps_window);
  RUN_TEST(test_tape_field_stops_at_14_chars);
  RUN_TEST(test_typed_value_goes_through_the_controller);
  RUN_TEST(test_wheel_moves_knob_and_steps_ratio);
  RUN_TEST(test_hidden_params_not_automatable);
  RUN_TEST(test_panel_value_text_matches_controller);
  RUN_TEST(test_settings_text_fits_the_label_column);
  RUN_TEST(test_strip_kept_name_survives_reopen);
  RUN_TEST(test_real_close_releases_timer_watchers_and_browser);
  RUN_TEST(test_browser_gone_mid_scan_leaves_no_thread);
  ctl.terminate();
  g_ctl = nullptr;
#if SMTG_OS_LINUX
  if (auto* lf = VSTGUI::getPlatformFactory().asLinuxFactory()) lf->setRunLoop(nullptr);
  g_runLoop = nullptr;
#endif
  VSTGUI::exit();
  std::error_code ec;
  std::filesystem::remove_all(g_prefsHome, ec);
  std::printf("doggystyle_editor_tests: %d passed, %d failed\n", g_passed, g_failed);
  return g_failed ? 1 : 0;
}
