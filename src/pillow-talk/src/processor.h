/**
 * Fairy Tapes · Pillow Talk — VST3 Audio Processor.
 * Buses: main stereo in, optional stereo sidechain (aux, inactive by default), stereo out.
 * The signal chain lives in Engine (engine.h); state helpers in state.h.
 * The instance decor (wear seed, screw angles, tape texts: state v2; behaviour settings of the back: v3; recall marks: v4,
 * set at a project load by applyRecallOnLoad or by the editor's "Mark now") is saved here
 * and exchanged with the controller through "Decor" messages (messages.h); process() never touches it, it only reads
 * the tempo fallback (an atomic copy, updated with the decor) for the Sync notes when the host sends no tempo.
 */

#pragma once

#include "cids.h"
#include "engine.h"
#include "params.h"
#include "state.h"
#include "public.sdk/source/vst/vstaudioeffect.h"
#include <atomic>
#include <mutex>

namespace FairyTapes::PillowTalk {

class Processor : public Steinberg::Vst::AudioEffect {
public:
  Processor();
  ~Processor() override = default;

  Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override;
  Steinberg::tresult PLUGIN_API setActive(Steinberg::TBool state) override;
  Steinberg::tresult PLUGIN_API setBusArrangements(
    Steinberg::Vst::SpeakerArrangement* inputs, Steinberg::int32 numIns,
    Steinberg::Vst::SpeakerArrangement* outputs, Steinberg::int32 numOuts) override;
  Steinberg::uint32 PLUGIN_API getTailSamples() override;
  Steinberg::tresult PLUGIN_API process(Steinberg::Vst::ProcessData& data) override;
  Steinberg::tresult PLUGIN_API setState(Steinberg::IBStream* state) override;
  Steinberg::tresult PLUGIN_API getState(Steinberg::IBStream* state) override;
  Steinberg::tresult PLUGIN_API connect(Steinberg::Vst::IConnectionPoint* other) override;
  Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override;

private:
  void sendDecor();
  void publishDisplay(Steinberg::Vst::ProcessData& data);
  void updateParamsFromChanges(Steinberg::Vst::IParameterChanges* changes);

  double param_value_[kNumParams];
  Engine engine_;
  DisplayRateLimiter display_limiter_;
  DisplayAccumulator display_acc_;
  LevelAccumulator level_acc_;
  bool clear_clips_requested_ = false;
  bool clear_clips_ack_ = false;

  std::mutex decor_mutex_;   // setState/getState/notify may come from different non-audio threads
  Decor decor_;              // seed generated in the constructor or when a state has none
  std::atomic<double> fallback_bpm_{kFallbackBpm};   // decor_.behaviour.tempoFallbackBpm, read by process()
};

} // namespace FairyTapes::PillowTalk
