// Developer tool: draws the Hotline editor offscreen into a PNG, no host or window needed.
//   hotline_render out.png [bypass] [characterin=off] [device=<0..5>] [mono] [meters] [clips] [no-grain]
//                  [wear=off|light|heavy] [seed=<N>] [tape<slot>=<text>] [screw<i>=<degrees>] [tapefont=<0..2>]
//                  [back=settings|devices|routing|credits] [flip=<0..1>] [set=<key>:<index>] [size=75|90|100|125]
//                  [recall] [moved] [recall-mode=auto|manual] [notes=hide|show]
// set= applies a SETTINGS choice (1 = WEAR 0..2, 2 = TAPE FONT 0..2, 3 = VALUES FONT 0..1, 4 = SIZE 0..3, 5 = NOTES LAYER
// 0..1, 6 = RECALL MARKS 0..1) as a click on the back would, which also writes the preferences: the common ones go to a
// Common.prefs in a scratch folder of its own under the system temporary folder, removed when the tool ends (the tool
// never reads, migrates or writes the user's Common.prefs), SIZE goes to the plug-in's own Hotline.prefs: point
// XDG_CONFIG_HOME at a scratch folder when using set=4.
// recall sets the recall marks at the current values (MARK NOW, stored in the decor); moved then turns DRIVE, TONE, MORPH
// and MIX away from them, so their blue pen marks show (use after recall). recall-mode= and notes= are the RECALL MARKS
// and NOTES LAYER common preferences (HIDE hides the marks): in-memory overrides, the file is not written, and the SETTINGS
// tab shows them as well as the front. The tool prints the marks shown.
// size= picks the SIZE of the window (default 100 %): the PNG is drawn through the editor's frame zoom (1000 x 470 times
// SIZE), as the window shows it.
// back= draws the back of the panel on that tab instead of the front; flip=<p> draws the turn from the front to the back
// (on the tab given by back=, SETTINGS by default) at progress p.
// The wear level, tape font, notes layer and recall mode come from the options (default Light, Zeyada, show, auto), never from
// the user's preferences files; the seed, screw rotations and tape texts go through the controller's decor, as an editor edit would.
// Used to check the look of the code-drawn GUI against docs/mockups/hotline_rack.html on a machine without a host.
#include "controller.h"
#include "state.h"
#include "ui/back_settings.h"
#include "ui/editor.h"
#include "ui/tapes.h"

#include "fairy_ui/back_view.h"
#include "fairy_ui/flip_view.h"

#include "fairy_ui/meters.h"
#include "fairy_ui/rack_controls.h"
#include "fairy_ui/recall_marks_view.h"
#include "fairy_ui/silkscreen_view.h"

#include "pluginterfaces/base/ipluginbase.h"
#include "vstgui/lib/cbitmap.h"
#include "vstgui/lib/cdrawcontext.h"
#include "vstgui/lib/cgraphicstransform.h"
#include "vstgui/lib/coffscreencontext.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/lib/platform/platformfactory.h"
#include "vstgui/lib/vstguiinit.h"
#if SMTG_OS_LINUX
#include "vstgui/lib/platform/linux/linuxfactory.h"
#endif

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <system_error>

// The SDK's VSTGUI init hook asks the module for its factory; there is none in this tool.
extern "C" Steinberg::IPluginFactory* GetPluginFactory() { return nullptr; }
void* moduleHandle = nullptr;   // normally set by the platform module entry point

namespace {
// A folder of its own under the system temporary folder for the picture's Common.prefs (nothing is there when the tool
// starts, so the defaults are drawn and nothing is migrated); removed with what set= wrote in it when main() returns.
struct ScratchCommonFolder {
  std::filesystem::path dir;
  ScratchCommonFolder() {
    std::error_code ec;
    dir = std::filesystem::temp_directory_path(ec);
    if (ec) dir.clear();   // unknown: a folder of that name in the current one
    dir /= "hotline_render_" + std::to_string(std::random_device{}()) + "_" + std::to_string(std::random_device{}());
  }
  ~ScratchCommonFolder() {
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
  }
  ScratchCommonFolder(const ScratchCommonFolder&) = delete;
  ScratchCommonFolder& operator=(const ScratchCommonFolder&) = delete;
};
} // namespace

