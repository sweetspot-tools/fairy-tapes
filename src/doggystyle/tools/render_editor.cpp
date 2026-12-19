// Developer tool: draws the Doggystyle editor offscreen into a PNG, no host or window needed.
//   doggystyle_render out.png [bypass] [namoff] [meters] [clips] [wear=off|light|heavy] [seed=<N>] [tape<slot>=<text>]
//                     [back=settings|routing|credits] [flip=<0..1>] [size=75|90|100|125] [recall] [moved]
//                     [notes=hide|show] [recall-mode=auto|manual] [model=<name>]
// NAM IN is on (the plug-in starts with it off, but the images show the NAM box at work); namoff turns it off (the NAM
// box dims). meters and clips set representative display values (the LEVEL rows, the two
// reduction rows and both clip LEDs). model=<name> shows that NAM model name on the strip (as the processor's status would).
// recall sets the recall marks at the current values (MARK NOW, stored in the decor); moved then turns SLAP, THUMP, BLEND and
// MIX away from them, so their blue pen marks show (use after recall). notes= is the NOTES LAYER preference and recall-mode= the
// RECALL MARKS preference (it only changes the row of the back): both are common preferences (Common.prefs), given here on the
// command line, never read from or written to the user's file.
// size= picks the SIZE of the window (default 100 %): the PNG is drawn through the editor's frame zoom (1000 x 470 times
// SIZE), as the window shows it.
// back= draws the back of the panel on that tab instead of the front; flip=<p> draws the turn from the front to the back
// (on the tab given by back=, SETTINGS by default) at progress p.
// The wear level and tape font come from the options (default Light, Zeyada), never from the user's preferences files; the
// seed and tape texts go through the controller's decor, as an editor edit would.
// Used to check the look of the code-drawn GUI against docs/mockups/doggystyle_rack.html on a machine without a host, and to
// make the README images (panel.png, routing.png).
#include "controller.h"
#include "messages.h"
#include "state.h"
#include "ui/editor.h"
#include "ui/tapes.h"

#include "fairy_ui/back_view.h"
#include "fairy_ui/flip_view.h"
#include "fairy_ui/meters.h"
#include "fairy_ui/rack_controls.h"
#include "fairy_ui/recall_marks_view.h"

#include "public.sdk/source/vst/hosting/hostclasses.h"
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

// The SDK's VSTGUI init hook asks the module for its factory; there is none in this tool.
extern "C" Steinberg::IPluginFactory* GetPluginFactory() { return nullptr; }
void* moduleHandle = nullptr;   // normally set by the platform module entry point

