/**
 * Fairy Tapes · Doggystyle — VST3 Audio Processor.
 * Input → [Slap | Thump] → Blend → Mix with the dry signal → NAM (optional) → Output. No latency.
 */

#pragma once

#include "chain.h"
#include "cids.h"
#include "display.h"
#include "params.h"
#include "state.h"
#include "public.sdk/source/vst/vstaudioeffect.h"
#include <mutex>
#include <string>

namespace FairyTapes::Doggystyle {

class Processor : public Steinberg::Vst::AudioEffect {
public:
  Processor();
  ~Processor() override;

  Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override;
  Steinberg::tresult PLUGIN_API setActive(Steinberg::TBool state) override;
  Steinberg::tresult PLUGIN_API setBusArrangements(
    Steinberg::Vst::SpeakerArrangement* inputs, Steinberg::int32 numIns,
    Steinberg::Vst::SpeakerArrangement* outputs, Steinberg::int32 numOuts) override;
  Steinberg::tresult PLUGIN_API process(Steinberg::Vst::ProcessData& data) override;
  Steinberg::tresult PLUGIN_API setState(Steinberg::IBStream* state) override;
  Steinberg::tresult PLUGIN_API getState(Steinberg::IBStream* state) override;
  Steinberg::tresult PLUGIN_API connect(Steinberg::Vst::IConnectionPoint* other) override;
  Steinberg::tresult PLUGIN_API disconnect(Steinberg::Vst::IConnectionPoint* other) override;
  Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override;

private:
  void updateParamsFromChanges(Steinberg::Vst::IParameterChanges* changes);
  void publishDisplay(Steinberg::Vst::ProcessData& data, const DisplayValues& block);
  void sendDecor();                             // message thread; tells the controller the decor
  void requestModel(const std::string& path);   // message thread; UTF-8, empty = no model
  void sendModelStatus();                       // any non-audio thread; tells the controller how the load is going
  void loadModel();                             // asks NamDrive for modelPath_ at the current rate (modelMutex_ held)

  double params_[kNumParams];
  Chain chain_;
  std::string configModel_;   // from doggystyle.json, used while the project has no model of its own
  // The model path and the rate it was asked for: written by requestModel (initialize, setState, the LoadModel message)
  // and setActive, read by getState, possibly on different non-audio threads; guarded by modelMutex_ (process() never
  // touches them).
  std::mutex modelMutex_;
  std::string modelPath_;     // saved in the state
  double modelRate_ = 0.0;    // rate set by setActive; 0 until then, and no model is requested before it
  DisplayRateLimiter displayLimiter_;
  DisplayAccumulator displayAcc_;
  bool clearClipsRequested_ = false;
  bool clearClipsAck_ = false;
  bool prepared_ = false;
  std::mutex peerMutex_;    // the load worker sends the status while connect/disconnect change the peer
  std::mutex decorMutex_;   // setState/getState/notify may come from different non-audio threads
  Decor decor_;             // seed generated in the constructor or when a state has none; process() never touches it
};

} // namespace FairyTapes::Doggystyle
