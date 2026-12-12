/**
 * Fairy Tapes · Doggystyle — what the CREDITS tab of the back panel says (docs/DESIGN_SYSTEM.md, "Retro del pannello"): the
 * plug-in version and license, the third-party components that Doggystyle itself links and ships with their authors and
 * licenses, the legal notices. Pure data, unit tested (tests/test_back.cpp); the shared BackView draws it. All visible text is
 * English.
 *
 * Components: only what this plug-in uses (THIRD_PARTY.md, README): the VST 3 SDK and VSTGUI (the editor), the three tape
 * fonts (separate data files in the bundle, written on the paper tapes), the NAM stage (NeuralAmpModelerCore with AudioDSPTools,
 * and its dependencies Eigen and nlohmann/json) and the transformer and tube stages of Multi-Comp (Dusk Audio, GPL-3.0).
 * Not here (they are other plug-ins'): 4K-EQ, Airwindows, ZL Audio, Multi-Q. Licenses as read from the files:
 * vendors/vst3sdk/LICENSE.txt (MIT), vendors/vst3sdk/vstgui4/LICENSE (BSD 3-clause), shared/ui/assets/fonts/ (Zeyada OFL 1.1,
 * Rock Salt and Homemade Apple Apache 2.0), vendors/NeuralAmpModelerCore and its Dependencies (MIT, MPL-2.0, MIT).
 */
#pragma once

#include "version.h"

#include "fairy_ui/back_panel.h"

#include <string>

namespace FairyTapes::Doggystyle::Ui {

struct Credit {
  const char* name;
  const char* author;
  const char* license;
};

constexpr Credit kCredits[] = {
    {"VST 3 SDK", "Steinberg Media Technologies", "MIT"},
    {"VSTGUI", "Steinberg Media Technologies", "BSD-3-Clause"},
    {"Zeyada (tape font)", "Kimberly Geswein", "OFL-1.1"},
    {"Rock Salt (tape font)", "Font Diner", "Apache-2.0"},
    {"Homemade Apple (tape font)", "Font Diner", "Apache-2.0"},
    {"NeuralAmpModelerCore, AudioDSPTools (NAM stage)", "Steven Atkinson", "MIT"},
    {"Eigen (NAM core dependency)", "Eigen contributors", "MPL-2.0"},
    {"nlohmann/json (.nam files)", "Niels Lohmann", "MIT"},

    {"Multi-Comp hardware emulation (transformer, tube)", "Dusk Audio", "GPL-3.0"},
};
constexpr int kCreditCount = static_cast<int>(sizeof(kCredits) / sizeof(kCredits[0]));

constexpr const char* kLicenseLines[] = {
    "Free software: released under the GNU General Public License v3.0 (GPL-3.0), full text in the LICENSE file.",
    "Source code, build instructions and the license texts of the components are in the project repository.",
};

constexpr const char* kNotices[] = {
    "VST is a trademark of Steinberg Media Technologies GmbH, registered in Europe and other countries.",
    "The tape font outlines are separate data files in the plug-in's Resources, under their own licenses.",
    "Third-party names are cited for attribution only.",
};

inline FairyTapes::Ui::BackCredits backCredits() {
  FairyTapes::Ui::BackCredits c;
  c.title = "DOGGYSTYLE";
  c.versionLine = std::string("Version ") + kPluginVersion + "  \xC2\xB7  Fairy Tapes  \xC2\xB7  github.com/sweetspot-tools";
  for (const char* l : kLicenseLines) c.licenseLines.emplace_back(l);
  for (const Credit& e : kCredits) c.entries.push_back({e.name, e.author, e.license});
  for (const char* n : kNotices) c.notices.emplace_back(n);
  return c;
}

} // namespace FairyTapes::Doggystyle::Ui
