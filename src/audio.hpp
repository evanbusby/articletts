#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "plan.hpp"
#include "result.hpp"
#include "tts/backend.hpp"

namespace narrate {

struct PauseConfig {
  int sentenceMs = 200;
  int paragraphMs = 600;
  int chapterMs = 1500;

  int millisecondsFor(Pause pause) const;
};

struct ChapterMark {
  std::string title;
  long long startMs = 0;
  long long endMs = 0;
};

struct Timeline {
  std::vector<float> samples;
  int sampleRate = 0;
  std::vector<ChapterMark> chapters;

  double durationSeconds() const {
    return sampleRate > 0 ? static_cast<double>(samples.size()) / sampleRate : 0.0;
  }
};

// Concatenates chunk audio in order, inserting the configured silences, and records chapter
// boundaries. Pauses are only inserted between pieces of audio, never after the last one.
class AudioAssembler {
 public:
  explicit AudioAssembler(const PauseConfig& pauses) : pauses_(pauses) {}

  void beginChapter(const std::string& title);

  // Fails if the chunk's sample rate differs from the first chunk's.
  Result<void> appendChunk(const Audio& chunk, Pause pauseAfter);

  Timeline finish();

 private:
  void flushPause();
  long long toMs(std::size_t sampleCount) const;

  PauseConfig pauses_;
  Timeline timeline_;
  int pendingPauseMs_ = 0;
  bool chapterOpen_ = false;
};

// Scales the signal down if its peak exceeds `ceiling` (never amplifies). Returns the factor
// applied (1.0 when untouched).
float limitPeak(std::vector<float>& samples, float ceiling = 0.95f);

}  // namespace narrate
