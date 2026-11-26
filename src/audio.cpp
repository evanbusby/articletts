#include "audio.hpp"

#include <algorithm>
#include <cmath>

namespace narrate {

int PauseConfig::millisecondsFor(Pause pause) const {
  switch (pause) {
    case Pause::Sentence:
      return sentenceMs;
    case Pause::Paragraph:
      return paragraphMs;
    case Pause::Chapter:
      return chapterMs;
  }
  return 0;
}

long long AudioAssembler::toMs(std::size_t sampleCount) const {
  if (timeline_.sampleRate <= 0) return 0;
  return static_cast<long long>(sampleCount) * 1000 / timeline_.sampleRate;
}

void AudioAssembler::flushPause() {
  if (pendingPauseMs_ > 0 && timeline_.sampleRate > 0) {
    const auto silence = static_cast<std::size_t>(pendingPauseMs_) *
                         static_cast<std::size_t>(timeline_.sampleRate) / 1000;
    timeline_.samples.insert(timeline_.samples.end(), silence, 0.0f);
  }
  pendingPauseMs_ = 0;
}

void AudioAssembler::beginChapter(const std::string& title) {
  // The pause between chapters belongs to the chapter that just ended, so marks are contiguous.
  flushPause();
  if (chapterOpen_) timeline_.chapters.back().endMs = toMs(timeline_.samples.size());
  ChapterMark mark;
  mark.title = title;
  mark.startMs = toMs(timeline_.samples.size());
  mark.endMs = mark.startMs;
  timeline_.chapters.push_back(std::move(mark));
  chapterOpen_ = true;
}

Result<void> AudioAssembler::appendChunk(const Audio& chunk, Pause pauseAfter) {
  if (chunk.sampleRate <= 0) return Error{"audio chunk has no sample rate"};
  if (timeline_.sampleRate == 0) {
    timeline_.sampleRate = chunk.sampleRate;
  } else if (timeline_.sampleRate != chunk.sampleRate) {
    return Error{"inconsistent sample rates between chunks (" +
                 std::to_string(timeline_.sampleRate) + " Hz vs " +
                 std::to_string(chunk.sampleRate) + " Hz)"};
  }
  flushPause();
  timeline_.samples.insert(timeline_.samples.end(), chunk.samples.begin(), chunk.samples.end());
  pendingPauseMs_ = pauses_.millisecondsFor(pauseAfter);
  if (chapterOpen_) timeline_.chapters.back().endMs = toMs(timeline_.samples.size());
  return {};
}

Timeline AudioAssembler::finish() {
  pendingPauseMs_ = 0;
  return std::move(timeline_);
}

float limitPeak(std::vector<float>& samples, float ceiling) {
  float peak = 0.0f;
  for (const float s : samples) peak = std::max(peak, std::fabs(s));
  if (peak <= ceiling || peak <= 0.0f) return 1.0f;
  const float factor = ceiling / peak;
  for (float& s : samples) s *= factor;
  return factor;
}

}  // namespace narrate
