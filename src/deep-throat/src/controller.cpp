/**
 * Fairy Tapes · Deep Throat — VST3 Edit Controller implementation.
 */

#include "controller.h"
#include "messages.h"
#include "state.h"
#include "state_stream.h"
#include "ui/editor.h"
#include "fairy_ui/common_prefs.h"
#include "value_format.h"
#include "pluginterfaces/base/ibstream.h"
#include "public.sdk/source/vst/vstparameters.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

namespace FairyTapes::DeepThroat {

namespace {
using Steinberg::Vst::ParameterInfo;

void asciiToStr128(const char* src, Steinberg::Vst::String128 dst) {
  int i = 0;
  for (; i < 127 && src[i]; ++i)
    dst[i] = static_cast<Steinberg::Vst::TChar>(static_cast<unsigned char>(src[i]));
  dst[i] = 0;
}

// ASCII copy of a host string (non-ASCII characters become '?'), lower-cased, trimmed.
void str128ToLowerAscii(const Steinberg::Vst::TChar* src, char* dst, int size) {
  int n = 0;
  for (int i = 0; src && src[i] && n < size - 1; ++i)
    dst[n++] = src[i] < 128 ? (char)std::tolower((unsigned char)src[i]) : '?';
  dst[n] = 0;
  while (n > 0 && std::isspace((unsigned char)dst[n - 1])) dst[--n] = 0;
}

// Leading number of the text (units after it are ignored).
bool parseNumber(const char* text, double& out) {
  char* end = nullptr;
  out = std::strtod(text, &end);
  return end != text && std::isfinite(out);
}

bool isSwitch(Steinberg::Vst::ParamID tag) {
  switch (tag) {
  case kBypass: case kDeEssListen: case kBreathListen: case kRiderIn: case kBreathIn:
  case kEqIn: case kDeEssIn: case kCompIn: case kToneIn:
    return true;
  default:
    return false;
  }
}

// Stepped choice parameter: entries are given in order, norm = index / (count - 1).
void addChoice(Steinberg::Vst::ParameterContainer& params, const Steinberg::Vst::TChar* title,
               Steinberg::Vst::ParamID id, std::initializer_list<const Steinberg::Vst::TChar*> items,
               double defaultNorm) {
  auto* p = new Steinberg::Vst::StringListParameter(title, id);
  for (const auto* s : items)
    p->appendString(s);
  p->getInfo().defaultNormalizedValue = defaultNorm;
  p->setNormalized(defaultNorm);
  params.addParameter(p);
}
} // namespace

Steinberg::tresult PLUGIN_API Controller::initialize(Steinberg::FUnknown* context) {
  auto result = EditController::initialize(context);
  if (result != Steinberg::kResultOk)
    return result;

  double d[kNumParams];
  loadDefaults(d);
  const auto automate = ParameterInfo::kCanAutomate;
  // Registered in ParamID order so that index == id.
  parameters.addParameter(STR16("Bypass"), nullptr, 1, d[kBypass],
                          automate | ParameterInfo::kIsBypass, kBypass);
  addChoice(parameters, STR16("Mode"), kMode, {STR16("Speak"), STR16("Sing"), STR16("Puke")}, d[kMode]);
  parameters.addParameter(STR16("Input"), STR16("dB"), 0, d[kInput], automate, kInput);
  parameters.addParameter(STR16("Rider Target"), STR16("dBFS"), 0, d[kRiderTarget], automate, kRiderTarget);
  parameters.addParameter(STR16("Rider Range"), STR16("%"), 0, d[kRiderRange], automate, kRiderRange);
  parameters.addParameter(STR16("Breath"), STR16("%"), 0, d[kBreathAmount], automate, kBreathAmount);
  parameters.addParameter(STR16("De-ess"), STR16("%"), 0, d[kDeEssAmount], automate, kDeEssAmount);
  parameters.addParameter(STR16("De-ess Listen"), nullptr, 1, d[kDeEssListen], automate, kDeEssListen);
  parameters.addParameter(STR16("Compressor"), STR16("%"), 0, d[kCompAmount], automate, kCompAmount);
  parameters.addParameter(STR16("Tone"), STR16("%"), 0, d[kTone], automate, kTone);
  parameters.addParameter(STR16("Output"), STR16("dB"), 0, d[kOutput], automate, kOutput);
  parameters.addParameter(STR16("Rider In"), nullptr, 1, d[kRiderIn], automate, kRiderIn);
  parameters.addParameter(STR16("Breath In"), nullptr, 1, d[kBreathIn], automate, kBreathIn);
  parameters.addParameter(STR16("EQ In"), nullptr, 1, d[kEqIn], automate, kEqIn);
  parameters.addParameter(STR16("De-ess In"), nullptr, 1, d[kDeEssIn], automate, kDeEssIn);
  parameters.addParameter(STR16("Comp In"), nullptr, 1, d[kCompIn], automate, kCompIn);
  parameters.addParameter(STR16("Tone In"), nullptr, 1, d[kToneIn], automate, kToneIn);
  parameters.addParameter(STR16("Breath Sensitivity"), STR16("%"), 0, d[kBreathSens], automate, kBreathSens);
  parameters.addParameter(STR16("Breath Listen"), nullptr, 1, d[kBreathListen], automate, kBreathListen);
  parameters.addParameter(STR16("De-ess Freq"), STR16("Hz"), 0, d[kDeEssFreq], automate, kDeEssFreq);
  parameters.addParameter(STR16("Comp Mix"), STR16("%"), 0, d[kCompMix], automate, kCompMix);
  addChoice(parameters, STR16("Comp Ratio"), kCompRatio,
            {STR16("AUTO"), STR16("2:1"), STR16("3:1"), STR16("4:1"), STR16("6:1"), STR16("8:1"),
             STR16("10:1"), STR16("20:1")},
            d[kCompRatio]);
  addChoice(parameters, STR16("Comp Dist"), kCompDist,
            {STR16("AUTO"), STR16("OFF"), STR16("Dist 2"), STR16("Dist 3")}, d[kCompDist]);
  addChoice(parameters, STR16("Comp SC HPF"), kCompHpf, {STR16("OFF"), STR16("80 Hz"), STR16("150 Hz")},
            d[kCompHpf]);
  parameters.addParameter(STR16("EQ Amount"), STR16("%"), 0, d[kEqAmount], automate, kEqAmount);

  // Hidden read-only display values (processor -> editor), normalized 0..1 (see display.h).
  const auto display = ParameterInfo::kIsReadOnly | ParameterInfo::kIsHidden;
  parameters.addParameter(STR16("Display In L"), nullptr, 0, 0.0, display, kDispInL);
  parameters.addParameter(STR16("Display In R"), nullptr, 0, 0.0, display, kDispInR);
  parameters.addParameter(STR16("Display Out L"), nullptr, 0, 0.0, display, kDispOutL);
  parameters.addParameter(STR16("Display Out R"), nullptr, 0, 0.0, display, kDispOutR);
  parameters.addParameter(STR16("Display GR"), nullptr, 0, 0.0, display, kDispGr);
  parameters.addParameter(STR16("Display Voice"), nullptr, 0, 0.0, display, kDispVoice);
  parameters.addParameter(STR16("Display Rider"), nullptr, 0, 0.5, display, kDispRider);
  parameters.addParameter(STR16("Display Breath"), nullptr, 0, 0.0, display, kDispBreath);
  parameters.addParameter(STR16("Display Clip In"), nullptr, 1, 0.0, display, kDispClipIn);
  parameters.addParameter(STR16("Display Clip Out"), nullptr, 1, 0.0, display, kDispClipOut);
  // Writable (no kIsReadOnly): the editor sets it to 1 to clear the clip LEDs, the processor resets it to 0.
  parameters.addParameter(STR16("Clear Clips"), nullptr, 1, 0.0, ParameterInfo::kIsHidden, kClearClips);

  return Steinberg::kResultOk;
}

Steinberg::tresult PLUGIN_API Controller::setComponentState(Steinberg::IBStream* state) {
  std::vector<uint8_t> bytes;
  if (!readStateBytes(state, bytes))
    return Steinberg::kResultFalse;
  double values[kNumParams];
  Decor st;
  if (!deserializeState(bytes.data(), bytes.size(), values, st))
    return Steinberg::kResultFalse;
  // RECALL MARKS of the user (Common.prefs, never the state's): Auto marks the values just loaded, Manual keeps the saved
  // marks (as the processor).
  applyRecallOnLoad(values, st, FairyTapes::Ui::commonRecallMode());
  for (int i = 0; i < (int)kNumParams; ++i)
    setParamNormalized((Steinberg::Vst::ParamID)i, values[i]);
  bool generated = false;
  Decor copy;
  LatencyMode before;
  {
    std::lock_guard<std::mutex> lk(decor_mutex_);
    before = decor_.behaviour.latency;
    // No seed in the state (v1 or 0): keep the one already known (usually the processor's, sent from its setState);
    // with none, generate one and tell the processor.
    if (st.seed == 0) st.seed = decor_.seed;
    generated = ensureSeed(st);
    decor_ = std::move(st);
    copy = decor_;
  }
  ++decor_revision_;
  if (generated) sendDecor(copy);
  latencyMaybeChanged(before, copy.behaviour.latency);
  return Steinberg::kResultOk;
}

Steinberg::tresult PLUGIN_API Controller::notify(Steinberg::Vst::IMessage* message) {
  Decor d;
  if (!decodeDecorMessage(message, d))
    return EditController::notify(message);
  LatencyMode before;
  const LatencyMode after = d.behaviour.latency;
  {
    std::lock_guard<std::mutex> lk(decor_mutex_);
    before = decor_.behaviour.latency;
    if (d.seed == 0) d.seed = decor_.seed;
    decor_ = std::move(d);
  }
  ++decor_revision_;
  latencyMaybeChanged(before, after);   // a state the host gave the processor only
  return Steinberg::kResultOk;
}

Decor Controller::decor() {
  bool generated = false;
  Decor copy;
  {
    std::lock_guard<std::mutex> lk(decor_mutex_);
    generated = ensureSeed(decor_);
    copy = decor_;
  }
  if (generated) {
    ++decor_revision_;
    sendDecor(copy);
  }
  return copy;
}

void Controller::editDecor(Decor d) {
  sanitizeDecor(d);
  LatencyMode before;
  {
    std::lock_guard<std::mutex> lk(decor_mutex_);
    before = decor_.behaviour.latency;
    if (d.seed == 0) d.seed = decor_.seed;
    ensureSeed(d);
    decor_ = d;
  }
  ++decor_revision_;
  sendDecor(d);   // the processor keeps the new LATENCY for its next preparation
  // Not a parameter: tell the host the project changed so the new decor gets saved.
  if (Steinberg::FUnknownPtr<Steinberg::Vst::IComponentHandler2> handler2{componentHandler})
    handler2->setDirty(true);
  latencyMaybeChanged(before, d.behaviour.latency);
}

void Controller::latencyMaybeChanged(LatencyMode before, LatencyMode after) {
  // The host deactivates the processor, which prepares the engine for the new LATENCY in setActive / setupProcessing,
  // and reads the latency again.
  if (before != after && componentHandler)
    componentHandler->restartComponent(Steinberg::Vst::kLatencyChanged);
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

Steinberg::tresult PLUGIN_API Controller::setParamNormalized(Steinberg::Vst::ParamID tag, Steinberg::Vst::ParamValue value) {
  // Only the processor's display values: kClearClips is also written by the editor itself (a clip click).
  if (tag >= kMeterBase && tag < kNumDisplayIDs) display_beat_.fetch_add(1, std::memory_order_relaxed);
  return EditController::setParamNormalized(tag, value);
}

Steinberg::IPlugView* PLUGIN_API Controller::createView(Steinberg::FIDString name) {
  if (name && std::strcmp(name, Steinberg::Vst::ViewType::kEditor) == 0)
    return new Ui::Editor(this);
  return nullptr;
}

Steinberg::tresult PLUGIN_API Controller::getParamStringByValue(Steinberg::Vst::ParamID tag,
    Steinberg::Vst::ParamValue v, Steinberg::Vst::String128 string) {
  switch (tag) {
  case kBypass:
  case kDeEssListen:
  case kBreathListen:
  case kRiderIn:
  case kBreathIn:
  case kEqIn:
  case kDeEssIn:
  case kCompIn:
  case kToneIn:
    asciiToStr128(v >= 0.5 ? "On" : "Off", string);
    return Steinberg::kResultOk;
  default:
    break;
  }
  if (isKnobParam(tag)) {   // the same text the editor prints under the knob (value_format.h)
    asciiToStr128(formatKnobValue(tag, v).c_str(), string);
    return Steinberg::kResultOk;
  }
  // choice lists: the StringListParameter formats itself
  return EditController::getParamStringByValue(tag, v, string);
}

Steinberg::tresult PLUGIN_API Controller::getParamValueByString(Steinberg::Vst::ParamID tag,
    Steinberg::Vst::TChar* string, Steinberg::Vst::ParamValue& valueNormalized) {
  char text[128];
  str128ToLowerAscii(string, text, (int)sizeof(text));
  const char* t = text;
  while (std::isspace((unsigned char)*t)) ++t;
  double x = 0.0;
  double n = 0.0;
  if (isSwitch(tag)) {
    if (std::strcmp(t, "on") == 0) n = 1.0;
    else if (std::strcmp(t, "off") == 0) n = 0.0;
    else if (parseNumber(t, x)) n = x >= 0.5 ? 1.0 : 0.0;
    else return Steinberg::kResultFalse;
    valueNormalized = n;
    return Steinberg::kResultOk;
  }
  if (isKnobParam(tag)) {   // the knob's own units, as the editor reads a typed value (value_format.h)
    if (!parseKnobValue(tag, t, n)) return Steinberg::kResultFalse;
    valueNormalized = n;
    return Steinberg::kResultOk;
  }
  // choice lists: the StringListParameter matches its entries
  return EditController::getParamValueByString(tag, string, valueNormalized);
}

} // namespace FairyTapes::DeepThroat
