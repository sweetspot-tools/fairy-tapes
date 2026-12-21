/**
 * Fairy Tapes · Doggystyle — the real module: factory, parameters, buses, process(), state and doggystyle.json.
 * The built binary is copied into a scratch folder and loaded from there, so the config file written next to it never
 * touches dist/. Exits 77 (skipped) when the module has not been built.
 */

#include "cids.h"
#include "messages.h"
#include "params.h"
#include "state.h"
#include "version.h"
#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/vstspeaker.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <vector>
#include <dlfcn.h>
#include <unistd.h>

#if !defined(DOGGYSTYLE_MODULE) || !defined(NAM_DRIVE_FIXTURES)
#error DOGGYSTYLE_MODULE and NAM_DRIVE_FIXTURES must be defined
#endif

// Counts heap allocations while g_countAllocs is set. The executable exports it (ENABLE_EXPORTS) so the module binds to it.
static std::atomic<bool> g_countAllocs{false};
static std::atomic<int> g_allocs{0};
void* operator new(std::size_t n) {
  if (g_countAllocs) ++g_allocs;
  if (void* p = std::malloc(n ? n : 1)) return p;
  throw std::bad_alloc();
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace FairyTapes::Doggystyle;
namespace fs = std::filesystem;

namespace {
constexpr int kSkip = 77;
constexpr int kBlock = 256;
int g_failed = 0;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "  FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #expr); ++g_failed; } } while (0)

struct Queue : IParamValueQueue {
  Steinberg::Vst::ParamID id = 0;
  ParamValue value = 0;
  tresult PLUGIN_API queryInterface(const TUID, void** o) override { *o = nullptr; return kNoInterface; }
  uint32 PLUGIN_API addRef() override { return 1; }
  uint32 PLUGIN_API release() override { return 1; }
  Steinberg::Vst::ParamID PLUGIN_API getParameterId() override { return id; }
  int32 PLUGIN_API getPointCount() override { return 1; }
  tresult PLUGIN_API getPoint(int32, int32& off, ParamValue& v) override { off = 0; v = value; return kResultOk; }
  tresult PLUGIN_API addPoint(int32, ParamValue, int32&) override { return kResultFalse; }
};
struct Changes : IParameterChanges {
  Queue q;
  tresult PLUGIN_API queryInterface(const TUID, void** o) override { *o = nullptr; return kNoInterface; }
  uint32 PLUGIN_API addRef() override { return 1; }
  uint32 PLUGIN_API release() override { return 1; }
  int32 PLUGIN_API getParameterCount() override { return 1; }
  IParamValueQueue* PLUGIN_API getParameterData(int32) override { return &q; }
  IParamValueQueue* PLUGIN_API addParameterData(const Steinberg::Vst::ParamID&, int32&) override { return nullptr; }
};

/// Output parameter changes: remembers every point written, in order, per id.
struct OutQueue : IParamValueQueue {
  Steinberg::Vst::ParamID id = 0;
  std::vector<ParamValue>* points = nullptr;
  tresult PLUGIN_API queryInterface(const TUID, void** o) override { *o = nullptr; return kNoInterface; }
  uint32 PLUGIN_API addRef() override { return 1; }
  uint32 PLUGIN_API release() override { return 1; }
  Steinberg::Vst::ParamID PLUGIN_API getParameterId() override { return id; }
  int32 PLUGIN_API getPointCount() override { return static_cast<int32>(points->size()); }
  tresult PLUGIN_API getPoint(int32 i, int32& off, ParamValue& v) override { off = 0; v = (*points)[static_cast<std::size_t>(i)]; return kResultOk; }
  tresult PLUGIN_API addPoint(int32, ParamValue v, int32& index) override { index = 0; points->push_back(v); return kResultOk; }
};
struct OutChanges : IParameterChanges {
  std::map<Steinberg::Vst::ParamID, std::vector<ParamValue>> written;
  OutQueue queue;
  tresult PLUGIN_API queryInterface(const TUID, void** o) override { *o = nullptr; return kNoInterface; }
  uint32 PLUGIN_API addRef() override { return 1; }
  uint32 PLUGIN_API release() override { return 1; }
  int32 PLUGIN_API getParameterCount() override { return static_cast<int32>(written.size()); }
  IParamValueQueue* PLUGIN_API getParameterData(int32) override { return nullptr; }
  IParamValueQueue* PLUGIN_API addParameterData(const Steinberg::Vst::ParamID& id, int32& index) override {
    index = 0;
    queue.id = id;
    queue.points = &written[id];
    return &queue;
  }
  bool has(Steinberg::Vst::ParamID id) const { return written.count(id) != 0; }
  ParamValue last(Steinberg::Vst::ParamID id) const { return written.at(id).back(); }
};

using EntryFn = bool (*)(void*);
using ExitFn = bool (*)();
using FactoryFn = IPluginFactory* (*)();

/// A component of the module, set up and active at 48 kHz.
void writeStateTo(MemoryStream& s, const PluginState& st) {
  std::vector<uint8_t> bytes;
  serializeState(st, bytes);
  Steinberg::int32 n = 0;
  CHECK(s.write(bytes.data(), static_cast<Steinberg::int32>(bytes.size()), &n) == kResultOk);
  s.seek(0, IBStream::kIBSeekSet, nullptr);
}

struct Plug {
  IComponent* comp = nullptr;
  IAudioProcessor* proc = nullptr;
  explicit Plug(IPluginFactory* f, FUnknown* context = nullptr) {
    TUID cid;
    kProcessorUID.toTUID(cid);
    f->createInstance(cid, IComponent::iid, (void**)&comp);
    if (comp) comp->queryInterface(IAudioProcessor::iid, (void**)&proc);
    CHECK(comp && proc);
    if (comp) CHECK(comp->initialize(context) == kResultOk);
  }
  void start() {
    ProcessSetup setup{kRealtime, kSample32, kBlock, 48000.0};
    CHECK(proc->setupProcessing(setup) == kResultOk);
    CHECK(comp->setActive(true) == kResultOk);
  }
  ~Plug() {
    if (comp) { comp->setActive(false); comp->terminate(); comp->release(); }
    if (proc) proc->release();
  }
  /// Processes `in` (both channels) in place into `out`; `changes` is applied with the block.
  std::vector<float> run(const std::vector<float>& in, IParameterChanges* changes = nullptr,
                         IParameterChanges* outChanges = nullptr) {
    std::vector<float> l = in, r = in, ol(in.size()), orr(in.size());
    float* ins[2] = {l.data(), r.data()};
    float* outs[2] = {ol.data(), orr.data()};
    AudioBusBuffers ib, ob;
    ib.numChannels = ob.numChannels = 2;
    ib.channelBuffers32 = ins;
    ob.channelBuffers32 = outs;
    ProcessData d;
    d.numSamples = static_cast<int32>(in.size());
    d.numInputs = d.numOutputs = 1;
    d.inputs = &ib;
    d.outputs = &ob;
    d.inputParameterChanges = changes;
    d.outputParameterChanges = outChanges;
    CHECK(proc->process(d) == kResultOk);
    return ol;
  }
  PluginState state() {
    MemoryStream s;
    CHECK(comp->getState(&s) == kResultOk);
    s.seek(0, IBStream::kIBSeekSet, nullptr);
    PluginState st{};
    defaultState(st);
    CHECK(deserializeState(reinterpret_cast<const uint8_t*>(s.getData()), static_cast<size_t>(s.getSize()), st));
    return st;
  }
  tresult load(const PluginState& st) {
    MemoryStream s;
    writeStateTo(s, st);
    return comp->setState(&s);
  }
};

std::vector<float> tone(std::size_t n, float amp) {
  std::vector<float> x(n);
  for (std::size_t i = 0; i < n; ++i) x[i] = amp * static_cast<float>(std::sin(6.283185307 * 200.0 * double(i) / 48000.0));
  return x;
}

bool differs(const std::vector<float>& a, const std::vector<float>& b) {
  for (std::size_t i = 0; i < a.size(); ++i)
    if (std::fabs(a[i] - b[i]) > 1e-3f) return true;
  return false;
}

std::string text(IEditController* ctl, Steinberg::Vst::ParamID id, double value) {
  String128 s{};
  CHECK(ctl->getParamStringByValue(id, value, s) == kResultOk);
  std::string out;
  for (int i = 0; i < 127 && s[i]; ++i) out.push_back(static_cast<char>(s[i]));
  return out;
}

void checkFactory(IPluginFactory* f) {
  PFactoryInfo fi{};
  CHECK(f->getFactoryInfo(&fi) == kResultOk);
  CHECK(std::strcmp(fi.vendor, "Sweetspot Tools") == 0);
  CHECK(f->countClasses() == 2);
  for (int32 i = 0; i < f->countClasses(); ++i) {
    PClassInfo ci{};
    CHECK(f->getClassInfo(i, &ci) == kResultOk);
    CHECK(std::strcmp(ci.name, "Doggystyle") == 0);
  }
}

void checkController(IPluginFactory* f) {
  TUID cid;
  kControllerUID.toTUID(cid);
  IEditController* ctl = nullptr;
  CHECK(f->createInstance(cid, IEditController::iid, (void**)&ctl) == kResultOk);
  if (!ctl) return;
  CHECK(ctl->initialize(nullptr) == kResultOk);
  CHECK(ctl->getParameterCount() == kNumParams + static_cast<int32>(kNumDisplayIDs - kMeterBase));
  double d[kNumParams];
  fillDefaultParams(d);
  for (int32 i = 0; i < kNumParams; ++i) {
    ParameterInfo info{};
    CHECK(ctl->getParameterInfo(i, info) == kResultOk);
    CHECK(info.id == static_cast<Steinberg::Vst::ParamID>(i));
    CHECK(std::fabs(info.defaultNormalizedValue - d[i]) < 1e-9);
    CHECK(std::fabs(ctl->getParamNormalized(info.id) - d[i]) < 1e-9);
    CHECK(((info.flags & ParameterInfo::kIsBypass) != 0) == (i == kBypass));
    if (i == kSlapRatio) CHECK(info.stepCount == 4 && (info.flags & ParameterInfo::kIsList));
    if (i == kBypass || i == kNamBypass) CHECK(info.stepCount == 1);
  }
  // The display parameters: hidden, read-only except the clear-clips trigger, never automatable.
  for (Steinberg::Vst::ParamID id = kMeterBase; id < kNumDisplayIDs; ++id) {
    ParameterInfo info{};
    bool found = false;
    for (int32 i = kNumParams; i < ctl->getParameterCount() && !found; ++i)
      found = ctl->getParameterInfo(i, info) == kResultOk && info.id == id;
    CHECK(found);
    CHECK((info.flags & ParameterInfo::kIsHidden) != 0);
    CHECK((info.flags & ParameterInfo::kCanAutomate) == 0);
    CHECK(((info.flags & ParameterInfo::kIsReadOnly) != 0) == (id != kClearClips));
    if (id >= kClipIn) CHECK(info.stepCount == 1);
  }
  const char* ratios[] = {"4", "8", "12", "20", "All"};
  for (int i = 0; i < 5; ++i) CHECK(text(ctl, kSlapRatio, i / 4.0) == ratios[i]);
  CHECK(text(ctl, FairyTapes::Doggystyle::kInput, 0.5) == "0.0");
  CHECK(text(ctl, FairyTapes::Doggystyle::kOutput, 1.0) == "12.0");
  CHECK(text(ctl, kSlapAttack, 0.0) == "0.02");
  CHECK(text(ctl, kSlapRelease, 1.0) == "1100");
  CHECK(text(ctl, kThumpAttack, 1.0) == "60.0");
  CHECK(text(ctl, kThumpRelease, 0.0) == "40");
  CHECK(text(ctl, kDetectorHp, 1.0) == "250");
  CHECK(text(ctl, kMix, 1.0) == "100");
  // Typed values come back to the same place.
  TChar typed[8] = {'3', '0', 0};
  ParamValue v = 0;
  CHECK(ctl->getParamValueByString(kThumpAttack, typed, v) == kResultOk);
  CHECK(std::fabs(ctl->normalizedParamToPlain(kThumpAttack, v) - 30.0) < 1e-6);
  CHECK(std::fabs(ctl->plainParamToNormalized(FairyTapes::Doggystyle::kInput, -12.0)) < 1e-9);
  if (IPlugView* view = ctl->createView(ViewType::kEditor)) {   // the editor (ui/editor.h)
    CHECK(view->release() == 0);
  } else {
    CHECK(false);
  }
  CHECK(ctl->createView("not an editor") == nullptr);

  PluginState st{};
  defaultState(st);
  st.params[kBlend] = 0.9;
  MemoryStream s;
  writeStateTo(s, st);
  CHECK(ctl->setComponentState(&s) == kResultOk);
  CHECK(std::fabs(ctl->getParamNormalized(kBlend) - 0.9) < 1e-9);
  CHECK(ctl->terminate() == kResultOk);
  ctl->release();
}

void checkProcessor(IPluginFactory* f) {
  Plug p(f);
  if (!p.comp || !p.proc) return;
  CHECK(p.comp->getBusCount(kAudio, Steinberg::Vst::kInput) == 1);
  CHECK(p.comp->getBusCount(kAudio, Steinberg::Vst::kOutput) == 1);
  SpeakerArrangement stereo = SpeakerArr::kStereo, mono = SpeakerArr::kMono;
  CHECK(p.proc->setBusArrangements(&stereo, 1, &stereo, 1) == kResultTrue);
  CHECK(p.proc->setBusArrangements(&mono, 1, &mono, 1) == kResultFalse);
  CHECK(p.proc->canProcessSampleSize(kSample64) == kResultFalse);
  p.start();
  CHECK(p.proc->getLatencySamples() == 0);

  const auto in = tone(kBlock, 0.5f);
  CHECK(differs(p.run(in), in));
  p.run({});                       // empty block
  p.run(std::vector<float>(1, 0.5f));

  p.run(in);
  Changes changes;
  changes.q.id = kThumpAmount;
  changes.q.value = 0.9;
  std::vector<float> l = in, r = in;
  float* io[2] = {l.data(), r.data()};   // in-place host buffers
  AudioBusBuffers bus;
  bus.numChannels = 2;
  bus.channelBuffers32 = io;
  ProcessData d;
  d.numSamples = kBlock;
  d.numInputs = d.numOutputs = 1;
  d.inputs = d.outputs = &bus;
  d.inputParameterChanges = &changes;
  g_allocs = 0;
  g_countAllocs = true;   // only process() is counted
  p.proc->process(d);
  g_countAllocs = false;
  CHECK(g_allocs == 0);
  CHECK(std::fabs(p.state().params[kThumpAmount] - 0.9) < 1e-12);

  changes.q.id = kBypass;
  changes.q.value = 1.0;
  p.run(in, &changes);   // 10 ms crossfade into bypass
  p.run(in);
  p.run(in);
  CHECK(!differs(p.run(in), in));

  PluginState st{};
  defaultState(st);
  st.params[kBlend] = 0.2;
  st.modelPath = "/nowhere/\xC3\xA8.nam";
  CHECK(p.load(st) == kResultOk);
  CHECK(std::fabs(p.state().params[kBlend] - 0.2) < 1e-12);
  CHECK(p.state().modelPath == st.modelPath);
  MemoryStream bad;
  IBStreamer badStreamer(&bad, kLittleEndian);
  badStreamer.writeInt32(99);
  bad.seek(0, IBStream::kIBSeekSet, nullptr);
  CHECK(p.comp->setState(&bad) != kResultOk);
}

/// The processor writes the hidden display parameters (and only those) about every 16 ms; kClearClips is acknowledged.
void checkDisplay(IPluginFactory* f) {
  const auto sineAt = [](double amp, std::size_t n) {
    std::vector<float> x(n);
    for (std::size_t i = 0; i < n; ++i)
      x[i] = static_cast<float>(amp * std::sin(6.283185307 * 440.0 * double(i) / 48000.0));
    return x;
  };
  {
    Plug p(f);
    if (!p.comp || !p.proc) return;
    p.start();
    OutChanges out;
    const auto in = sineAt(0.5, kBlock);   // -6 dBFS
    for (int b = 0; b < 40; ++b) p.run(in, nullptr, &out);
    CHECK(out.has(kMeterInL) && out.has(kMeterOutL));
    if (out.has(kMeterInL)) CHECK(out.last(kMeterInL) > 0.0);
    if (out.has(kMeterOutL)) CHECK(out.last(kMeterOutL) > 0.0);
    CHECK(out.has(kReductionSlap) && out.has(kReductionThump) && out.has(kClipIn) && out.has(kClipOut));
    for (const auto& [id, points] : out.written)
      CHECK(id >= kMeterBase && id < kClearClips);   // never a persistent parameter, never kClearClips unprompted
    // The input peak is -6 dB: about 0.82 of the -60..+6 dB range.
    if (out.has(kMeterInL)) CHECK(std::fabs(out.last(kMeterInL) - (54.0 / 66.0)) < 0.03);
    // Written about once per 16 ms: 40 blocks of 256 samples (213 ms) -> 14 writes, not 40.
    if (out.has(kMeterInL)) CHECK(out.written[kMeterInL].size() >= 10 && out.written[kMeterInL].size() <= 16);
  }
  {  // The IN meter and the IN clip LED read the line after the INPUT knob (all the suite, 2026-12-21), not the raw input.
    Plug p(f);
    if (!p.comp || !p.proc) return;
    p.start();
    Changes input;
    input.q.id = FairyTapes::Doggystyle::kInput;
    input.q.value = 1.0;   // +kGainRangeDb
    OutChanges out;
    const auto in = sineAt(0.5, kBlock);   // -6 dBFS before the knob
    p.run(in, &input, &out);
    for (int b = 0; b < 40; ++b) p.run(in, nullptr, &out);
    const double expected = (-6.0 + kGainRangeDb + 60.0) / 66.0;
    if (out.has(kMeterInL) && std::fabs(out.last(kMeterInL) - expected) >= 0.03)
      std::fprintf(stderr, "  IN meter at INPUT max: %g, expected %g\n", out.last(kMeterInL), expected);
    CHECK(out.has(kMeterInL) && std::fabs(out.last(kMeterInL) - expected) < 0.03);
    CHECK(out.has(kClipIn) && out.last(kClipIn) == 1.0);   // 0.5 x +12 dB is over 0 dBFS
  }
}

void checkClearClips(IPluginFactory* f) {
  Plug p(f);
  if (!p.comp || !p.proc) return;
  p.start();
  const auto hot = tone(kBlock, 2.0f);   // +6 dBFS in: clips
  const auto quiet = tone(kBlock, 0.01f);
  // Blocks of 256 samples: the limiter writes on the first block, then every 3 blocks (768 samples).
  OutChanges out;
  p.run(quiet, nullptr, &out);   // first write
  CHECK(out.has(kClipIn) && out.last(kClipIn) == 0.0);
  p.run(hot, nullptr, &out);     // no write: the clip stays pending in the accumulator
  CHECK(out.written[kClipIn].size() == 1);
  Changes clear;
  clear.q.id = kClearClips;
  clear.q.value = 1.0;
  p.run(quiet, &clear, &out);    // clear while the clip is pending; still no write
  CHECK(out.written[kClipIn].size() == 1);
  CHECK(out.has(kClearClips) && out.written[kClearClips].size() == 1 && out.last(kClearClips) == 0.0);   // acknowledged
  p.run(quiet, nullptr, &out);   // the next write
  CHECK(out.written[kClipIn].size() == 2);
  CHECK(out.last(kClipIn) == 0.0 && out.last(kClipOut) == 0.0);
  CHECK(out.written[kClearClips].size() == 1);   // acknowledged once

  // Control: without the clear the pending clip is published.
  Plug q(f);
  if (!q.comp || !q.proc) return;
  q.start();
  OutChanges out2;
  q.run(quiet, nullptr, &out2);
  q.run(hot, nullptr, &out2);
  q.run(quiet, nullptr, &out2);
  q.run(quiet, nullptr, &out2);
  CHECK(out2.written[kClipIn].size() == 2 && out2.last(kClipIn) == 1.0);

  // A value below 0.5 does nothing: no ack, clip kept.
  Plug r(f);
  if (!r.comp || !r.proc) return;
  r.start();
  OutChanges out3;
  r.run(quiet, nullptr, &out3);
  r.run(hot, nullptr, &out3);
  clear.q.value = 0.2;
  r.run(quiet, &clear, &out3);
  r.run(quiet, nullptr, &out3);
  CHECK(!out3.has(kClearClips));
  CHECK(out3.last(kClipIn) == 1.0);
}

/// A clip is held: once a block clipped, every published write shows 1 until kClearClips clears it; a later clip shows again.
void checkClipsSticky(IPluginFactory* f) {
  Plug p(f);
  if (!p.comp || !p.proc) return;
  p.start();
  const auto hot = tone(kBlock, 2.0f);
  const auto quiet = tone(kBlock, 0.01f);
  OutChanges out;
  Changes dry;   // Mix 0: the +6 dBFS block reaches the output as it is and clips it (the compressed branches hold it below)
  dry.q.id = kMix;
  dry.q.value = 0.0;
  p.run(quiet, &dry, &out);
  p.run(hot, nullptr, &out);
  const std::size_t afterHot = out.written[kClipIn].size();
  for (int b = 0; b < 18; ++b) p.run(quiet, nullptr, &out);   // 6 more writes with nothing clipping
  const auto& in = out.written[kClipIn];
  const auto& outc = out.written[kClipOut];
  CHECK(in.size() >= afterHot + 5);
  bool held = in.size() > afterHot;
  for (std::size_t i = afterHot; i < in.size(); ++i) held = held && in[i] == 1.0;
  CHECK(held);
  CHECK(!outc.empty() && outc.back() == 1.0);   // the hot block clips the output too (+6 dBFS in, dry at the output)
  for (std::size_t i = 1; i < outc.size(); ++i) CHECK(outc[i - 1] != 1.0 || outc[i] == 1.0);   // never drops back by itself

  Changes clear;
  clear.q.id = kClearClips;
  clear.q.value = 1.0;
  p.run(quiet, &clear, &out);
  for (int b = 0; b < 3; ++b) p.run(quiet, nullptr, &out);
  CHECK(out.last(kClipIn) == 0.0 && out.last(kClipOut) == 0.0);   // the next write after the clear
  for (int b = 0; b < 6; ++b) p.run(quiet, nullptr, &out);
  CHECK(out.last(kClipIn) == 0.0);                                  // and it stays cleared
  p.run(hot, nullptr, &out);
  for (int b = 0; b < 3; ++b) p.run(quiet, nullptr, &out);
  CHECK(out.last(kClipIn) == 1.0);                                  // a clip after the clear shows again
}

void checkDisplayFiniteOnNan(IPluginFactory* f) {
  Plug p(f);
  if (!p.comp || !p.proc) return;
  p.start();
  const float nan = std::numeric_limits<float>::quiet_NaN();
  const float inf = std::numeric_limits<float>::infinity();
  OutChanges out;
  const auto finite = [&out]() {
    for (const auto& [id, points] : out.written)
      for (const ParamValue v : points) CHECK(std::isfinite(v) && v >= 0.0 && v <= 1.0);
  };
  p.run(std::vector<float>(kBlock, nan), nullptr, &out);
  p.run(tone(kBlock, 0.5f), nullptr, &out);
  CHECK(out.has(kMeterInL));
  finite();
  // Empty and one-sample blocks, and +-Inf, through the display path.
  for (int i = 0; i < 4; ++i) {
    p.run({}, nullptr, &out);
    p.run(std::vector<float>(1, 0.5f), nullptr, &out);
    p.run(std::vector<float>(1, nan), nullptr, &out);
  }
  std::vector<float> mixed(kBlock, 0.1f);
  mixed[3] = inf;
  mixed[9] = -inf;
  mixed[20] = nan;
  for (int i = 0; i < 6; ++i) p.run(mixed, nullptr, &out);
  p.run(std::vector<float>(kBlock, -inf), nullptr, &out);
  for (int i = 0; i < 6; ++i) p.run(tone(kBlock, 0.1f), nullptr, &out);
  finite();
  CHECK(out.has(kClipIn) && out.has(kReductionSlap) && out.has(kReductionThump));
}

/// doggystyle.json next to the binary: loaded at initialize, kept unless the project has its own model.
void checkModelConfig(IPluginFactory* f, const fs::path& moduleDir) {
  const fs::path model = fs::path(NAM_DRIVE_FIXTURES) / "linear_delay3.nam";
  const fs::path config = moduleDir / "doggystyle.json";
  std::ofstream(config) << "{\"nam_model\": \"" << model.generic_string() << "\"}";
  {
    Plug p(f);
    if (!p.comp || !p.proc) return;
    p.start();
    PluginState st = p.state();
    CHECK(!st.modelPath.empty() && fs::equivalent(st.modelPath, model));

    const auto in = tone(kBlock, 0.25f);
    const auto without = p.run(in);
    Changes changes;
    changes.q.id = kNamBypass;
    changes.q.value = 0.0;
    bool changed = false;
    // the model loads on a worker thread; with NAM unavailable (kNamEnabled, params.h) nothing loads and nothing changes
    for (int i = 0; i < (kNamEnabled ? 200 : 20) && !changed; ++i) {
      Plug fresh(f);
      fresh.start();
      usleep(10000);
      changed = differs(fresh.run(in, &changes), without);
    }
    CHECK(changed == kNamEnabled);

    // At another rate the model is built for that rate: process() never resets it (which allocates).
    {
      Plug other(f);
      ProcessSetup setup{kRealtime, kSample32, kBlock, 44100.0};
      CHECK(other.proc->setupProcessing(setup) == kResultOk);
      CHECK(other.comp->setActive(true) == kResultOk);
      usleep(300000);
      std::vector<float> l = in, r = in;
      float* io[2] = {l.data(), r.data()};
      AudioBusBuffers bus;
      bus.numChannels = 2;
      bus.channelBuffers32 = io;
      ProcessData d;
      d.numSamples = kBlock;
      d.numInputs = d.numOutputs = 1;
      d.inputs = d.outputs = &bus;
      d.inputParameterChanges = &changes;
      g_allocs = 0;
      g_countAllocs = true;
      for (int i = 0; i < 4; ++i) other.proc->process(d);
      g_countAllocs = false;
      CHECK(g_allocs == 0);
    }

    // A project without a model keeps the one of the config file; a project with its own model wins.
    st.modelPath.clear();
    CHECK(p.load(st) == kResultOk);
    CHECK(!p.state().modelPath.empty());
    st.modelPath = (fs::path(NAM_DRIVE_FIXTURES) / "linear_unity.nam").string();
    CHECK(p.load(st) == kResultOk);
    CHECK(p.state().modelPath == st.modelPath);
  }
  fs::remove(config);
}
// ---- NAM model messages -----------------------------------------------------------------------------------------

HostApplication g_host;

/// The controller's side of the connection: keeps the "ModelStatus" messages (they come from the load worker thread).
struct Recorder : IConnectionPoint {
  std::mutex mutex;
  std::vector<ModelStatus> got;
  tresult PLUGIN_API queryInterface(const TUID, void** o) override { *o = nullptr; return kNoInterface; }
  uint32 PLUGIN_API addRef() override { return 1; }
  uint32 PLUGIN_API release() override { return 1; }
  tresult PLUGIN_API connect(IConnectionPoint*) override { return kResultOk; }
  tresult PLUGIN_API disconnect(IConnectionPoint*) override { return kResultOk; }
  tresult PLUGIN_API notify(IMessage* m) override {
    ModelStatus st;
    if (decodeStatusMessage(m, st)) { std::lock_guard<std::mutex> lk(mutex); got.push_back(st); }
    return kResultOk;
  }
  ModelStatus last() { std::lock_guard<std::mutex> lk(mutex); return got.empty() ? ModelStatus{-1, "", "", false} : got.back(); }
  std::size_t count() { std::lock_guard<std::mutex> lk(mutex); return got.size(); }
  bool waitState(int state, int ms = 5000) {
    for (int t = 0; t < ms; t += 5) {
      if (last().state == state) return true;
      usleep(5000);
    }
    return last().state == state;
  }
};

/// A plug-in with a recorder as peer; `send` plays the controller's "LoadModel".
struct ModelPlug {
  Plug p;
  Recorder rec;
  IConnectionPoint* cp = nullptr;
  explicit ModelPlug(IPluginFactory* f) : p(f, &g_host) {
    if (!p.comp) return;
    p.comp->queryInterface(IConnectionPoint::iid, (void**)&cp);
    CHECK(cp && cp->connect(&rec) == kResultOk);
    p.start();
  }
  ~ModelPlug() {
    if (cp) { cp->disconnect(&rec); cp->release(); }
  }
  void send(const std::string& path) {
    TUID iid;
    std::memcpy(iid, IMessage::iid, sizeof(TUID));
    IMessage* msg = nullptr;
    CHECK(g_host.createInstance(iid, iid, (void**)&msg) == kResultOk && msg);
    if (!msg) return;
    encodeLoadMessage(msg, path);
    if (cp) cp->notify(msg);
    msg->release();
  }
};

bool sameAudio(const std::vector<float>& a, const std::vector<float>& b) {
  if (a.size() != b.size()) return false;
  for (std::size_t i = 0; i < a.size(); ++i)
    if (std::fabs(a[i] - b[i]) > 1e-6f) return false;
  return true;
}

/// `blocks` blocks of `in` with the NAM on; the last output. The same history on every plug-in makes outputs comparable.
std::vector<float> runWithNam(Plug& p, const std::vector<float>& in, int blocks = 3) {
  Changes changes;
  changes.q.id = kNamBypass;
  changes.q.value = 0.0;
  std::vector<float> out;
  for (int i = 0; i < blocks; ++i) out = p.run(in, &changes);
  return out;
}

void test_load_model_message_loads_fixture(IPluginFactory* f) {
  const std::string model = (fs::path(NAM_DRIVE_FIXTURES) / "linear_delay3.nam").string();
  const auto in = tone(kBlock, 0.25f);
  ModelPlug none(f);
  const auto without = runWithNam(none.p, in);
  ModelPlug m(f);
  if (!m.cp) return;
  CHECK(m.rec.count() >= 1);   // the status sent on connect
  m.send(model);
  CHECK(m.rec.waitState(2));
  const ModelStatus st = m.rec.last();
  CHECK(st.state == 2 && st.name == "linear_delay3.nam" && st.error.empty());
  CHECK(m.p.state().modelPath == model);
  CHECK(differs(runWithNam(m.p, in), without));   // the model is in the chain
}

void test_missing_file_reports_error_and_passes_signal(IPluginFactory* f, const fs::path& scratch) {
  const auto in = tone(kBlock, 0.25f);
  ModelPlug ref(f);
  const auto without = runWithNam(ref.p, in);
  const fs::path notNam = scratch / "not-a-model.nam";
  std::ofstream(notNam) << "this is not a NAM model";
  const fs::path txt = scratch / "readme.txt";
  std::ofstream(txt) << "text";
  const std::string wrongPaths[] = {
    (scratch / "missing.nam").string(),
    notNam.string(),   // exists, but is not a model
    txt.string(),      // not a .nam
    (scratch / "caff\xC3\xA8 \xE2\x82\xAC \xF0\x9F\x8E\xB8" / "missing.nam").string(),   // non-ASCII, missing
  };
  for (const auto& path : wrongPaths) {
    ModelPlug m(f);
    if (!m.cp) return;
    m.send(path);
    CHECK(m.rec.waitState(3));
    const ModelStatus st = m.rec.last();
    CHECK(st.state == 3 && st.name.empty() && !st.error.empty());
    CHECK(m.p.state().modelPath == path);
    CHECK(sameAudio(runWithNam(m.p, in), without));   // passthrough: same output as with no model
  }
}

// A path over the limit never reaches NamDrive: the processor refuses it whole, sends no status and keeps passing the signal.
// (The strip's error for it is the controller's job, see doggystyle_controller_tests.) Needs no model: runs with NAM available
// or not (kNamEnabled).
void test_overlong_path_is_refused(IPluginFactory* f) {
  const auto in = tone(kBlock, 0.25f);
  ModelPlug ref(f);
  const auto without = runWithNam(ref.p, in);
  ModelPlug big(f);
  if (!big.cp) return;
  const std::size_t before = big.rec.count();
  big.send(std::string(kMaxMessageString + 1, 'a') + ".nam");
  usleep(50000);
  CHECK(big.rec.count() == before && big.p.state().modelPath.empty());
  CHECK(sameAudio(runWithNam(big.p, in), without));
}

void test_empty_path_unloads(IPluginFactory* f) {
  const std::string model = (fs::path(NAM_DRIVE_FIXTURES) / "linear_delay3.nam").string();
  const auto in = tone(kBlock, 0.25f);
  ModelPlug ref(f);
  const auto without = runWithNam(ref.p, in, 6);   // as many blocks as the plug-in under test runs, compressors included
  ModelPlug m(f);
  if (!m.cp) return;
  m.send(model);
  CHECK(m.rec.waitState(2));
  CHECK(differs(runWithNam(m.p, in, 2), without));
  m.send("");
  CHECK(m.rec.waitState(0));
  const ModelStatus st = m.rec.last();
  CHECK(st.state == 0 && st.name.empty() && st.error.empty());
  CHECK(m.p.state().modelPath.empty());
  runWithNam(m.p, in, 1);   // the audio thread adopts the "no model" at the start of a block
  CHECK(sameAudio(runWithNam(m.p, in, 3), without));
}

// NAM unavailable for now (kNamEnabled false, 2026-12-19): a "LoadModel" of a real model starts no load (every status says
// "no model", the path is still saved), and with NAM Bypass at 0 the output is the same as without a model, also from a
// project saved with NAM on and that model.
void test_nam_unavailable_loads_nothing(IPluginFactory* f) {
  if constexpr (kNamEnabled) {
    std::printf("  SKIP test_nam_unavailable_loads_nothing: only with NAM unavailable (kNamEnabled true)\n");
    return;
  }
  const std::string model = (fs::path(NAM_DRIVE_FIXTURES) / "linear_delay3.nam").string();
  const auto in = tone(kBlock, 0.25f);
  ModelPlug ref(f);
  const auto without = runWithNam(ref.p, in, 6);
  ModelPlug m(f);
  if (!m.cp) return;
  m.send(model);
  usleep(300000);   // time for a worker, were there one
  {
    std::lock_guard<std::mutex> lk(m.rec.mutex);
    CHECK(!m.rec.got.empty());
    for (const ModelStatus& st : m.rec.got) CHECK(st.state == 0 && st.name.empty() && st.error.empty());
  }
  CHECK(m.p.state().modelPath == model);
  CHECK(sameAudio(runWithNam(m.p, in, 6), without));
  // a project saved with NAM IN lit and the model
  ModelPlug project(f);
  if (!project.cp) return;
  PluginState st = project.p.state();
  st.params[kNamBypass] = 0.0;
  st.modelPath = model;
  CHECK(project.p.load(st) == kResultOk);
  usleep(300000);
  CHECK(project.rec.last().state == 0);
  const PluginState back = project.p.state();
  CHECK(back.params[kNamBypass] == 0.0 && back.modelPath == model);   // the project keeps what it saved
  CHECK(sameAudio(runWithNam(project.p, in, 6), without));
}
} // namespace

int main() {
  std::error_code ec;
  if (!fs::exists(DOGGYSTYLE_MODULE, ec)) {
    std::printf("SKIP: module not built: %s\n", DOGGYSTYLE_MODULE);
    return kSkip;
  }
  char scratch[] = "/tmp/doggystyle_module_XXXXXX";
  if (!mkdtemp(scratch)) return 1;
  // The module reads the user's RECALL MARKS mode at a state load (and its editor the preferences): a scratch config folder
  // (no Common.prefs in it: Auto), never the user's own.
  setenv("XDG_CONFIG_HOME", (fs::path(scratch) / "config").c_str(), 1);
  // Inside a bundle's folders, as a host loads it: VSTGUI finds Contents/Resources three levels above the binary.
  const fs::path moduleDir = fs::path(scratch) / "Doggystyle.vst3" / "Contents" / "x86_64-linux";
  fs::create_directories(moduleDir);
  const fs::path copy = moduleDir / fs::path(DOGGYSTYLE_MODULE).filename();
  fs::copy_file(DOGGYSTYLE_MODULE, copy);
  void* h = dlopen(copy.c_str(), RTLD_NOW | RTLD_LOCAL);
  if (!h) {
    std::fprintf(stderr, "dlopen failed: %s\n", dlerror());
    fs::remove_all(scratch);
    return 1;
  }
  auto entry = (EntryFn)dlsym(h, "ModuleEntry");
  auto exitFn = (ExitFn)dlsym(h, "ModuleExit");
  auto getFactory = (FactoryFn)dlsym(h, "GetPluginFactory");
  CHECK(entry && exitFn && getFactory);
  if (entry && exitFn && getFactory) {
    CHECK(entry(h));
    IPluginFactory* f = getFactory();
    CHECK(f != nullptr);
    if (f) {
      checkFactory(f);
      checkController(f);
      checkProcessor(f);
      checkDisplay(f);
      checkClearClips(f);
      checkClipsSticky(f);
      checkDisplayFiniteOnNan(f);
      checkModelConfig(f, moduleDir);
      if constexpr (kNamEnabled) {
        test_load_model_message_loads_fixture(f);
        test_missing_file_reports_error_and_passes_signal(f, scratch);
        test_empty_path_unloads(f);
      } else {
        // NAM unavailable (kNamEnabled, params.h): these load a model and come back with the constant. Model loading itself
        // stays covered by the shared NamDrive tests (nam_drive_tests).
        std::printf("  SKIP test_load_model_message_loads_fixture, test_missing_file_reports_error_and_passes_signal, "
                    "test_empty_path_unloads: only with NAM available (kNamEnabled false)\n");
      }
      test_overlong_path_is_refused(f);
      test_nam_unavailable_loads_nothing(f);   // prints its own skip line while NAM is available
      f->release();
    }
    CHECK(exitFn());
  }
  dlclose(h);
  fs::remove_all(scratch);
  std::printf("%s\n", g_failed ? "Module test FAILED" : "Module test OK");
  return g_failed ? 1 : 0;
}
