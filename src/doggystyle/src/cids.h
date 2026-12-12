/**
 * Fairy Tapes · Doggystyle — Class IDs (FUIDs) for VST3.
 * Keep these unique; do not reuse in other plugins.
 */

#pragma once

#include "pluginterfaces/base/funknown.h"

namespace FairyTapes::Doggystyle {

// Processor (audio component) class ID
static const Steinberg::FUID kProcessorUID(
  0x1BEFC7B5u, 0x97281DD2u, 0x3188E2FBu, 0xA2100D5Au);

// Controller (EditController) class ID — must be different from Processor
static const Steinberg::FUID kControllerUID(
  0xFDE798FEu, 0xE9532A5Eu, 0x31271A61u, 0x9E8C4EA0u);

} // namespace FairyTapes::Doggystyle
