/**
 * Fairy Tapes · shared UI — the user's home folder. Header-only and free of the SDK so it is unit tested.
 */

#pragma once

#include <cstdlib>
#include <string>

namespace FairyTapes::Ui {

/// The user's home folder: $HOME, else %USERPROFILE% (Windows normally has no HOME), else %HOMEDRIVE%%HOMEPATH%; empty
/// when none is set. The values are parameters so tests do not touch the environment.
inline std::string userHomeFrom(const char* home, const char* userProfile, const char* homeDrive, const char* homePath) {
  if (home && *home) return home;
  if (userProfile && *userProfile) return userProfile;
  if (homeDrive && *homeDrive && homePath && *homePath) return std::string(homeDrive) + homePath;
  return {};
}

/// The user's home folder, from the environment.
inline std::string userHome() {
  return userHomeFrom(std::getenv("HOME"), std::getenv("USERPROFILE"), std::getenv("HOMEDRIVE"), std::getenv("HOMEPATH"));
}

} // namespace FairyTapes::Ui
