/**
 * Fairy Tapes · Deep Throat — VST3 Edit Controller (parameters; the editor (ui/editor.h) is created by createView).
 * Keeps a copy of the instance decor (wear seed, screw angles, tape texts) for the editor; the processor saves it.
 * The two copies meet through "Decor" messages (messages.h), never on the audio thread.
 * The decor also carries the BEHAVIOUR settings of the back (state v3): LATENCY (spec 9b), and the recall marks with
 * RECALL MARKS (state v4, set at a project load by applyRecallOnLoad). Whenever the LATENCY this controller knows changes
 * (an editor edit, a state, the processor's decor), it asks the host once for restartComponent(kLatencyChanged): the
 * processor applies the setting when the host prepares it again.
 * Display values (kDisp*, not the kClearClips trigger; written by the processor every ~16 ms and passed on by the host through setParamNormalized) are
 * counted (displayBeat), the same value again included: the editor sees from it that processing has stopped.
 */

#pragma once

#include "cids.h"
#include "params.h"
#include "state.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include <atomic>
#include <mutex>

namespace FairyTapes::DeepThroat {

class Controller : public Steinberg::Vst::EditController {
public:
  Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override;
  Steinberg::tresult PLUGIN_API setComponentState(Steinberg::IBStream* state) override;
  Steinberg::tresult PLUGIN_API getParamStringByValue(Steinberg::Vst::ParamID tag,
      Steinberg::Vst::ParamValue valueNormalized, Steinberg::Vst::String128 string) override;
  // Parses typed values ("+6 dB", "6500 Hz", "50 %", "On", choice names); units are optional.
  Steinberg::tresult PLUGIN_API getParamValueByString(Steinberg::Vst::ParamID tag,
      Steinberg::Vst::TChar* string, Steinberg::Vst::ParamValue& valueNormalized) override;
  // "Decor" from the processor (after setState and on connect).
  Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override;
  // Counts the display values the host passes on (displayBeat), then stores the value as usual.
  Steinberg::tresult PLUGIN_API setParamNormalized(Steinberg::Vst::ParamID tag, Steinberg::Vst::ParamValue value) override;
  // The editor for ViewType::kEditor (owned by the caller), nullptr for any other view.
  Steinberg::IPlugView* PLUGIN_API createView(Steinberg::FIDString name) override;

  // Editor side (UI thread). decor() first makes sure a seed exists (generated and sent to the processor if the
  // controller still has none); decorRevision() changes whenever the decor does, so the editor can poll it.
  Decor decor();
  uint32_t decorRevision() const { return decor_revision_.load(); }
  // An editor edit (screw angle, tape text, re-roll): sanitized, kept, sent to the processor, project marked dirty.
  // Seed 0 keeps the current seed.
  void editDecor(Decor d);
  // How many display values (kDisp*, not kClearClips) the host has written so far; unchanged while processing is stopped.
  uint32_t displayBeat() const { return display_beat_.load(std::memory_order_relaxed); }

private:
  void sendDecor(const Decor& d);
  // After the decor changed from `before` to `after`: restartComponent(kLatencyChanged) if LATENCY differs.
  void latencyMaybeChanged(LatencyMode before, LatencyMode after);

  mutable std::mutex decor_mutex_;   // notify() may arrive on another thread
  Decor decor_;                      // seed 0 until the processor or a state provides one
  std::atomic<uint32_t> decor_revision_{0};
  std::atomic<uint32_t> display_beat_{0};
};

} // namespace FairyTapes::DeepThroat
