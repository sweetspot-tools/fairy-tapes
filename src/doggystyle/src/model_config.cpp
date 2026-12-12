#include "model_config.h"
#include "json.hpp"
#include <fstream>
#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace FairyTapes::Doggystyle {

std::optional<std::filesystem::path> readModelConfig(const std::filesystem::path& configFile) {
  std::ifstream in(configFile, std::ios::binary);
  if (!in)
    return std::nullopt;
  const auto json = nlohmann::json::parse(in, nullptr, false);   // no exceptions: a bad file gives a discarded value
  if (!json.is_object())
    return std::nullopt;
  const auto it = json.find("nam_model");
  if (it == json.end() || !it->is_string())
    return std::nullopt;
  const auto text = it->get<std::string>();
  if (text.empty())
    return std::nullopt;
  std::filesystem::path model(std::u8string(text.begin(), text.end()));   // JSON text is UTF-8
  if (model.is_relative())
    model = configFile.parent_path() / model;
  std::error_code ec;
  if (!std::filesystem::is_regular_file(model, ec))
    return std::nullopt;
  return model;
}

std::filesystem::path pluginDirectory() {
#ifdef _WIN32
  HMODULE module = nullptr;
  if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                          reinterpret_cast<LPCWSTR>(&pluginDirectory), &module))
    return {};
  std::wstring buffer(32768, L'\0');
  const DWORD n = GetModuleFileNameW(module, buffer.data(), static_cast<DWORD>(buffer.size()));
  if (n == 0 || n >= buffer.size())
    return {};
  buffer.resize(n);
  return std::filesystem::path(buffer).parent_path();
#else
  Dl_info info{};
  if (!dladdr(reinterpret_cast<const void*>(&pluginDirectory), &info) || !info.dli_fname)
    return {};
  return std::filesystem::path(info.dli_fname).parent_path();
#endif
}

} // namespace FairyTapes::Doggystyle
