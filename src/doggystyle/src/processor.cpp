#include "processor.h"
#include "model_config.h"
#include "state.h"
#include "base/source/fstreamer.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include <algorithm>
#include <cstring>
#include <filesystem>

namespace FairyTapes::Doggystyle {

Processor::Processor() {
  setControllerClass(kControllerUID);
  fillDefaultParams(params_);
}

Steinberg::tresult PLUGIN_API Processor::initialize(Steinberg::FUnknown* context) {
  const auto result = AudioEffect::initialize(context);
  if (result != Steinberg::kResultOk)
    return result;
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
  if (path == modelPath_)
    return;
  modelPath_ = path;
  // NamDrive builds the model for the rate it knows at the time of the request: before the first setActive it would
  // build at its default and reset it later on the audio thread. So the load waits for setActive.
  if (modelRate_ > 0.0)
    loadModel();
}

void Processor::loadModel() {
  // An empty path fails to load, which unloads the current model.
  chain_.nam().requestLoad(std::filesystem::path(std::u8string(modelPath_.begin(), modelPath_.end())));
}

Steinberg::tresult PLUGIN_API Processor::setActive(Steinberg::TBool state) {
  if (state) {
    chain_.prepare(processSetup.sampleRate, processSetup.maxSamplesPerBlock);
    if (modelRate_ != processSetup.sampleRate) {   // first activation, or a new rate: (re)build the model for it
      modelRate_ = processSetup.sampleRate;
      if (!modelPath_.empty())
        loadModel();
    }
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
    if (id < static_cast<Steinberg::Vst::ParamID>(kNumParams) &&
        queue->getPoint(queue->getPointCount() - 1, offset, value) == Steinberg::kResultOk)
      params_[id] = value;
  }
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
  chain_.setParams(params_);
  chain_.process(out.channelBuffers32[0], out.channelBuffers32[1], data.numSamples);
  out.silenceFlags = 0;
  return Steinberg::kResultOk;
}

Steinberg::tresult PLUGIN_API Processor::setState(Steinberg::IBStream* state) {
  if (!state)
    return Steinberg::kResultFalse;
  Steinberg::IBStreamer streamer(state, kLittleEndian);
  PluginState st;
  if (!readState(streamer, st))
    return Steinberg::kResultFalse;
  std::copy(st.params, st.params + kNumParams, params_);
  requestModel(st.modelPath.empty() ? configModel_ : st.modelPath);
  return Steinberg::kResultOk;
}

Steinberg::tresult PLUGIN_API Processor::getState(Steinberg::IBStream* state) {
  if (!state)
    return Steinberg::kResultFalse;
  Steinberg::IBStreamer streamer(state, kLittleEndian);
  PluginState st;
  std::copy(params_, params_ + kNumParams, st.params);
  st.modelPath = modelPath_;
  return writeState(streamer, st) ? Steinberg::kResultOk : Steinberg::kResultFalse;
}

} // namespace FairyTapes::Doggystyle
