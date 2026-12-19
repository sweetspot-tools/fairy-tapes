#include "controller.h"
#include "params.h"
#include "messages.h"
#include "state.h"
#include "state_stream.h"
#include "fairy_ui/common_prefs.h"
#include "base/source/fstreamer.h"
#include "public.sdk/source/vst/vstparameters.h"
#include <cstdio>
#include <cstdlib>

namespace FairyTapes::Doggystyle {

namespace {

using Steinberg::Vst::ParameterInfo;

void asciiToStr128(const char* src, Steinberg::Vst::String128 dst) {
  int i = 0;
  for (; i < 127 && src[i]; ++i)
    dst[i] = static_cast<Steinberg::Vst::TChar>(static_cast<unsigned char>(src[i]));
  dst[i] = 0;
}

/// A continuous parameter shown in its own unit, on a linear or logarithmic scale.
class UnitParameter : public Steinberg::Vst::Parameter {
public:
  UnitParameter(const Steinberg::Vst::TChar* title, Steinberg::Vst::ParamID id, const Steinberg::Vst::TChar* units,
                double defaultNormalized, double min, double max, bool logarithmic, int decimals)
    : Parameter(title, id, units, defaultNormalized, 0, ParameterInfo::kCanAutomate),
      min_(min), max_(max), logarithmic_(logarithmic), decimals_(decimals) {}

