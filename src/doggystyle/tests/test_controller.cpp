/**
 * Fairy Tapes · Doggystyle — the controller's decor side, on a real Controller (no module, no editor): the "Decor"
 * message from the processor is adopted (seed, decor, revision); a message with seed 0 never clears the seed;
 * editDecor sanitizes, bumps the revision, tells the host the project is dirty (setDirty) and sends the message;
 * decor() generates a seed only when there is none. Build target: doggystyle_controller_tests.
 */

#include "controller.h"
#include "messages.h"
#include "state.h"

#include "fairy_ui/common_prefs.h"

#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <random>
#include <string>
#include <vector>

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace FairyTapes::Doggystyle;

// The editor factory lives in src/controller_view.cpp (VSTGUI); these tests build without it.
IPlugView* PLUGIN_API Controller::createView(FIDString) { return nullptr; }

namespace {
int g_failed = 0;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "  FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #expr); ++g_failed; } } while (0)

HostApplication g_host;
std::filesystem::path g_scratch;   // the scratch folder of this run: Common.prefs never comes from the user's own folder

// Makes commonPrefsPath() return `file` for the life of the guard, then the scratch folder's (no file there: Auto).
struct PathOverride {
  explicit PathOverride(const std::filesystem::path& file) { FairyTapes::Ui::setCommonPrefsPathOverride(file); }
  ~PathOverride() { FairyTapes::Ui::setCommonPrefsPathOverride(g_scratch / "none" / "Common.prefs"); }
  PathOverride(const PathOverride&) = delete;
  PathOverride& operator=(const PathOverride&) = delete;
};

// The host side of the controller: counts setDirty calls.
struct Handler : IComponentHandler, IComponentHandler2 {
  int dirty = 0;
  tresult PLUGIN_API beginEdit(Steinberg::Vst::ParamID) override { return kResultOk; }
  tresult PLUGIN_API performEdit(Steinberg::Vst::ParamID, ParamValue) override { return kResultOk; }
  tresult PLUGIN_API endEdit(Steinberg::Vst::ParamID) override { return kResultOk; }
  tresult PLUGIN_API restartComponent(int32) override { return kResultOk; }
  tresult PLUGIN_API setDirty(TBool state) override { if (state) ++dirty; return kResultOk; }
  tresult PLUGIN_API requestOpenEditor(FIDString) override { return kResultOk; }
  tresult PLUGIN_API startGroupEdit() override { return kResultOk; }
  tresult PLUGIN_API finishGroupEdit() override { return kResultOk; }
  tresult PLUGIN_API queryInterface(const TUID iid, void** obj) override {
    QUERY_INTERFACE(iid, obj, FUnknown::iid, IComponentHandler)
    QUERY_INTERFACE(iid, obj, IComponentHandler::iid, IComponentHandler)
    QUERY_INTERFACE(iid, obj, IComponentHandler2::iid, IComponentHandler2)
    *obj = nullptr;
    return kNoInterface;
  }
  uint32 PLUGIN_API addRef() override { return 1000; }
  uint32 PLUGIN_API release() override { return 1000; }
};

// The processor side: records the decor messages the controller sends.
struct Peer : IConnectionPoint {
  std::vector<Decor> got;
  std::vector<std::string> loads;   // paths of the "LoadModel" messages
  tresult PLUGIN_API queryInterface(const TUID, void** o) override { *o = nullptr; return kNoInterface; }
  uint32 PLUGIN_API addRef() override { return 1; }
  uint32 PLUGIN_API release() override { return 1; }
  tresult PLUGIN_API connect(IConnectionPoint*) override { return kResultOk; }
  tresult PLUGIN_API disconnect(IConnectionPoint*) override { return kResultOk; }
  tresult PLUGIN_API notify(IMessage* m) override {
    Decor d;
    std::string path;
    if (decodeDecorMessage(m, d)) got.push_back(d);
    else if (decodeLoadMessage(m, path)) loads.push_back(path);
    return kResultOk;
  }
};

IMessage* newMessage() {
  TUID iid;
  std::memcpy(iid, IMessage::iid, sizeof(TUID));
  IMessage* msg = nullptr;
  return g_host.createInstance(iid, iid, reinterpret_cast<void**>(&msg)) == kResultOk ? msg : nullptr;
}

tresult send(Controller& c, const Decor& d) {
  IMessage* m = newMessage();
  CHECK(m);
  if (!m) return kResultFalse;
  encodeDecorMessage(m, d);
  const tresult r = c.notify(m);
  m->release();
  return r;
}

void test_notify_adopts_decor_and_bumps_revision() {
  Controller c;
  CHECK(c.initialize(&g_host) == kResultOk);
  Decor d;
  d.seed = 4242;
  d.screwAngles[1] = 33.f;
  d.tapeTexts = {"hello"};
  d.behaviour.recallMode = 1;
  d.recall.valid = true;
  d.recall.values.fill(0.7);
  const uint32_t rev = c.decorRevision();
  CHECK(send(c, d) == kResultOk);
  CHECK(c.decorRevision() != rev);
  const Decor got = c.decor();
  CHECK(got.seed == 4242 && got.screwAngles[1] == 33.f);
  CHECK(got.tapeTexts.size() == 1 && got.tapeTexts[0] == "hello");
  CHECK(got.behaviour.recallMode == 1 && got.recall.valid && got.recall.values[3] == 0.7);

  // A message with seed 0 keeps the existing seed but adopts the rest.
  Decor z = d;
  z.seed = 0;
  z.tapeTexts = {"other"};
  CHECK(send(c, z) == kResultOk);
  const Decor after = c.decor();
  CHECK(after.seed == 4242 && after.tapeTexts.size() == 1 && after.tapeTexts[0] == "other");

  // Another message goes to the base class and leaves the decor alone.
  IMessage* other = newMessage();
  CHECK(other);
  if (other) {
    other->setMessageID("Other");
    const uint32_t r2 = c.decorRevision();
    c.notify(other);
    CHECK(c.decorRevision() == r2 && c.decor().seed == 4242);
    other->release();
  }
  c.terminate();
}

void test_edit_decor_sanitizes_dirties_and_sends() {
  Controller c;
  CHECK(c.initialize(&g_host) == kResultOk);
  Handler h;
  c.setComponentHandler(&h);
  Peer peer;
  CHECK(c.connect(&peer) == kResultOk);
  Decor d;
  d.seed = 99;
  d.screwAngles[0] = 400.f;
  d.screwAngles[1] = -90.f;
  d.screwAngles[2] = std::numeric_limits<float>::quiet_NaN();
  d.tapeTexts = {"  a very long tape text indeed  ", "caf\xC3\xA9", "ok", "", "e", "f", "g"};
  d.behaviour.recallMode = 9;
  const uint32_t rev = c.decorRevision();
  c.editDecor(d);
  CHECK(c.decorRevision() == rev + 1);
  CHECK(h.dirty == 1);
  const Decor got = c.decor();
  CHECK(got.seed == 99);
  CHECK(got.screwAngles[0] == 40.f && got.screwAngles[1] == 270.f && got.screwAngles[2] == 0.f);
  CHECK(got.tapeTexts.size() == static_cast<size_t>(kMaxTapeTexts));
  CHECK(got.tapeTexts[0] == "a very long ta");
  for (const auto& t : got.tapeTexts)
    for (char ch : t) CHECK(ch >= 0x20 && ch <= 0x7E);
  CHECK(got.behaviour.recallMode == 0);
  CHECK(peer.got.size() == 1 && peer.got[0].seed == 99 && peer.got[0].screwAngles[0] == 40.f);

  // Seed 0 in an edit keeps the known seed.
  Decor z;
  z.seed = 0;
  c.editDecor(z);
  CHECK(c.decor().seed == 99 && h.dirty == 2 && c.decorRevision() == rev + 2);
  CHECK(peer.got.size() == 2 && peer.got[1].seed == 99);
  c.setComponentHandler(nullptr);
  c.disconnect(&peer);
  c.terminate();
}

void test_decor_generates_seed_once_and_sends_it() {
  Controller c;
  CHECK(c.initialize(&g_host) == kResultOk);
  Peer peer;
  CHECK(c.connect(&peer) == kResultOk);
  const uint32_t rev = c.decorRevision();
  const Decor first = c.decor();
  CHECK(first.seed != 0 && c.decorRevision() == rev + 1);
  CHECK(peer.got.size() == 1 && peer.got[0].seed == first.seed);
  CHECK(c.decor().seed == first.seed && peer.got.size() == 1 && c.decorRevision() == rev + 1);
  c.disconnect(&peer);
  c.terminate();
}

tresult sendStatus(Controller& c, const ModelStatus& st) {
  IMessage* m = newMessage();
  CHECK(m);
  if (!m) return kResultFalse;
  encodeStatusMessage(m, st);
  const tresult r = c.notify(m);
  m->release();
  return r;
}

void test_controller_model_state_follows_status() {
  Controller c;
  CHECK(c.initialize(&g_host) == kResultOk);
  CHECK(c.modelState() == 0 && c.modelPath().empty() && c.modelName().empty() && c.modelError().empty() && !c.modelGpu());
  CHECK(sendStatus(c, ModelStatus{2, "amp \xC3\xA8.nam", "", true}) == kResultOk);
  CHECK(c.modelState() == 2 && c.modelName() == "amp \xC3\xA8.nam" && c.modelError().empty() && c.modelGpu());
  CHECK(sendStatus(c, ModelStatus{3, "", "File not found", false}) == kResultOk);
  CHECK(c.modelState() == 3 && c.modelName().empty() && c.modelError() == "File not found" && !c.modelGpu());
  CHECK(sendStatus(c, ModelStatus{1, "old.nam", "", true}) == kResultOk);
  CHECK(c.modelState() == 1 && !c.modelGpu());   // the GPU flag only counts for a loaded model
  CHECK(sendStatus(c, ModelStatus{0, "", "", false}) == kResultOk);
  CHECK(c.modelState() == 0 && c.modelName().empty());

  // A status does not touch the decor, a decor message does not touch the model, a malformed status is refused.
  Decor d;
  d.seed = 5;
  CHECK(send(c, d) == kResultOk);
  CHECK(c.modelState() == 0 && c.decor().seed == 5);
  CHECK(sendStatus(c, ModelStatus{2, "a.nam", "", false}) == kResultOk);
  CHECK(c.decor().seed == 5);
  IMessage* bad = newMessage();
  CHECK(bad);
  if (bad) {
    bad->setMessageID(kMsgModelStatus);   // no attributes
    CHECK(c.notify(bad) != kResultOk);
    CHECK(c.modelState() == 2 && c.modelName() == "a.nam");
    bad->release();
  }
  c.terminate();
}

void test_controller_request_model_load_sends_and_marks_loading() {
  Controller c;
  CHECK(c.initialize(&g_host) == kResultOk);
  c.requestModelLoad("/a/b.nam");   // no peer yet: remembered, but never "loading" (nothing was sent)
  CHECK(c.modelPath() == "/a/b.nam" && c.modelState() == 0);
  Peer peer;
  CHECK(c.connect(&peer) == kResultOk);
  CHECK(sendStatus(c, ModelStatus{3, "", "boom", false}) == kResultOk);
  const std::string utf8 = "/home/u/Modelli \xC3\xA8/\xE2\x82\xAC.nam";
  c.requestModelLoad(utf8);
  CHECK(c.modelPath() == utf8 && c.modelState() == 1 && c.modelError().empty() && !c.modelGpu());
  CHECK(peer.loads.size() == 1 && peer.loads[0] == utf8);
  CHECK(sendStatus(c, ModelStatus{2, "\xE2\x82\xAC.nam", "", false}) == kResultOk);
  CHECK(c.modelState() == 2 && c.modelName() == "\xE2\x82\xAC.nam");
  c.requestModelLoad("");   // unload
  CHECK(c.modelPath().empty() && c.modelState() == 0 && c.modelName().empty());
  CHECK(peer.loads.size() == 2 && peer.loads[1].empty());
  c.disconnect(&peer);
  c.terminate();
}

void test_controller_overlong_path_shows_error_and_sends_nothing() {
  Controller c;
  CHECK(c.initialize(&g_host) == kResultOk);
  Peer peer;
  CHECK(c.connect(&peer) == kResultOk);
  c.requestModelLoad("/ok.nam");
  CHECK(peer.loads.size() == 1 && c.modelState() == 1);
  c.requestModelLoad("/" + std::string(kMaxMessageString, 'a') + ".nam");
  CHECK(c.modelState() == 3 && !c.modelError().empty() && c.modelName().empty() && !c.modelGpu());
  CHECK(peer.loads.size() == 1 && c.modelPath() == "/ok.nam");   // nothing sent, the processor keeps its model
  c.requestModelLoad("/again.nam");   // a later valid load works and clears the error
  CHECK(peer.loads.size() == 2 && peer.loads[1] == "/again.nam" && c.modelState() == 1 && c.modelError().empty());
  c.disconnect(&peer);
  c.terminate();
}

// The name of the model that still plays after an overlong path is refused: kept only when a model was loaded (state 2)
// just before, kept over further refusals, dropped by a new valid load; nothing after an error or with no model.
void test_controller_kept_model_name() {
  Controller c;
  CHECK(c.initialize(&g_host) == kResultOk);
  Peer peer;
  CHECK(c.connect(&peer) == kResultOk);
  const std::string tooLong = "/" + std::string(kMaxMessageString, 'a') + ".nam";
  CHECK(c.keptModelName().empty());
  c.requestModelLoad(tooLong);   // nothing loaded before: nothing kept
  CHECK(c.modelState() == 3 && c.keptModelName().empty());
  c.requestModelLoad("/amp.nam");
  CHECK(sendStatus(c, ModelStatus{2, "amp.nam", "", false}) == kResultOk);
  c.requestModelLoad(tooLong);   // loaded before: kept
  CHECK(c.modelState() == 3 && c.keptModelName() == "amp.nam");
  c.requestModelLoad(tooLong);   // refused again: still the same model playing
  CHECK(c.keptModelName() == "amp.nam");
  c.requestModelLoad("/broken.nam");   // a new valid load: no longer kept
  CHECK(c.keptModelName().empty());
  CHECK(sendStatus(c, ModelStatus{3, "", "File not found", false}) == kResultOk);
  c.requestModelLoad(tooLong);   // the previous load had failed: nothing kept
  CHECK(c.modelState() == 3 && c.keptModelName().empty());
  c.requestModelLoad("/amp.nam");
  CHECK(sendStatus(c, ModelStatus{1, "", "", false}) == kResultOk);
  c.requestModelLoad(tooLong);   // still loading: nothing is known to play
  CHECK(c.keptModelName().empty());
  c.disconnect(&peer);
  c.terminate();
}

void test_controller_component_state_reads_model_path() {
  Controller c;
  CHECK(c.initialize(&g_host) == kResultOk);
  PluginState st;
  defaultState(st);
  st.decor.seed = 3;
  st.modelPath = "/x/\xC3\xA8.nam";
  std::vector<uint8_t> bytes;
  serializeState(st, bytes);
  struct Mem : IBStream {
    std::vector<uint8_t> data;
    size_t pos = 0;
    tresult PLUGIN_API queryInterface(const TUID, void** o) override { *o = nullptr; return kNoInterface; }
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }
    tresult PLUGIN_API read(void* b, int32 n, int32* got) override {
      const size_t k = n <= 0 ? 0 : std::min<size_t>(static_cast<size_t>(n), data.size() - pos);
      if (k) std::memcpy(b, data.data() + pos, k);
      pos += k;
      if (got) *got = static_cast<int32>(k);
      return kResultOk;
    }
    tresult PLUGIN_API write(void*, int32, int32*) override { return kResultFalse; }
    tresult PLUGIN_API seek(int64 p, int32 mode, int64* r) override {
      pos = static_cast<size_t>(mode == kIBSeekSet ? p : mode == kIBSeekCur ? static_cast<int64>(pos) + p : static_cast<int64>(data.size()) + p);
      if (r) *r = static_cast<int64>(pos);
      return kResultOk;
    }
    tresult PLUGIN_API tell(int64* p) override { if (p) *p = static_cast<int64>(pos); return kResultOk; }
  } mem;
  mem.data = bytes;
  CHECK(c.setComponentState(&mem) == kResultOk);
  CHECK(c.modelPath() == st.modelPath);
  st.modelPath.clear();
  serializeState(st, bytes);
  mem.data = bytes;
  mem.pos = 0;
  CHECK(c.setComponentState(&mem) == kResultOk);
  CHECK(c.modelPath().empty());
  c.terminate();
}

