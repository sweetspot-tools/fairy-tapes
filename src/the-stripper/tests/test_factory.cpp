/**
 * Fairy Tapes · The Stripper — Module/factory lifecycle smoke test.
 * dlopens the built module from dist/ and drives it the way the SDK hosting code
 * does: ModuleEntry, GetPluginFactory (owned reference), class info, createInstance,
 * release of every reference, ModuleExit. Exits 77 (skipped) when the module is absent.
 */

#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>
#include <dlfcn.h>

#ifndef THE_STRIPPER_MODULE
#error THE_STRIPPER_MODULE must point to the built module binary
#endif

namespace {
constexpr int kSkip = 77;
int g_failed = 0;

#define CHECK(expr) do { \
  if (!(expr)) { std::fprintf(stderr, "  FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #expr); ++g_failed; } \
} while (0)

using EntryFn = bool (*)(void*);
using ExitFn = bool (*)();
using FactoryFn = Steinberg::IPluginFactory* (*)();

void checkTransientParameter(Steinberg::IPluginFactory& factory, const Steinberg::TUID cid) {
  using namespace Steinberg;
  using namespace Steinberg::Vst;
  IEditController* controller = nullptr;
  CHECK(factory.createInstance(cid, INLINE_UID_OF(IEditController), reinterpret_cast<void**>(&controller)) == kResultOk);
  if (!controller) return;
  constexpr ParamID transient = 38;
  ParameterInfo info{};
  std::fill_n(info.title, 128, u'?');
  CHECK(controller->getParameterInfo(transient, info) == kResultOk);
  CHECK(info.id == transient && info.stepCount == 0 && info.defaultNormalizedValue == 0.0);
  CHECK((info.flags & ParameterInfo::kCanAutomate) != 0);
  CHECK(info.title[9] == 0);   // "Transient" ends before the host's previous contents.
  CHECK(controller->normalizedParamToPlain(transient, 0.5) == 50.0);
  CHECK(controller->plainParamToNormalized(transient, 50.0) == 0.5);
  controller->release();
}

void exerciseFactory(FactoryFn getFactory) {
  Steinberg::IPluginFactory* f = getFactory();
  CHECK(f != nullptr);
  if (!f) return;
  Steinberg::PFactoryInfo fi{};
  CHECK(f->getFactoryInfo(&fi) == Steinberg::kResultOk);
  CHECK(std::strcmp(fi.vendor, "Sweetspot Tools") == 0);
  CHECK(std::strcmp(fi.url, "https://github.com/sweetspot-tools/fairy-tapes") == 0);
  CHECK(f->countClasses() == 2);
  for (Steinberg::int32 i = 0; i < f->countClasses(); ++i) {
    Steinberg::PClassInfo ci{};
    CHECK(f->getClassInfo(i, &ci) == Steinberg::kResultOk);
    CHECK(std::strcmp(ci.name, "The Stripper") == 0);
    if (std::strcmp(ci.category, "Audio Module Class") == 0) {
      Steinberg::FUnknown* obj = nullptr;
      CHECK(f->createInstance(ci.cid, Steinberg::FUnknown::iid, (void**)&obj) == Steinberg::kResultOk);
      CHECK(obj != nullptr);
      if (obj) obj->release();
    } else if (std::strcmp(ci.category, kVstComponentControllerClass) == 0)
      checkTransientParameter(*f, ci.cid);
  }
  f->release();  // the host owns the returned reference
}
} // namespace

int main() {
  struct stat st{};
  if (stat(THE_STRIPPER_MODULE, &st) != 0) {
    std::printf("SKIP: module not built: %s\n", THE_STRIPPER_MODULE);
    return kSkip;
  }
  void* h = dlopen(THE_STRIPPER_MODULE, RTLD_NOW | RTLD_LOCAL);
  if (!h) {
    std::fprintf(stderr, "dlopen failed: %s\n", dlerror());
    return 1;
  }
  auto entry = (EntryFn)dlsym(h, "ModuleEntry");
  auto exitFn = (ExitFn)dlsym(h, "ModuleExit");
  auto getFactory = (FactoryFn)dlsym(h, "GetPluginFactory");
  CHECK(entry && exitFn && getFactory);
  if (entry && exitFn && getFactory) {
    CHECK(entry(h));
    exerciseFactory(getFactory);
    exerciseFactory(getFactory);  // the host may ask again after releasing
    CHECK(exitFn());
  }
  dlclose(h);
  std::printf("%s\n", g_failed ? "Factory lifecycle FAILED" : "Factory lifecycle OK");
  return g_failed ? 1 : 0;
}
