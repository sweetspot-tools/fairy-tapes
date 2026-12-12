/**
 * Fairy Tapes · Doggystyle — the controller's editor factory, in its own file so the controller's own tests
 * (tests/test_controller.cpp) build without VSTGUI: they define a stub of it.
 */
#include "controller.h"
#include "ui/editor.h"

#include <cstring>

namespace FairyTapes::Doggystyle {

Steinberg::IPlugView* PLUGIN_API Controller::createView(Steinberg::FIDString name) {
  if (name && std::strcmp(name, Steinberg::Vst::ViewType::kEditor) == 0)
    return new Ui::Editor(this);
  return nullptr;
}

} // namespace FairyTapes::Doggystyle
