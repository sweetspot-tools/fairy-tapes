/**
 * Fairy Tapes · Doggystyle — VST3 Edit Controller: parameters only, no editor (the host shows its own list).
 */

#pragma once

#include "cids.h"
#include "public.sdk/source/vst/vsteditcontroller.h"

namespace FairyTapes::Doggystyle {

class Controller : public Steinberg::Vst::EditController {
public:
  Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override;
  Steinberg::tresult PLUGIN_API setComponentState(Steinberg::IBStream* state) override;
};

} // namespace FairyTapes::Doggystyle