namespace FairyTapes::Hotline::Ui {

struct EditorPreview {
  struct Options {
    int back = -1;       // tab of the back to draw (index into the tabs), -1: the front
    double flip = -1;    // >= 0: the turn from the front to the back at this progress
    int setKey = 0, setIndex = 0;   // set=<key>:<index>: a choice made on the SETTINGS tab (writes the preferences file!)
    int size = -1;                  // -1: 100 %, else EditorSize
    int notes = -1;                 // -1: the default (show), 0 = hide, 1 = show
    int recallMode = -1;            // -1: the default (auto), 0 = auto, 1 = manual
  };

  static VSTGUI::SharedPointer<VSTGUI::CBitmap> snap(VSTGUI::CView* v) {
    auto ctx = VSTGUI::COffscreenContext::create(VSTGUI::CPoint(Editor::kWidth, Editor::kHeight), 1.0);
    if (!ctx) return nullptr;
    ctx->beginDraw();
    v->draw(ctx);
    ctx->endDraw();
    return VSTGUI::SharedPointer<VSTGUI::CBitmap>(ctx->getBitmap());
  }

  static bool render(Steinberg::Vst::EditController& ctl, const char* path, FairyTapes::Ui::WearLevel wear,
                     FairyTapes::Ui::TapeFontId font, const Options& opt) {
    Editor ed(&ctl);
    ed.loadAppearance({});          // the defaults, never the user's file (the constructor read it for SIZE)
    try {
      ed.prefsFile_ = prefsPath();  // where set= writes SIZE, as a click on the back
    } catch (...) {
    }
    // The common preferences: the defaults with the options on top, never the user's Common.prefs (main() points the
    // constructor's read at a missing scratch path; commonFile_ stays where set= writes). The front reads wearLevel_, tapeFont_ and common_, the back is built from
    // common_, so every override reaches both.
    FairyTapes::Ui::CommonPrefs common;
    common.wear = wear;
    common.tapeFont = font;
    if (opt.notes >= 0) common.notesShown = opt.notes == 1;
    if (opt.recallMode >= 0) common.recallMarks = FairyTapes::Ui::recallModeFromIndex(opt.recallMode);
    ed.common_ = common;
    ed.wearLevel_ = common.wear;
    ed.tapeFont_ = common.tapeFont;
    ed.handwrittenValues_ = common.handwrittenValues;
    ed.refreshDecor();   // seed, screws and tape texts of the controller's decor (open() does the same)
    auto root = VSTGUI::makeOwned<VSTGUI::CViewContainer>(VSTGUI::CRect(0, 0, Editor::kWidth, Editor::kHeight));
    auto* front = new VSTGUI::CViewContainer(VSTGUI::CRect(0, 0, Editor::kWidth, Editor::kHeight));
    ed.createViews(front);
    root->addView(front);
    ed.buildBack(root);
    for (Steinberg::Vst::ParamID id = 0; id < kNumParams; ++id) ed.syncFromController(id);
    for (int i = 0; i < 4; ++i) ed.updateDisplays();   // the LED rows show the display parameters
    if (opt.setKey) {   // the same call as a click on the back: stored in the preferences, applied live
      ed.changeSetting(opt.setKey, opt.setIndex);
      std::printf("set %d:%d -> wear %d, tape font %d, prefs file %s\n", opt.setKey, opt.setIndex,
                  static_cast<int>(ed.wearLevel()), static_cast<int>(ed.tapeFont()),
                  (opt.setKey == kSetSize ? ed.prefsFile_ : ed.commonFile_).string().c_str());
    }
    if (ed.back_) ed.back_->setTab(opt.back < 0 ? 0 : opt.back);
    if (ed.recallView_) {
      std::printf("recall marks %s, notes layer %s:", ed.recall_.valid ? "set" : "none", ed.recallView_->isVisible() ? "shown" : "hidden");
      for (const auto& k : ed.recallView_->knobs())
        if (ed.recallView_->markShown(k.id)) std::printf(" %d", k.id);
      std::printf("\n");
    }
    if (opt.size >= 0) ed.setSize(static_cast<EditorSize>(opt.size));   // no host: the window is just reported
    const PixelSize window = ed.windowSize();
    const double zoom = FairyTapes::Ui::frameZoom(ed.scale_, ed.size_);
    std::printf("%s: window %d x %d, zoom %.2f, SIZE row shows %d\n", path, window.width, window.height, zoom,
                ed.back_ ? ed.back_->selected(kSetSize) : -1);
    // The window's pixels: the logical panel scaled by the zoom, as the frame draws it.
    auto ctx = VSTGUI::COffscreenContext::create(VSTGUI::CPoint(window.width, window.height), 1.0);
    if (!ctx) return false;
    ctx->beginDraw();
    {
      VSTGUI::CDrawContext::Transform zoomed(*ctx, VSTGUI::CGraphicsTransform().scale(zoom, zoom));
      if (opt.flip >= 0 && ed.back_) {
        auto turn = VSTGUI::makeOwned<FairyTapes::Ui::FlipView>(VSTGUI::CRect(0, 0, Editor::kWidth, Editor::kHeight), snap(front),
                                                               snap(ed.back_));
        turn->setProgress(opt.flip);
        turn->draw(ctx);
      } else if (opt.back >= 0 && ed.back_) {
        ed.back_->draw(ctx);
      } else {
        root->draw(ctx);   // the back is hidden: only the front draws
      }
    }
    ctx->endDraw();
    auto png = VSTGUI::getPlatformFactory().createBitmapMemoryPNGRepresentation(ctx->getBitmap()->getPlatformBitmap());
    std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(png.data()),
                                                static_cast<std::streamsize>(png.size()));
    root->removeAll(true);
    ed.resetViewPointers();
    return true;
  }
};

} // namespace FairyTapes::Hotline::Ui