// A project load takes the RECALL MARKS mode from the user's Common.prefs and replaces the mode saved in the state with it:
// Auto marks the values just loaded, Manual keeps the saved marks, and without a file (or an unusable one) it is Auto.
void test_component_state_takes_the_marks_mode_from_common_prefs() {
  namespace fs = std::filesystem;
  const fs::path file = g_scratch / "marks_mode" / "FairyTapes" / "Common.prefs";
  fs::create_directories(file.parent_path());
  PathOverride guard(file);   // restored when the test ends, a failed CHECK included
  struct Mem : IBStream {
    std::vector<uint8_t> data;
    size_t pos = 0;
    tresult PLUGIN_API queryInterface(const TUID, void** o) override { *o = nullptr; return kNoInterface; }
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }
    tresult PLUGIN_API read(void* b, int32 n, int32* got) override {
      const size_t k = n <= 0 ? 0 : std::min<size_t>(static_cast<size_t>(n), data.size() - pos);
      if (k) std::memcpy(b, data.data() + pos, k);
      pos += k;
      if (got) *got = static_cast<int32>(k);
      return kResultOk;
    }
    tresult PLUGIN_API write(void*, int32, int32*) override { return kResultFalse; }
    tresult PLUGIN_API seek(int64 p, int32, int64* r) override {
      pos = static_cast<size_t>(p);
      if (r) *r = p;
      return kResultOk;
    }
    tresult PLUGIN_API tell(int64* p) override { if (p) *p = static_cast<int64>(pos); return kResultOk; }
  };
  PluginState st;
  defaultState(st);
  st.decor.seed = 3;
  st.params[kMix] = 0.2;
  st.decor.recall.valid = true;
  st.decor.recall.values.fill(0.7);
  auto load = [&](Controller& c, uint32_t savedMode) {
    st.decor.behaviour.recallMode = savedMode;
    Mem mem;
    serializeState(st, mem.data);
    return c.setComponentState(&mem) == kResultOk;
  };
  for (int mode = 0; mode < 2; ++mode) {
    std::ofstream(file, std::ios::binary | std::ios::trunc) << (mode == 1 ? "recallMarks=Manual\n" : "recallMarks=Auto\n");
    FairyTapes::Ui::invalidateCommonPrefsCache();
    Controller c;
    CHECK(c.initialize(&g_host) == kResultOk);
    CHECK(load(c, 1u - static_cast<uint32_t>(mode)));   // the state says the other mode
    const Decor d = c.decor();
    CHECK(d.recall.valid && d.behaviour.recallMode == static_cast<uint32_t>(mode));
    CHECK(d.recall.values[kMix] == (mode == 0 ? 0.2 : 0.7));
    c.terminate();
  }
  fs::remove(file);   // no file: Auto
  FairyTapes::Ui::invalidateCommonPrefsCache();
  Controller c;
  CHECK(c.initialize(&g_host) == kResultOk);
  CHECK(load(c, 1));
  CHECK(c.decor().recall.values[kMix] == 0.2 && c.decor().behaviour.recallMode == 0);
  c.terminate();
}

} // namespace

int main() {
  // The state loads below read the user's RECALL MARKS mode: a scratch folder (no file in it: Auto), never the user's own.
  std::error_code ec;
  g_scratch = std::filesystem::temp_directory_path(ec) / ("doggystyle_controller_test_" + std::to_string(std::random_device{}()));
  std::filesystem::create_directories(g_scratch, ec);
  FairyTapes::Ui::setCommonPrefsPathOverride(g_scratch / "none" / "Common.prefs");
  test_notify_adopts_decor_and_bumps_revision();
  test_edit_decor_sanitizes_dirties_and_sends();
  test_decor_generates_seed_once_and_sends_it();
  test_controller_model_state_follows_status();
  test_controller_request_model_load_sends_and_marks_loading();
  test_controller_overlong_path_shows_error_and_sends_nothing();
  test_controller_component_state_reads_model_path();
  test_controller_kept_model_name();
  test_component_state_takes_the_marks_mode_from_common_prefs();
  FairyTapes::Ui::setCommonPrefsPathOverride({});
  std::filesystem::remove_all(g_scratch, ec);
  std::printf("doggystyle_controller_tests: %s\n", g_failed ? "FAILED" : "all passed");
  return g_failed ? 1 : 0;
}
