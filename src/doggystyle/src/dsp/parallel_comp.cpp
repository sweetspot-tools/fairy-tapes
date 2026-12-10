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
}

void ParallelComp::setParams(const ParallelParams& p) {
  slap_.setParams(p.slapAmount, p.slapRatioIndex, p.slapAttackMs, p.slapReleaseMs);
  slap_.setDetectorHpHz(p.detectorHpHz);
  thump_.setParams(p.thumpAmount, p.thumpAttackMs, p.thumpReleaseMs);
  thump_.setDetectorHpHz(p.detectorHpHz);
  const BlendGains g = blendGains(p.blend);
  slapGain_ = g.slap;
  thumpGain_ = g.thump;
  mix_ = std::clamp(p.mix, 0.0f, 1.0f);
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
    for (int c = 0; c < 2; ++c)
      for (int i = 0; i < n; ++i) {
        const float wet = slapGain_ * slapBuf_[c][i] + thumpGain_ * thumpBuf_[c][i];
        io[c][i] = io[c][i] * (1.0f - mix_) + wet * mix_;
      }
  }
}

void ParallelComp::reset() {
  slap_.reset();
  thump_.reset();
}

} // namespace FairyTapes::Doggystyle::DSP