  Steinberg::Vst::ParamValue toPlain(Steinberg::Vst::ParamValue n) const SMTG_OVERRIDE {
    return logarithmic_ ? logFromNorm(n, min_, max_) : min_ + std::clamp(n, 0.0, 1.0) * (max_ - min_);
  }
  Steinberg::Vst::ParamValue toNormalized(Steinberg::Vst::ParamValue plain) const SMTG_OVERRIDE {
    const double v = std::clamp(plain, min_, max_);
    return logarithmic_ ? std::log(v / min_) / std::log(max_ / min_) : (v - min_) / (max_ - min_);
  }
  void toString(Steinberg::Vst::ParamValue n, Steinberg::Vst::String128 string) const SMTG_OVERRIDE {
    char text[32];
    std::snprintf(text, sizeof text, "%.*f", decimals_, toPlain(n) + 0.0);   // + 0.0: never "-0.0"
    asciiToStr128(text, string);
  }
  bool fromString(const Steinberg::Vst::TChar* string, Steinberg::Vst::ParamValue& n) const SMTG_OVERRIDE {
    char text[32] = {};
    for (int i = 0; i < 31 && string[i]; ++i)
      text[i] = string[i] == ',' ? '.' : static_cast<char>(string[i]);
    char* end = nullptr;
    const double v = std::strtod(text, &end);
    if (end == text)
      return false;
    n = toNormalized(v);
    return true;
  }

private:
  double min_, max_;
  bool logarithmic_;
  int decimals_;
};

} // namespace

Steinberg::tresult PLUGIN_API Controller::initialize(Steinberg::FUnknown* context) {
  const auto result = EditController::initialize(context);
  if (result != Steinberg::kResultOk)
    return result;

  double d[kNumParams];
  fillDefaultParams(d);
  const auto automate = ParameterInfo::kCanAutomate;
  const auto toggle = [&](const Steinberg::Vst::TChar* title, Steinberg::Vst::ParamID id, int flags) {
    parameters.addParameter(title, nullptr, 1, d[id], flags, static_cast<Steinberg::int32>(id));
  };
  const auto unit = [&](const Steinberg::Vst::TChar* title, Steinberg::Vst::ParamID id,
                        const Steinberg::Vst::TChar* units, double min, double max, bool log, int decimals) {
    parameters.addParameter(new UnitParameter(title, id, units, d[id], min, max, log, decimals));
  };
  const auto percent = [&](const Steinberg::Vst::TChar* title, Steinberg::Vst::ParamID id) {
    unit(title, id, STR16("%"), 0.0, 100.0, false, 0);
  };

  // Registered in ParamID order so that index == id.
  toggle(STR16("Bypass"), kBypass, automate | ParameterInfo::kIsBypass);
  unit(STR16("Input"), kInput, STR16("dB"), -kGainRangeDb, kGainRangeDb, false, 1);
  percent(STR16("Slap Amount"), kSlapAmount);

  auto* ratio = new Steinberg::Vst::StringListParameter(STR16("Slap Ratio"), kSlapRatio);
  for (const char* name : {"4", "8", "12", "20", "All"}) {
    Steinberg::Vst::String128 s;
    asciiToStr128(name, s);
    ratio->appendString(s);
  }
  ratio->getInfo().defaultNormalizedValue = d[kSlapRatio];
  ratio->setNormalized(d[kSlapRatio]);
  parameters.addParameter(ratio);

  unit(STR16("Slap Attack"), kSlapAttack, STR16("ms"), 0.02, 0.8, true, 2);
  unit(STR16("Slap Release"), kSlapRelease, STR16("ms"), 20.0, 1100.0, true, 0);
  percent(STR16("Thump Amount"), kThumpAmount);
  unit(STR16("Thump Attack"), kThumpAttack, STR16("ms"), 5.0, 60.0, true, 1);
  unit(STR16("Thump Release"), kThumpRelease, STR16("ms"), 40.0, 800.0, true, 0);
  unit(STR16("Detector HP"), kDetectorHp, STR16("Hz"), 20.0, 250.0, true, 0);
  percent(STR16("Blend (Slap-Thump)"), kBlend);
  percent(STR16("Mix"), kMix);
  toggle(STR16("NAM Bypass"), kNamBypass, automate);
  percent(STR16("NAM Drive"), kNamDrive);
  unit(STR16("Output"), kOutput, STR16("dB"), -kGainRangeDb, kGainRangeDb, false, 1);

  // Display parameters (processor -> editor), outside the persistent table.
  const auto display = ParameterInfo::kIsReadOnly | ParameterInfo::kIsHidden;
  parameters.addParameter(STR16("Meter In L"), nullptr, 0, 0.0, display, kMeterInL);
  parameters.addParameter(STR16("Meter In R"), nullptr, 0, 0.0, display, kMeterInR);
  parameters.addParameter(STR16("Meter Out L"), nullptr, 0, 0.0, display, kMeterOutL);
  parameters.addParameter(STR16("Meter Out R"), nullptr, 0, 0.0, display, kMeterOutR);
  parameters.addParameter(STR16("Slap Reduction"), nullptr, 0, 0.0, display, kReductionSlap);
  parameters.addParameter(STR16("Thump Reduction"), nullptr, 0, 0.0, display, kReductionThump);
  parameters.addParameter(STR16("Clip In"), nullptr, 1, 0.0, display, kClipIn);
  parameters.addParameter(STR16("Clip Out"), nullptr, 1, 0.0, display, kClipOut);
  // Writable (no kIsReadOnly): the editor sets it to 1 to clear the clip LEDs, the processor answers 0.
  parameters.addParameter(STR16("Clear Clips"), nullptr, 1, 0.0, ParameterInfo::kIsHidden, kClearClips);

  return Steinberg::kResultOk;
}

Steinberg::tresult PLUGIN_API Controller::setParamNormalized(Steinberg::Vst::ParamID id,
                                                             Steinberg::Vst::ParamValue value) {
  if (id >= kMeterBase && id < kClearClips)
    displayBeat_.fetch_add(1, std::memory_order_relaxed);
  return EditController::setParamNormalized(id, value);
}

Steinberg::tresult PLUGIN_API Controller::setComponentState(Steinberg::IBStream* state) {
  std::vector<uint8_t> bytes;
  if (!readStateBytes(state, bytes))
    return Steinberg::kResultFalse;
  PluginState st;
  defaultState(st);
  if (!deserializeState(bytes.data(), bytes.size(), st))
    return Steinberg::kResultFalse;
  // RECALL MARKS of the user (Common.prefs, never the state's): Auto marks the values just loaded, Manual keeps the saved
  // marks (as the processor).
  applyRecallOnLoad(st, FairyTapes::Ui::commonRecallMode());
  for (int i = 0; i < kNumParams; ++i)
    setParamNormalized(static_cast<Steinberg::Vst::ParamID>(i), st.params[i]);
  bool generated = false;
  Decor copy;
  {
    std::lock_guard<std::mutex> lk(decorMutex_);
    // No seed in the state (v1 or 0): keep the one already known (usually the processor's, sent from its setState);
    // with none, generate one and tell the processor.
    if (st.decor.seed == 0) st.decor.seed = decor_.seed;
    generated = ensureSeed(st.decor);
    decor_ = std::move(st.decor);
    copy = decor_;
  }
  ++decorRevision_;
  if (generated) sendDecor(copy);
  {
    std::lock_guard<std::mutex> lk(modelMutex_);
    modelPath_ = st.modelPath;
  }
  return Steinberg::kResultOk;
}

Steinberg::tresult PLUGIN_API Controller::notify(Steinberg::Vst::IMessage* message) {
  ModelStatus ms;
  if (decodeStatusMessage(message, ms)) {
    std::lock_guard<std::mutex> lk(modelMutex_);
    modelStatus_ = std::move(ms);
    return Steinberg::kResultOk;
  }
  Decor d;
  if (!decodeDecorMessage(message, d))
    return EditController::notify(message);
  {
    std::lock_guard<std::mutex> lk(decorMutex_);
    if (d.seed == 0) d.seed = decor_.seed;
    decor_ = std::move(d);
  }
  ++decorRevision_;
  return Steinberg::kResultOk;
}

void Controller::requestModelLoad(const std::string& path) {
  if (path.size() > kMaxMessageString) {   // the processor would refuse it whole: show the error, send nothing
    std::lock_guard<std::mutex> lk(modelMutex_);
    // The model loaded just before still plays: remember its name for the strip (a refusal after another refusal keeps
    // it). After a failure, while loading or with no model nothing is known to play.
    const bool afterRefusal = modelStatus_.state == 3 && modelStatus_.error == kPathTooLongError;
    if (modelStatus_.state == 2) keptName_ = modelStatus_.name;
    else if (!afterRefusal) keptName_.clear();
    modelStatus_.state = 3;
    modelStatus_.gpu = false;
    modelStatus_.name.clear();
    modelStatus_.error = kPathTooLongError;
    return;   // modelPath_ stays: the processor still has the previous model
  }
  Steinberg::Vst::IMessage* msg = getPeer() ? allocateMessage() : nullptr;
  {
    std::lock_guard<std::mutex> lk(modelMutex_);
    modelPath_ = path;
    keptName_.clear();   // a new model is asked for: the old one is no longer "kept"
    // "loading" only when a request really goes out; the processor's status answers it.
    modelStatus_.state = (msg && !path.empty()) ? 1 : 0;
    modelStatus_.gpu = false;
    modelStatus_.error.clear();
    if (path.empty() || !msg)
      modelStatus_.name.clear();
  }
  if (!msg)
    return;
  encodeLoadMessage(msg, path);
  sendMessage(msg);
  msg->release();
}

std::string Controller::modelPath() const { std::lock_guard<std::mutex> lk(modelMutex_); return modelPath_; }
std::string Controller::modelName() const { std::lock_guard<std::mutex> lk(modelMutex_); return modelStatus_.name; }
std::string Controller::modelError() const { std::lock_guard<std::mutex> lk(modelMutex_); return modelStatus_.error; }
bool Controller::modelGpu() const { std::lock_guard<std::mutex> lk(modelMutex_); return modelStatus_.state == 2 && modelStatus_.gpu; }
int Controller::modelState() const { std::lock_guard<std::mutex> lk(modelMutex_); return modelStatus_.state; }
std::string Controller::keptModelName() const { std::lock_guard<std::mutex> lk(modelMutex_); return keptName_; }

Decor Controller::decor() {
  bool generated = false;
  Decor copy;
  {
    std::lock_guard<std::mutex> lk(decorMutex_);
    generated = ensureSeed(decor_);
    copy = decor_;
  }
  if (generated) {
    ++decorRevision_;
    sendDecor(copy);
  }
  return copy;
}

void Controller::editDecor(Decor d) {
  sanitizeDecor(d);
  {
    std::lock_guard<std::mutex> lk(decorMutex_);
    if (d.seed == 0) d.seed = decor_.seed;
    ensureSeed(d);
    decor_ = d;
  }
  ++decorRevision_;
  sendDecor(d);
  // Not a parameter: tell the host the project changed so the new decor gets saved.
  if (Steinberg::FUnknownPtr<Steinberg::Vst::IComponentHandler2> handler2{componentHandler})
    handler2->setDirty(true);
}

void Controller::sendDecor(const Decor& d) {
  if (!getPeer())
    return;
  Steinberg::Vst::IMessage* msg = allocateMessage();
  if (!msg)
    return;
  encodeDecorMessage(msg, d);
  sendMessage(msg);
  msg->release();
}

} // namespace FairyTapes::Doggystyle