namespace FairyTapes::Doggystyle::Ui {

struct EditorPreview {
  struct Options {
    int back = -1;       // tab of the back to draw (index into the tabs), -1: the front
    double flip = -1;    // >= 0: the turn from the front to the back at this progress
    int size = -1;       // -1: 100 %, else EditorSize
    int notes = -1;        // -1: the default (show), 0 = hide, 1 = show
    int recallMode = -1;   // -1: the default (auto), 0 = auto, 1 = manual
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
    ed.loadAppearance({});          // SIZE: the defaults, never the user's file (the constructor read it)
    FairyTapes::Ui::CommonPrefs common;   // the common preferences come from the command line (main() keeps the real file out of reach)
    common.wear = wear;
    common.tapeFont = font;
    if (opt.notes >= 0) common.notesShown = opt.notes == 1;
    if (opt.recallMode >= 0) common.recallMarks = FairyTapes::Ui::recallModeFromIndex(opt.recallMode);
    ed.applyCommon(common);   // the front's wear, font and notes layer, and the options the back is built with
    ed.refreshDecor();   // seed, screws and tape texts of the controller's decor (open() does the same)
    auto root = VSTGUI::makeOwned<VSTGUI::CViewContainer>(VSTGUI::CRect(0, 0, Editor::kWidth, Editor::kHeight));
    ed.createSides(root);
    for (Steinberg::Vst::ParamID id = 0; id < kNumParams; ++id) ed.syncFromController(id);
    ed.modelState_ = -1;
    for (int i = 0; i < 4; ++i) {   // the LED rows and the strip show the display parameters and the model status
      ed.updateDisplays();
      ed.updateModel();
    }
    ed.displayIdleRuns_ = 0;   // no host here: the displays count as live
    ed.updateDisplays();
    if (ed.back_) ed.back_->setTab(opt.back < 0 ? 0 : opt.back);
    if (ed.recallView_) {
      std::printf("recall marks %s, notes layer %s:", ed.recall_.valid ? "set" : "none",
                  ed.recallView_->isVisible() ? "shown" : "hidden");
      for (const auto& k : ed.recallView_->knobs())
        if (ed.recallView_->markShown(k.id)) std::printf(" %d", k.id);
      std::printf("\n");
    }
    if (opt.size >= 0) ed.setSize(static_cast<EditorSize>(opt.size));   // no host: the window is just reported
    const PixelSize window = ed.windowSize();
    const double zoom = FairyTapes::Ui::frameZoom(ed.scale_, ed.size_);
    std::printf("%s: window %d x %d, zoom %.2f\n", path, window.width, window.height, zoom);
    // The window's pixels: the logical panel scaled by the zoom, as the frame draws it.
    auto ctx = VSTGUI::COffscreenContext::create(VSTGUI::CPoint(window.width, window.height), 1.0);
    if (!ctx) return false;
    ctx->beginDraw();
    {
      VSTGUI::CDrawContext::Transform zoomed(*ctx, VSTGUI::CGraphicsTransform().scale(zoom, zoom));
      if (opt.flip >= 0 && ed.back_) {
        auto turn = VSTGUI::makeOwned<FairyTapes::Ui::FlipView>(VSTGUI::CRect(0, 0, Editor::kWidth, Editor::kHeight),
                                                               snap(ed.front_), snap(ed.back_));
        turn->setProgress(opt.flip);
        turn->draw(ctx);
      } else if (opt.back >= 0 && ed.back_) {
        ed.back_->draw(ctx);
      } else {
        ed.front_->draw(ctx);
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

} // namespace FairyTapes::Doggystyle::Ui

int main(int argc, char** argv) {
  using namespace FairyTapes::Doggystyle;
  if (argc < 2) {
    std::fprintf(stderr,
                 "usage: %s out.png [bypass] [namoff] [meters] [clips] [wear=off|light|heavy] [seed=<N>] [tape<slot>=<text>]\n"
                 "       [back=settings|routing|credits] [flip=<0..1>] [size=75|90|100|125] [recall] [moved]\n"
                 "       [notes=hide|show] [recall-mode=auto|manual] [model=<name>]\n",
                 argv[0]);
    return 2;
  }
  VSTGUI::init(nullptr);
  bool grain = true;
  for (int i = 2; i < argc; ++i)
    if (!std::strcmp(argv[i], "no-grain")) grain = false;
#if SMTG_OS_LINUX
  // The bundle's Resources folder is not there: point VSTGUI at the shared assets for the grain tile.
  if (auto* lf = VSTGUI::getPlatformFactory().asLinuxFactory()) lf->setResourcePath(grain ? DOGGYSTYLE_ASSETS : "/nonexistent/");
#endif

  // The common preferences of the picture are the command line's, not the user's: an editor made here looks at a file that does
  // not exist (and never migrates or writes the real one).
  FairyTapes::Ui::setCommonPrefsPathOverride(std::filesystem::path(argv[1]).parent_path() / "no-common-prefs" / "Common.prefs");
  Controller ctl;
  ctl.initialize(nullptr);
  ctl.setParamNormalized(kNamBypass, 0.0);   // NAM IN is on unless namoff says otherwise (the plug-in's default is off)
  for (int i = 2; i < argc; ++i) {
    const char* a = argv[i];
    if (!std::strcmp(a, "bypass")) ctl.setParamNormalized(kBypass, 1.0);
    else if (!std::strcmp(a, "namoff")) ctl.setParamNormalized(kNamBypass, 1.0);
    else if (!std::strcmp(a, "meters")) {
      const double v[][2] = {{kMeterInL, meterNormFromDb(-12)},  {kMeterInR, meterNormFromDb(-30)},
                             {kMeterOutL, meterNormFromDb(-3)},  {kMeterOutR, meterNormFromDb(3)},
                             {kReductionSlap, reductionNormFromDb(9)}, {kReductionThump, reductionNormFromDb(4.5)}};
      for (const auto& e : v) ctl.setParamNormalized(static_cast<Steinberg::Vst::ParamID>(e[0]), e[1]);
    } else if (!std::strcmp(a, "clips")) {
      ctl.setParamNormalized(kClipIn, 1.0);
      ctl.setParamNormalized(kClipOut, 1.0);
    } else if (!std::strncmp(a, "model=", 6)) {
      auto* m = new Steinberg::Vst::HostMessage;
      ModelStatus st{2, std::string(a + 6) + ".nam", "", false};
      encodeStatusMessage(m, st);
      ctl.notify(m);
      m->release();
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
    else if (!std::strncmp(a, "tape", 4) && a[4] >= '0' && a[4] <= '9' && a[5] == '=')
      decor = Ui::withTapeText(decor, a[4] - '0', a + 6);
  }
  Ui::EditorPreview::Options opt;
  for (int i = 2; i < argc; ++i) {
    const char* a = argv[i];
    if (!std::strcmp(a, "back=settings")) opt.back = 0;
    else if (!std::strcmp(a, "back=routing")) opt.back = 1;
    else if (!std::strcmp(a, "back=credits")) opt.back = 2;
    else if (!std::strncmp(a, "flip=", 5)) opt.flip = std::atof(a + 5);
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
      for (int k = 0; k < static_cast<int>(kNumParams); ++k) cur[k] = ctl.getParamNormalized(static_cast<Steinberg::Vst::ParamID>(k));
      d.recall.markNow(cur);
      ctl.editDecor(d);
    } else if (!std::strcmp(a, "moved")) {   // four knobs away from their marks
      const double moves[][2] = {{kSlapAmount, 0.25}, {kThumpAmount, -0.3}, {kBlend, -0.3}, {kMix, -0.25}};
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
