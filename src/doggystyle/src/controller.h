/**
 * Fairy Tapes · Doggystyle — VST3 Edit Controller: parameters only, no editor (the host shows its own list).
 */

#pragma once

#include "cids.h"
#include "params.h"
#include "state.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include <atomic>
#include <cstdint>
#include <mutex>

namespace FairyTapes::Doggystyle {

class Controller : public Steinberg::Vst::EditController {
public:
  Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override;
  Steinberg::tresult PLUGIN_API setComponentState(Steinberg::IBStream* state) override;
  Steinberg::tresult PLUGIN_API setParamNormalized(Steinberg::Vst::ParamID id, Steinberg::Vst::ParamValue value) override;

  // "Decor" from the processor (after setState and on connect).
  Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override;

  // Editor side (UI thread). decor() first makes sure a seed exists (generated and sent to the processor if the
  // controller still has none); decorRevision() changes whenever the decor does, so the editor can poll it.
  Decor decor();
  std::uint32_t decorRevision() const { return decorRevision_.load(); }
  // The editor changed the decor: sanitized, kept, sent to the processor, and the host is told the project is dirty.
  void editDecor(Decor d);

  /// Counts the writes of the meter, reduction and clip parameters; the editor polls it to know when to redraw.
  std::uint32_t displayBeat() const { return displayBeat_.load(std::memory_order_relaxed); }

private:
  void sendDecor(const Decor& d);

  mutable std::mutex decorMutex_;   // notify() may arrive on another thread
  Decor decor_;                     // seed 0 until the processor or a state provides one
  std::atomic<std::uint32_t> decorRevision_{0};
  std::atomic<std::uint32_t> displayBeat_{0};
};

} // namespace FairyTapes::Doggystyle
