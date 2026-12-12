/**
 * Fairy Tapes · Doggystyle — messages between controller and processor (instance decor, NAM model).
 *
 *   "Decor"  both ways  attribute "decor": the decor blob of state.h (serializeDecor: seed, screw angles, tape texts,
 *                       recall marks and their mode)
 *
 *   "LoadModel"   controller -> processor   attribute "path": UTF-8 path of the .nam file (empty = unload)
 *   "ModelStatus" processor  -> controller  attributes "state" (one digit, NamDrive::LoadState), "name", "error"
 *                                           (UTF-8), "gpu" ("1" = inference on the GPU)
 *
 * Decor: the processor owns the saved copy (getState/setState); the controller keeps the copy the editor reads and edits.
 * Processor -> controller after setState and on connect; controller -> processor after an editor edit or when the
 * controller had to generate a seed. Never sent or handled on the audio thread.
 * Header-only templates over the message type: Steinberg::Vst::IMessage in the plugin, a fake in the tests.
 * (The message must offer setMessageID/getMessageID and getAttributes() with setBinary/getBinary.)
 */

#pragma once

#include "state.h"
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace FairyTapes::Doggystyle {

constexpr const char* kMsgDecor = "Decor";
constexpr const char* kMsgLoadModel = "LoadModel";
constexpr const char* kMsgModelStatus = "ModelStatus";
constexpr const char* kPathTooLongError = "Path too long";   // the controller's own refusal of an overlong model path
constexpr unsigned kMaxMessageString = 4096;   // paths and error texts longer than this are rejected

struct ModelStatus {
  int state = 0;          // NamDrive::LoadState as an int (0 Idle, 1 Loading, 2 Loaded, 3 Failed)
  std::string name;       // file name of the loaded model, empty when none
  std::string error;      // reason of the last failure, empty otherwise
  bool gpu = false;       // the loaded model runs on the GPU
};

namespace messages_detail {
template <class Msg>
bool getString(Msg* m, const char* id, std::string& out) {
  auto* a = m->getAttributes();
  if (!a) return false;
  const void* data = nullptr;
  unsigned size = 0;
  if (a->getBinary(id, data, size) != 0) return false;   // kResultOk == 0
  if (size > kMaxMessageString || (size > 0 && !data)) return false;
  out.assign(static_cast<const char*>(data), size);
  return true;
}
template <class Msg>
void setString(Msg* m, const char* id, const std::string& s) {
  m->getAttributes()->setBinary(id, s.data(), static_cast<unsigned>(s.size()));
}
template <class Msg>
bool hasId(Msg* m, const char* id) {
  const char* got = m ? m->getMessageID() : nullptr;
  return got && std::strcmp(got, id) == 0;
}
} // namespace messages_detail

template <class Msg>
void encodeLoadMessage(Msg* m, const std::string& path) {
  m->setMessageID(kMsgLoadModel);
  messages_detail::setString(m, "path", path);
}

// False (and `path` untouched) for another message, a missing attribute or a path longer than kMaxMessageString.
template <class Msg>
bool decodeLoadMessage(Msg* m, std::string& path) {
  if (!messages_detail::hasId(m, kMsgLoadModel)) return false;
  std::string p;
  if (!messages_detail::getString(m, "path", p)) return false;
  path = std::move(p);
  return true;
}

template <class Msg>
void encodeStatusMessage(Msg* m, const ModelStatus& st) {
  m->setMessageID(kMsgModelStatus);
  messages_detail::setString(m, "state", std::to_string(st.state));
  messages_detail::setString(m, "name", st.name);
  messages_detail::setString(m, "error", st.error.size() > kMaxMessageString ? st.error.substr(0, kMaxMessageString) : st.error);
  messages_detail::setString(m, "gpu", st.gpu ? "1" : "0");
}

template <class Msg>
bool decodeStatusMessage(Msg* m, ModelStatus& st) {
  if (!messages_detail::hasId(m, kMsgModelStatus)) return false;
  std::string state, name, error, gpu;
  if (!messages_detail::getString(m, "state", state) || state.size() != 1 || state[0] < '0' || state[0] > '3') return false;
  if (!messages_detail::getString(m, "name", name) || !messages_detail::getString(m, "error", error)) return false;
  st.state = state[0] - '0';
  st.name = std::move(name);
  st.error = std::move(error);
  st.gpu = messages_detail::getString(m, "gpu", gpu) && gpu == "1";   // absent = CPU
  return true;
}

template <class Msg>
void encodeDecorMessage(Msg* m, const Decor& d) {
  std::vector<uint8_t> blob;
  serializeDecor(d, blob);
  m->setMessageID(kMsgDecor);
  m->getAttributes()->setBinary("decor", blob.data(), static_cast<unsigned>(blob.size()));
}

// False (and `out` untouched) for another message, a missing attribute or a corrupt or oversized blob. The result is
// sanitized.
template <class Msg>
bool decodeDecorMessage(Msg* m, Decor& out) {
  const char* id = m ? m->getMessageID() : nullptr;
  if (!id || std::strcmp(id, kMsgDecor) != 0) return false;
  auto* a = m->getAttributes();
  if (!a) return false;
  const void* data = nullptr;
  unsigned size = 0;
  if (a->getBinary("decor", data, size) != 0 || !data || size > kMaxStateBytes) return false;   // 0 == kResultOk
  return deserializeDecor(static_cast<const uint8_t*>(data), size, out);
}

} // namespace FairyTapes::Doggystyle
