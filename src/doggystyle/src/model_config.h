/**
 * Fairy Tapes · Doggystyle — the NAM model named in doggystyle.json, next to the plug-in binary (there is no editor yet).
 */

#pragma once

#include <filesystem>
#include <optional>

namespace FairyTapes::Doggystyle {

constexpr const char* kModelConfigName = "doggystyle.json";

/// The "nam_model" path of the config file (a relative path starts from the file's folder). Nothing when the file is
/// absent or malformed, the key is absent, or the model file does not exist.
std::optional<std::filesystem::path> readModelConfig(const std::filesystem::path& configFile);

/// Folder of the module (the plug-in binary); empty when it cannot be found.
std::filesystem::path pluginDirectory();

} // namespace FairyTapes::Doggystyle
