/**
 * Fairy Tapes · Doggystyle — persistent plug-in state.
 *
 * Header-only and independent of the VST3 SDK: the functions are templates over a "streamer" that offers
 * readInt32 / readDouble / readRaw and writeInt32 / writeDouble / writeRaw (Steinberg::IBStreamer does,
 * and so does the in-memory stream used by the tests).
 *
 * v1 = version, the kNumParams parameters, then the NAM model path (int32 length + UTF-8 bytes, empty when no model).
 */

#pragma once

#include "params.h"
#include <cstdint>
#include <string>

namespace FairyTapes::Doggystyle {

constexpr std::int32_t kStateVersion = 1;
constexpr std::int32_t kMaxModelPathBytes = 4096;

struct PluginState {
  double params[kNumParams];
  std::string modelPath;
};

/// Returns false for an unknown version or a truncated or corrupt stream; `out` is then unspecified.
template <class S>
bool readState(S& s, PluginState& out) {
  std::int32_t version = 0;
  if (!s.readInt32(version) || version != kStateVersion)
    return false;
  double defaults[kNumParams];
  fillDefaultParams(defaults);
  for (int i = 0; i < kNumParams; ++i) {
    double v = 0.0;
    if (!s.readDouble(v))
      return false;
    out.params[i] = std::isfinite(v) ? std::clamp(v, 0.0, 1.0) : defaults[i];
  }
  std::int32_t len = 0;
  if (!s.readInt32(len) || len < 0 || len > kMaxModelPathBytes)
    return false;
  out.modelPath.assign(static_cast<std::size_t>(len), '\0');
  return len == 0 || s.readRaw(&out.modelPath[0], len) == len;
}

template <class S>
bool writeState(S& s, const PluginState& in) {
  if (!s.writeInt32(kStateVersion))
    return false;
  for (int i = 0; i < kNumParams; ++i)
    if (!s.writeDouble(in.params[i]))
      return false;
  // A path that does not fit is not saved (a cut path would point somewhere else).
  const auto size = in.modelPath.size();
  const std::int32_t len = size > static_cast<std::size_t>(kMaxModelPathBytes) ? 0 : static_cast<std::int32_t>(size);
  if (!s.writeInt32(len))
    return false;
  return len == 0 || s.writeRaw(in.modelPath.data(), len) == len;
}

} // namespace FairyTapes::Doggystyle
