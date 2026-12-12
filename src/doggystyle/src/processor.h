/**
 * Fairy Tapes · Doggystyle — VST3 Audio Processor.
 * Input → [Slap | Thump] → Blend → Mix with the dry signal → NAM (optional) → Output. No latency.
 */

#pragma once

#include "chain.h"
#include "cids.h"
#include "display.h"
#include "params.h"
#include "public.sdk/source/vst/vstaudioeffect.h"
#include <string>

namespace FairyTapes::Doggystyle {

class Processor : public Steinberg::Vst::AudioEffect {
public:
  Processor();

  Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override;
  Steinberg::tresult PLUGIN_API setActive(Steinberg::TBool state) override;
  Steinberg::tresult PLUGIN_API setBusArrangements(
    Steinberg::Vst::SpeakerArrangement* inputs, Steinberg::int32 numIns,
    Steinberg::Vst::SpeakerArrangement* outputs, Steinberg::int32 numOuts) override;
  Steinberg::tresult PLUGIN_API process(Steinberg::Vst::ProcessData& data) override;
  Steinberg::tresult PLUGIN_API setState(Steinberg::IBStream* state) override;
  Steinberg::tresult PLUGIN_API getState(Steinberg::IBStream* state) override;

private:
  void updateParamsFromChanges(Steinberg::Vst::IParameterChanges* changes);
  void publishDisplay(Steinberg::Vst::ProcessData& data, const DisplayValues& block);
  void requestModel(const std::string& path);   // message thread; UTF-8, empty = no model
  void loadModel();                             // asks NamDrive for modelPath_ at the current rate

  double params_[kNumParams];
  Chain chain_;
  std::string configModel_;   // from doggystyle.json, used while the project has no model of its own
  std::string modelPath_;     // saved in the state
  double modelRate_ = 0.0;    // rate set by setActive; 0 until then, and no model is requested before it
  DisplayRateLimiter displayLimiter_;
  DisplayAccumulator displayAcc_;
  bool clearClipsRequested_ = false;
  bool clearClipsAck_ = false;
  bool prepared_ = false;
};

} // namespace FairyTapes::Doggystyle
