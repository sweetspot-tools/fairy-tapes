/**
 * Fairy Tapes · Doggystyle — VST3 Edit Controller: parameters only, no editor (the host shows its own list).
 */

#pragma once

#include "cids.h"
#include "params.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include <atomic>
#include <cstdint>

namespace FairyTapes::Doggystyle {

class Controller : public Steinberg::Vst::EditController {
public:
  Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override;
  Steinberg::tresult PLUGIN_API setComponentState(Steinberg::IBStream* state) override;
  Steinberg::tresult PLUGIN_API setParamNormalized(Steinberg::Vst::ParamID id, Steinberg::Vst::ParamValue value) override;

  /// Counts the writes of the meter, reduction and clip parameters; the editor polls it to know when to redraw.
  std::uint32_t displayBeat() const { return displayBeat_.load(std::memory_order_relaxed); }

private:
  std::atomic<std::uint32_t> displayBeat_{0};
};

} // namespace FairyTapes::Doggystyle
