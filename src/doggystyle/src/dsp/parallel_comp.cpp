#include "parallel_comp.h"
#include "params.h"

namespace FairyTapes::Doggystyle::DSP {

void ParallelComp::prepare(double sampleRate, int maxBlockSize) {
  const auto size = static_cast<std::size_t>(std::max(1, maxBlockSize));
  for (int c = 0; c < 2; ++c) {
    slapBuf_[c].assign(size, 0.0f);
    thumpBuf_[c].assign(size, 0.0f);
  }
  slap_.prepare(sampleRate);
  thump_.prepare(sampleRate);
  for (Ramp* ramp : {&slapGain_, &thumpGain_, &mix_})
    ramp->prepare(sampleRate);
}

void ParallelComp::setParams(const ParallelParams& p) {
  slap_.setParams(p.slapAmount, p.slapRatioIndex, p.slapAttackMs, p.slapReleaseMs);
  slap_.setDetectorHpHz(p.detectorHpHz);
  thump_.setParams(p.thumpAmount, p.thumpAttackMs, p.thumpReleaseMs);
  thump_.setDetectorHpHz(p.detectorHpHz);
  const BlendGains g = blendGains(p.blend);
  slapGain_.set(g.slap);
  thumpGain_.set(g.thump);
  mix_.set(std::clamp(p.mix, 0.0f, 1.0f));
}

void ParallelComp::process(float* left, float* right, int numSamples) {
  const int capacity = static_cast<int>(slapBuf_[0].size());
  if (capacity == 0)
    return;   // not prepared
  // A host block longer than the prepared size is processed in pieces.
  for (int offset = 0; offset < numSamples; offset += capacity) {
    const int n = std::min(capacity, numSamples - offset);
    float* io[2] = {left + offset, right + offset};
    for (int c = 0; c < 2; ++c) {
      std::copy(io[c], io[c] + n, slapBuf_[c].begin());
      std::copy(io[c], io[c] + n, thumpBuf_[c].begin());
    }
    slap_.process(slapBuf_[0].data(), slapBuf_[1].data(), n);
    thump_.process(thumpBuf_[0].data(), thumpBuf_[1].data(), n);
    for (int i = 0; i < n; ++i) {
      const float slapGain = slapGain_.next();
      const float thumpGain = thumpGain_.next();
      const float mix = mix_.next();
      for (int c = 0; c < 2; ++c) {
        const float wet = slapGain * slapBuf_[c][i] + thumpGain * thumpBuf_[c][i];
        io[c][i] = io[c][i] * (1.0f - mix) + wet * mix;
      }
    }
  }
}

void ParallelComp::reset() {
  slap_.reset();
  thump_.reset();
  for (Ramp* ramp : {&slapGain_, &thumpGain_, &mix_})
    ramp->reset();
}

} // namespace FairyTapes::Doggystyle::DSP