int main(int argc, char** argv) {
  using namespace FairyTapes::Hotline;
  if (argc < 2) {
    std::fprintf(stderr,
                 "usage: %s out.png [bypass] [characterin=off] [device=<0..5>] [mono] [meters] [clips] [no-grain]\n"
                 "       [wear=off|light|heavy] [seed=<N>] [tape<slot>=<text>] [screw<i>=<degrees>] [tapefont=<0..2>]\n"
                 "       [back=settings|devices|routing|credits] [flip=<0..1>] [set=<key>:<index>] [size=75|90|100|125]\n"
                 "       [recall] [moved] [recall-mode=auto|manual] [notes=hide|show]\n",
                 argv[0]);
    return 2;
  }
  VSTGUI::init(nullptr);
  bool grain = true;
  for (int i = 2; i < argc; ++i)
    if (!std::strcmp(argv[i], "no-grain")) grain = false;
#if SMTG_OS_LINUX
  // The bundle's Resources folder is not there: point VSTGUI at the shared assets for the grain tile.
  if (auto* lf = VSTGUI::getPlatformFactory().asLinuxFactory()) lf->setResourcePath(grain ? HOTLINE_ASSETS : "/nonexistent/");
#endif

  // The common preferences of the picture are the command line's, not the user's: an editor made here looks at a file
  // that does not exist (and never migrates or writes the real one); what set= writes goes to the scratch folder.
  const ScratchCommonFolder scratchCommon;
  FairyTapes::Ui::setCommonPrefsPathOverride(scratchCommon.dir / "FairyTapes" / "Common.prefs");
  Controller ctl;
  ctl.initialize(nullptr);
  for (int i = 2; i < argc; ++i) {
    if (!std::strcmp(argv[i], "bypass")) ctl.setParamNormalized(kBypass, 1.0);
    else if (!std::strcmp(argv[i], "characterin=off")) ctl.setParamNormalized(kCharacterIn, 0.0);
    else if (!std::strcmp(argv[i], "mono")) ctl.setParamNormalized(kMono, 1.0);
    else if (!std::strncmp(argv[i], "device=", 7)) ctl.setParamNormalized(kDevice, normFromDeviceIndex(std::atoi(argv[i] + 7)));
    else if (!std::strcmp(argv[i], "meters")) {
      const double v[][2] = {{kMeterInL, meterNormFromDb(-12)}, {kMeterInR, meterNormFromDb(-30)},
                             {kMeterOutL, meterNormFromDb(-3)}, {kMeterOutR, meterNormFromDb(3)}};
      for (const auto& e : v) ctl.setParamNormalized(static_cast<Steinberg::Vst::ParamID>(e[0]), e[1]);
    } else if (!std::strcmp(argv[i], "clips")) {
      ctl.setParamNormalized(kClipIn, 1.0);
      ctl.setParamNormalized(kClipDrive, 1.0);
    }
  }
  FairyTapes::Ui::WearLevel wear = FairyTapes::Ui::WearLevel::Light;
  FairyTapes::Ui::TapeFontId font = FairyTapes::Ui::TapeFontId::Zeyada;
  Decor decor = ctl.decor();
  for (int i = 2; i < argc; ++i) {
    const char* a = argv[i];
    if (!std::strcmp(a, "wear=off")) wear = FairyTapes::Ui::WearLevel::Off;
    else if (!std::strcmp(a, "wear=light")) wear = FairyTapes::Ui::WearLevel::Light;
    else if (!std::strcmp(a, "wear=heavy")) wear = FairyTapes::Ui::WearLevel::Heavy;
    else if (!std::strncmp(a, "seed=", 5)) decor.seed = static_cast<uint32_t>(std::strtoul(a + 5, nullptr, 0));
    else if (!std::strncmp(a, "tapefont=", 9)) {
      const int f = std::atoi(a + 9);
      font = f == 1 ? FairyTapes::Ui::TapeFontId::RockSalt : f == 2 ? FairyTapes::Ui::TapeFontId::HomemadeApple
                                                                    : FairyTapes::Ui::TapeFontId::Zeyada;
    } else if (!std::strncmp(a, "tape", 4) && a[4] >= '0' && a[4] <= '9' && a[5] == '=')
      decor = Ui::withTapeText(decor, a[4] - '0', a + 6);
    else if (!std::strncmp(a, "screw", 5) && a[5] >= '0' && a[5] <= '3' && a[6] == '=')
      decor.screwAngles[a[5] - '0'] = static_cast<float>(std::atof(a + 7));
  }
  Ui::EditorPreview::Options opt;
  for (int i = 2; i < argc; ++i) {
    const char* a = argv[i];
    if (!std::strcmp(a, "back=settings")) opt.back = 0;
    else if (!std::strcmp(a, "back=devices")) opt.back = Ui::kDevicesTab;
    else if (!std::strcmp(a, "back=routing")) opt.back = 2;
    else if (!std::strcmp(a, "back=credits")) opt.back = 3;
    else if (!std::strncmp(a, "flip=", 5)) opt.flip = std::atof(a + 5);
    else if (!std::strncmp(a, "set=", 4)) std::sscanf(a + 4, "%d:%d", &opt.setKey, &opt.setIndex);
    else if (!std::strncmp(a, "size=", 5)) {
      Ui::EditorSize z = Ui::EditorSize::S100;
      if (FairyTapes::Ui::parseSizeLabel(a + 5, z)) opt.size = static_cast<int>(z);
    } else if (!std::strncmp(a, "notes=", 6)) opt.notes = !std::strcmp(a + 6, "hide") ? 0 : 1;
    else if (!std::strncmp(a, "recall-mode=", 12)) opt.recallMode = !std::strcmp(a + 12, "manual") ? 1 : 0;
  }
  ctl.editDecor(decor);
  for (int i = 2; i < argc; ++i) {
    const char* a = argv[i];
    if (!std::strcmp(a, "recall")) {   // MARK NOW at the current values
      Decor d = ctl.decor();
      double cur[kNumParams];
      for (int k = 0; k < (int)kNumParams; ++k) cur[k] = ctl.getParamNormalized(static_cast<Steinberg::Vst::ParamID>(k));
      d.recall.markNow(cur);
      ctl.editDecor(d);
    } else if (!std::strcmp(a, "moved")) {   // four knobs away from their marks
      const double moves[][2] = {{kDrive, 0.25}, {kTone, -0.3}, {kMorph, -0.3}, {kMix, -0.25}};
      for (const auto& m : moves) {
        const auto id = static_cast<Steinberg::Vst::ParamID>(m[0]);
        const double v = ctl.getParamNormalized(id) + m[1];
        ctl.setParamNormalized(id, v < 0.0 ? 0.0 : v > 1.0 ? 1.0 : v);
      }
    }
  }
  const bool ok = Ui::EditorPreview::render(ctl, argv[1], wear, font, opt);
  ctl.terminate();
  return ok ? 0 : 1;
}
