#include "processor.h"
#include "model_config.h"
#include "messages.h"
#include "state.h"
#include "state_stream.h"
#include "fairy_ui/common_prefs.h"
#include "base/source/fstreamer.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>

namespace FairyTapes::Doggystyle {

Processor::Processor() {
  setControllerClass(kControllerUID);
  fillDefaultParams(params_);
  ensureSeed(decor_);   // a fresh instance saves a seed with its first getState
}

Processor::~Processor() {
  chain_.nam().setLoadCallback(nullptr);   // the worker thread must not call back into a half-destroyed processor
}

Steinberg::tresult PLUGIN_API Processor::initialize(Steinberg::FUnknown* context) {
  const auto result = AudioEffect::initialize(context);
  if (result != Steinberg::kResultOk)
    return result;
  chain_.nam().setLoadCallback([this] { sendModelStatus(); });
  addAudioInput(STR16("Main Input"), Steinberg::Vst::SpeakerArr::kStereo);
  addAudioOutput(STR16("Main Output"), Steinberg::Vst::SpeakerArr::kStereo);

  const auto folder = pluginDirectory();
  if (!folder.empty()) {
    if (const auto model = readModelConfig(folder / kModelConfigName)) {
      const auto utf8 = model->u8string();
      configModel_.assign(utf8.begin(), utf8.end());
      requestModel(configModel_);
    }
  }
  return Steinberg::kResultOk;
}

void Processor::requestModel(const std::string& path) {
  std::lock_guard<std::mutex> lk(modelMutex_);
  // The same model already loading or loaded is not reloaded; the same path after a failure or an unload is retried.
  const auto st = chain_.nam().loadState();
  if (path == modelPath_ && (st == Shared::DSP::NamDrive::LoadState::Loaded || st == Shared::DSP::NamDrive::LoadState::Loading))
    return;
  modelPath_ = path;
  // NamDrive builds the model for the rate it knows at the time of the request: before the first setActive it would
  // build at its default and reset it later on the audio thread. So the load waits for setActive.
  if (modelRate_ > 0.0)
    loadModel();
}

void Processor::loadModel() {
  // NAM unavailable for now (kNamEnabled, params.h): no model is loaded and no NAM worker starts. modelPath_ is still kept,
  // so a project saved with a model keeps it in getState.
  if constexpr (!kNamEnabled) return;
  // An empty path fails to load, which unloads the current model.
  chain_.nam().requestLoad(std::filesystem::path(std::u8string(modelPath_.begin(), modelPath_.end())));
}

Steinberg::tresult PLUGIN_API Processor::setActive(Steinberg::TBool state) {
  if (state) {
    chain_.prepare(processSetup.sampleRate, processSetup.maxSamplesPerBlock);
    {
      std::lock_guard<std::mutex> lk(modelMutex_);
      if (modelRate_ != processSetup.sampleRate) {   // first activation, or a new rate: (re)build the model for it
        modelRate_ = processSetup.sampleRate;
        if (!modelPath_.empty())
          loadModel();
      }
    }
    displayLimiter_.prepare(processSetup.sampleRate);
    displayAcc_.take();
    displayAcc_.clearClips();   // a new activation starts with the clip LEDs off
    clearClipsRequested_ = clearClipsAck_ = false;
    prepared_ = true;
  } else {
    prepared_ = false;
  }
  return AudioEffect::setActive(state);
}

Steinberg::tresult PLUGIN_API Processor::setBusArrangements(
  Steinberg::Vst::SpeakerArrangement* inputs, Steinberg::int32 numIns,
  Steinberg::Vst::SpeakerArrangement* outputs, Steinberg::int32 numOuts) {
  if (numIns != 1 || numOuts != 1 || !inputs || !outputs)
    return Steinberg::kResultFalse;
  if (inputs[0] != Steinberg::Vst::SpeakerArr::kStereo || outputs[0] != Steinberg::Vst::SpeakerArr::kStereo)
    return Steinberg::kResultFalse;
  return AudioEffect::setBusArrangements(inputs, numIns, outputs, numOuts);
}

void Processor::updateParamsFromChanges(Steinberg::Vst::IParameterChanges* changes) {
  if (!changes)
    return;
  const Steinberg::int32 num = changes->getParameterCount();
  for (Steinberg::int32 i = 0; i < num; ++i) {
    auto* queue = changes->getParameterData(i);
    if (!queue || queue->getPointCount() <= 0)
      continue;
    const Steinberg::Vst::ParamID id = queue->getParameterId();
    Steinberg::Vst::ParamValue value = 0.;
    Steinberg::int32 offset = 0;
    if (id == kClearClips) {   // writable display parameter: not part of the persistent table
      for (Steinberg::int32 k = 0; k < queue->getPointCount(); ++k)   // any point >= 0.5 in the block counts
        if (queue->getPoint(k, offset, value) == Steinberg::kResultOk && value >= 0.5)
          clearClipsRequested_ = true;
      continue;
    }
    if (queue->getPoint(queue->getPointCount() - 1, offset, value) != Steinberg::kResultOk)
      continue;
    if (id < static_cast<Steinberg::Vst::ParamID>(kNumParams))
      params_[id] = value;
  }
}

namespace {

// Peak (linear, NaN samples ignored) and clip flag (|x| >= 1, infinities included) of one channel.
void scan(const float* x, int n, float& peak, bool& clip) {
  float p = 0.0f;
  for (int i = 0; i < n; ++i) {
    const float a = std::fabs(x[i]);
    if (a > p)
      p = a;   // false for NaN
  }
  peak = p;
  clip = clip || p >= 1.0f;
}

float peakDb(float linear) {
  return linear > 1e-6f ? std::min(20.0f * std::log10(linear), 120.0f) : kDisplayFloorDb;
}

} // namespace

void Processor::publishDisplay(Steinberg::Vst::ProcessData& data, const DisplayValues& block) {
  displayAcc_.add(block);
  auto* out = data.outputParameterChanges;
  if (!out)
    return;
  const auto put = [out](Steinberg::Vst::ParamID id, double v) {
    Steinberg::int32 index = 0;
    if (auto* queue = out->addParameterData(id, index))
      queue->addPoint(0, v, index);
  };
  if (clearClipsAck_) {
    clearClipsAck_ = false;
    put(kClearClips, 0.0);   // acknowledge: the editor's trigger goes back to 0
  }
  if (!displayLimiter_.advance(data.numSamples))
    return;
  const DisplayValues d = displayAcc_.take();
  put(kMeterInL, meterNormFromDb(d.inPeakDb[0]));
  put(kMeterInR, meterNormFromDb(d.inPeakDb[1]));
  put(kMeterOutL, meterNormFromDb(d.outPeakDb[0]));
  put(kMeterOutR, meterNormFromDb(d.outPeakDb[1]));
  put(kReductionSlap, reductionNormFromDb(d.slapReductionDb));
  put(kReductionThump, reductionNormFromDb(d.thumpReductionDb));
  put(kClipIn, d.clipIn ? 1.0 : 0.0);
  put(kClipOut, d.clipOut ? 1.0 : 0.0);
}

Steinberg::tresult PLUGIN_API Processor::process(Steinberg::Vst::ProcessData& data) {
  updateParamsFromChanges(data.inputParameterChanges);
  if (data.numSamples <= 0 || data.numOutputs < 1 || !data.outputs)
    return Steinberg::kResultOk;
  Steinberg::Vst::AudioBusBuffers& out = data.outputs[0];
  if (!out.channelBuffers32)
    return Steinberg::kResultOk;
  const auto bytes = static_cast<std::size_t>(data.numSamples) * sizeof(float);

  const Steinberg::Vst::AudioBusBuffers* in = data.numInputs >= 1 && data.inputs ? &data.inputs[0] : nullptr;
  const bool ready = prepared_ && in && in->channelBuffers32 && in->numChannels >= 2 && out.numChannels >= 2 &&
                     in->channelBuffers32[0] && in->channelBuffers32[1] && out.channelBuffers32[0] &&
                     out.channelBuffers32[1];
  if (!ready) {   // leave silence, never stale buffers
    for (Steinberg::int32 c = 0; c < out.numChannels; ++c)
      if (out.channelBuffers32[c])
        std::memset(out.channelBuffers32[c], 0, bytes);
    out.silenceFlags = ~static_cast<Steinberg::uint64>(0);
    return Steinberg::kResultOk;
  }

  for (int c = 0; c < 2; ++c)
    if (out.channelBuffers32[c] != in->channelBuffers32[c])
      std::memmove(out.channelBuffers32[c], in->channelBuffers32[c], bytes);
  if (clearClipsRequested_) {
    displayAcc_.clearClips();
    clearClipsRequested_ = false;
    clearClipsAck_ = true;
  }
  // The input is read before the chain runs: hosts may hand the same buffers for input and output.
  DisplayValues block{{kDisplayFloorDb, kDisplayFloorDb}, {kDisplayFloorDb, kDisplayFloorDb}, 0.f, 0.f, false, false};
  float peak = 0.0f;
  for (int c = 0; c < 2; ++c) {
    scan(in->channelBuffers32[c], data.numSamples, peak, block.clipIn);
    block.inPeakDb[c] = peakDb(peak);
  }
  chain_.setParams(params_);
  chain_.process(out.channelBuffers32[0], out.channelBuffers32[1], data.numSamples);
  for (int c = 0; c < 2; ++c) {
    scan(out.channelBuffers32[c], data.numSamples, peak, block.clipOut);
    block.outPeakDb[c] = peakDb(peak);
  }
  const BranchReduction red = chain_.takeReductionDb();
  block.slapReductionDb = std::isfinite(red.slapDb) ? red.slapDb : 0.0f;
  block.thumpReductionDb = std::isfinite(red.thumpDb) ? red.thumpDb : 0.0f;
  publishDisplay(data, block);
  out.silenceFlags = 0;
  return Steinberg::kResultOk;
}

Steinberg::tresult PLUGIN_API Processor::setState(Steinberg::IBStream* state) {
  std::vector<uint8_t> bytes;
  if (!readStateBytes(state, bytes))
    return Steinberg::kResultFalse;
  PluginState st;
  defaultState(st);
  if (!deserializeState(bytes.data(), bytes.size(), st))
    return Steinberg::kResultFalse;
  ensureSeed(st.decor);   // v1 or seed 0: a new seed, saved by the next getState
  // RECALL MARKS of the user (Common.prefs, never the state's): Auto marks the values just loaded (the controller does the
  // same with its copy). Never on the audio thread; Auto on any error.
  applyRecallOnLoad(st, FairyTapes::Ui::commonRecallMode());
  std::copy(st.params, st.params + kNumParams, params_);
  requestModel(st.modelPath.empty() ? configModel_ : st.modelPath);
  sendModelStatus();
  {
    std::lock_guard<std::mutex> lk(decorMutex_);
    decor_ = std::move(st.decor);
  }
  sendDecor();
  return Steinberg::kResultOk;
}

Steinberg::tresult PLUGIN_API Processor::getState(Steinberg::IBStream* state) {
  if (!state)
    return Steinberg::kResultFalse;
  PluginState st;
  std::copy(params_, params_ + kNumParams, st.params);
  {
    std::lock_guard<std::mutex> lk(modelMutex_);
    st.modelPath = modelPath_;
  }
  {
    std::lock_guard<std::mutex> lk(decorMutex_);
    st.decor = decor_;
  }
  // The format keeps the mode field: it carries the user's current choice, so an older version opens the project with it.
  st.decor.behaviour.recallMode = static_cast<uint32_t>(FairyTapes::Ui::recallModeIndex(FairyTapes::Ui::commonRecallMode()));
  std::vector<uint8_t> bytes;
  serializeState(st, bytes);
  Steinberg::int32 written = 0;
  if (state->write(bytes.data(), static_cast<Steinberg::int32>(bytes.size()), &written) != Steinberg::kResultOk ||
      written != static_cast<Steinberg::int32>(bytes.size()))
    return Steinberg::kResultFalse;
  return Steinberg::kResultOk;
}

void Processor::sendDecor() {
  std::lock_guard<std::mutex> peerLock(peerMutex_);
  if (!getPeer())
    return;
  Steinberg::Vst::IMessage* msg = allocateMessage();
  if (!msg)
    return;
  Decor d;
  {
    std::lock_guard<std::mutex> lk(decorMutex_);
    d = decor_;
  }
  encodeDecorMessage(msg, d);
  sendMessage(msg);
  msg->release();
}

void Processor::sendModelStatus() {
  std::lock_guard<std::mutex> lk(peerMutex_);
  if (!getPeer())
    return;
  Steinberg::Vst::IMessage* msg = allocateMessage();
  if (!msg)
    return;
  const auto& nam = chain_.nam();
  ModelStatus st;
  st.state = static_cast<int>(nam.loadState());
  st.name = nam.loadedModelName();
  st.error = nam.lastError();
  st.gpu = st.state == 2 && nam.isGpuActive();
  encodeStatusMessage(msg, st);
  sendMessage(msg);
  msg->release();
}

Steinberg::tresult PLUGIN_API Processor::connect(Steinberg::Vst::IConnectionPoint* other) {
  Steinberg::tresult r;
  {
    std::lock_guard<std::mutex> lk(peerMutex_);
    r = AudioEffect::connect(other);
  }
  sendDecor();         // the controller learns the seed of this instance
  sendModelStatus();   // and how the model is doing
  return r;
}

Steinberg::tresult PLUGIN_API Processor::disconnect(Steinberg::Vst::IConnectionPoint* other) {
  std::lock_guard<std::mutex> lk(peerMutex_);
  return AudioEffect::disconnect(other);
}

Steinberg::tresult PLUGIN_API Processor::notify(Steinberg::Vst::IMessage* message) {
  std::string path;
  if (decodeLoadMessage(message, path)) {
    requestModel(path);
    sendModelStatus();   // "Loading" right away; the worker reports the outcome through the callback
    return Steinberg::kResultOk;
  }
  Decor d;
  if (decodeDecorMessage(message, d)) {   // an editor edit, or the seed the controller had to generate
    std::lock_guard<std::mutex> lk(decorMutex_);
    if (d.seed == 0) d.seed = decor_.seed;   // never clears the seed
    decor_ = std::move(d);
    return Steinberg::kResultOk;
  }
  return AudioEffect::notify(message);
}

} // namespace FairyTapes::Doggystyle
