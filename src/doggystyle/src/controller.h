/**
 * Fairy Tapes · Doggystyle — VST3 Edit Controller: parameters, the instance decor and the NAM model status for the editor
 * (ui/editor.h). The host strings of the parameters are their own (toString, without units); the panel prints the same
 * numbers with units (ui/layout.h panelValueText, pinned to these by the editor tests).
 */

#pragma once

#include "cids.h"
#include "messages.h"
#include "params.h"
#include "state.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>

namespace FairyTapes::Doggystyle {

class Controller : public Steinberg::Vst::EditController {
public:
  Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override;
  Steinberg::tresult PLUGIN_API setComponentState(Steinberg::IBStream* state) override;
  Steinberg::tresult PLUGIN_API setParamNormalized(Steinberg::Vst::ParamID id, Steinberg::Vst::ParamValue value) override;
  // The editor (ui/editor.h) for ViewType::kEditor, nullptr for any other name.
  Steinberg::IPlugView* PLUGIN_API createView(Steinberg::FIDString name) override;

  // "Decor" and "ModelStatus" from the processor (after setState and on connect; the status also when a load ends).
  Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override;

  // Editor side (UI thread). decor() first makes sure a seed exists (generated and sent to the processor if the
  // controller still has none); decorRevision() changes whenever the decor does, so the editor can poll it.
  Decor decor();
  std::uint32_t decorRevision() const { return decorRevision_.load(); }
  // The editor changed the decor: sanitized, kept, sent to the processor, and the host is told the project is dirty.
  void editDecor(Decor d);

  // NAM model (editor side, UI thread; the status comes from the processor). requestModelLoad remembers the path, shows
  // "loading" until the processor answers and sends "LoadModel" (empty path = no model). modelPath() is the path the
  // project saved or the last one requested; name, error and GPU flag are the processor's.
  void requestModelLoad(const std::string& path);
  std::string modelPath() const;
  std::string modelName() const;
  std::string modelError() const;
  bool modelGpu() const;   // only while a model is loaded
  int modelState() const;  // 0 none, 1 loading, 2 loaded, 3 error
  // After an overlong path was refused: the file name of the model the processor still plays (it was loaded when the
  // refusal came), empty when none is known. Kept here so an editor opened later shows it too; cleared by a valid load.
  std::string keptModelName() const;

  /// Counts the writes of the meter, reduction and clip parameters; the editor polls it to know when to redraw.
  std::uint32_t displayBeat() const { return displayBeat_.load(std::memory_order_relaxed); }

private:
  void sendDecor(const Decor& d);

  mutable std::mutex modelMutex_;   // the status may arrive on another thread
  std::string modelPath_;
  ModelStatus modelStatus_;
  std::string keptName_;            // see keptModelName()
  mutable std::mutex decorMutex_;   // notify() may arrive on another thread
  Decor decor_;                     // seed 0 until the processor or a state provides one
  std::atomic<std::uint32_t> decorRevision_{0};
  std::atomic<std::uint32_t> displayBeat_{0};
};

} // namespace FairyTapes::Doggystyle
